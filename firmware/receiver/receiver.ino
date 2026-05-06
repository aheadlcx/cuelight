/**
 * receiver.ino — 433MHz PPT 翻页器 接收端固件
 *
 * 硬件平台：Arduino Pro Micro（ATmega32U4，USB HID 键盘）
 * 引脚接线：
 *   D2（PD1）   → XY-MK-5V DATA
 *   VCC        → XY-MK-5V VCC（USB 5V 供电）
 *   GND        → XY-MK-5V GND
 *   D7（PE6）   → LED（220R）→ GND（接收指示灯）
 *
 * 工作流程：
 *   1. 上电后初始化 RadioHead 接收器 和 USB HID 键盘
 *   2. 主循环轮询接收数据包
 *   3. 校验同步头 → 校验设备 ID → 校验和 → 去重 → 执行按键
 *
 * 依赖库：RadioHead（RH_ASK）、Keyboard.h、EEPROM.h
 */

#include <RH_ASK.h>
#include <Keyboard.h>
#include <EEPROM.h>
#include "Protocol.h"

// ============================================================
// 引脚定义（Pro Micro）
// ============================================================
#define LED_PIN   7     // PE6，接收指示灯
#define RX_PIN    2     // PD1，XY-MK-5V DATA

// ============================================================
// 全局对象
// ============================================================
// RH_ASK: 速率 2000bps, 接收引脚 2, 发送引脚 10(不使用), PTT 引脚 11(不使用)
RH_ASK driver(RH_ASK_SPEED, RX_PIN, 10, 11);

// 配对状态
uint16_t pairedDeviceId;
bool     pairingMode = false;

// 去重
uint16_t      lastDeviceId = 0;
uint8_t       lastCommand  = 0;
unsigned long lastRxTime   = 0;

// LED 非阻塞控制
unsigned long ledOffTime   = 0;
bool          ledActive    = false;

// ============================================================
// 初始化
// ============================================================
void setup() {
  // --- USB HID 键盘 ---
  Keyboard.begin();

  // --- LED 引脚 ---
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  // --- 初始化 RadioHead ---
  if (!driver.init()) {
    // 初始化失败 — LED 快闪 10 次提示
    for (int i = 0; i < 10; i++) {
      digitalWrite(LED_PIN, HIGH);
      delay(100);
      digitalWrite(LED_PIN, LOW);
      delay(100);
    }
  }

  // --- 读取配对设备 ID ---
  readPairedDeviceId();

  // --- 串口调试（可选，不影响正常使用）---
  Serial.begin(9600);
  while (!Serial);  // 等串口就绪（仅开发时有用）

  Serial.println(F("=== PPT 翻页器接收端 已启动 ==="));
  if (pairingMode) {
    Serial.println(F("当前处于配对模式：等待发射端配对..."));
    blinkLed(PAIRING_LED_BLINKS, 200);
  } else {
    Serial.print(F("已配对设备 ID: 0x"));
    Serial.println(pairedDeviceId, HEX);
    blinkLed(2, 100);  // 短闪两下表示正常启动
  }
}

// ============================================================
// 主循环
// ============================================================
void loop() {
  // --- 更新 LED 状态 ---
  updateLed();

  // --- 接收数据包 ---
  uint8_t buf[PACKET_SIZE];
  uint8_t buflen = PACKET_SIZE;

  if (!driver.recv(buf, &buflen)) {
    return;  // 没有收到数据
  }

  // 长度检查
  if (buflen != PACKET_SIZE) {
    return;
  }

  RfPacket* pkt = (RfPacket*)buf;

  // --- 1. 同步头校验 ---
  if (pkt->sync1 != SYNC_BYTE || pkt->sync2 != SYNC_BYTE) {
    Serial.println(F("[丢弃] 同步头错误"));
    return;
  }

  // --- 2. 校验和 ---
  uint8_t expected = computeChecksum(pkt->deviceId, pkt->command, pkt->payload);
  if (pkt->checksum != expected) {
    Serial.print(F("[丢弃] 校验和错误: 计算="));
    Serial.print(expected, HEX);
    Serial.print(F(" 收到="));
    Serial.println(pkt->checksum, HEX);
    return;
  }

  // --- 3. 设备 ID 匹配 ---
  if (!pairingMode && pkt->deviceId != pairedDeviceId) {
    Serial.print(F("[丢弃] 设备 ID 不匹配: 收到=0x"));
    Serial.print(pkt->deviceId, HEX);
    Serial.print(F(" 配对=0x"));
    Serial.println(pairedDeviceId, HEX);
    return;
  }

  // --- 4. 去重：200ms 内相同设备+相同命令视为重复 ---
  if (isDuplicate(pkt->deviceId, pkt->command)) {
    Serial.println(F("[丢弃] 重复数据包"));
    return;
  }

  // --- 5. 执行命令 ---
  switch (pkt->command) {
    case CMD_NEXT:
      executeNext();
      break;

    case CMD_PREV:
      executePrev();
      break;

    case CMD_PAIRING:
      executePairing(pkt->deviceId);
      break;

    default:
      Serial.print(F("[忽略] 未知命令: 0x"));
      Serial.println(pkt->command, HEX);
      break;
  }
}

// ============================================================
// 命令：下一页
// ============================================================
void executeNext() {
  Serial.println(F("→ 下一页 (Page Down)"));
  Keyboard.press(KEY_PAGE_DOWN);
  delay(10);
  Keyboard.releaseAll();
  blinkLed(1, 50);
}

// ============================================================
// 命令：上一页
// ============================================================
void executePrev() {
  Serial.println(F("← 上一页 (Page Up)"));
  Keyboard.press(KEY_PAGE_UP);
  delay(10);
  Keyboard.releaseAll();
  blinkLed(1, 50);
}

// ============================================================
// 命令：配对（学习新的发射端 ID）
// ============================================================
void executePairing(uint16_t newId) {
  pairedDeviceId = newId;
  savePairedDeviceId(newId);
  pairingMode = false;

  Serial.print(F("*** 配对成功！新设备 ID: 0x"));
  Serial.println(newId, HEX);

  blinkLed(PAIRING_LED_BLINKS, 200);  // 慢闪 5 次表示配对成功
}

// ============================================================
// 去重判断
// ============================================================
bool isDuplicate(uint16_t devId, uint8_t cmd) {
  unsigned long now = millis();

  if (devId == lastDeviceId && cmd == lastCommand &&
      (now - lastRxTime) < DUPLICATE_WINDOW_MS) {
    return true;
  }

  lastDeviceId = devId;
  lastCommand  = cmd;
  lastRxTime   = now;
  return false;
}

// ============================================================
// LED 非阻塞闪烁
// 用法：blinkLed(次数, 每闪时长毫秒)
// ============================================================
void blinkLed(uint8_t count, uint16_t durationMs) {
  // 简单的阻塞式闪烁（用在初始化场景，不影响接收）
  for (uint8_t i = 0; i < count; i++) {
    digitalWrite(LED_PIN, HIGH);
    delay(durationMs);
    digitalWrite(LED_PIN, LOW);
    if (i < count - 1) {
      delay(durationMs);
    }
  }
}

// ============================================================
// LED 状态更新（在主循环中调用，用于非阻塞 LED）
// ============================================================
void updateLed() {
  if (ledActive && millis() > ledOffTime) {
    digitalWrite(LED_PIN, LOW);
    ledActive = false;
  }
}

// ============================================================
// EEPROM 读写配对信息
// ============================================================
#define EEPROM_MAGIC_ADDR        0x00   // 1 字节魔数
#define EEPROM_DEVICE_ID_ADDR    0x01   // 2 字节设备 ID
#define EEPROM_MAGIC             0xA5

void readPairedDeviceId() {
  uint8_t magic = EEPROM.read(EEPROM_MAGIC_ADDR);

  if (magic == EEPROM_MAGIC) {
    // 已配对
    uint8_t lo = EEPROM.read(EEPROM_DEVICE_ID_ADDR);
    uint8_t hi = EEPROM.read(EEPROM_DEVICE_ID_ADDR + 1);
    pairedDeviceId = (uint16_t)(hi << 8) | lo;
    pairingMode    = false;
  } else {
    // 首次上电，进入配对模式
    pairedDeviceId = 0x0000;
    pairingMode    = true;
  }
}

void savePairedDeviceId(uint16_t id) {
  EEPROM.write(EEPROM_DEVICE_ID_ADDR, id & 0xFF);
  EEPROM.write(EEPROM_DEVICE_ID_ADDR + 1, id >> 8);
  EEPROM.write(EEPROM_MAGIC_ADDR, EEPROM_MAGIC);
}
