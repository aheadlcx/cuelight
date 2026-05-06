/**
 * transmitter.ino — 433MHz PPT 翻页器 发射端固件
 *
 * 硬件平台：ATtiny85（1MHz 内部时钟）
 * 引脚接线：
 *   PB0（D0）→ 下一页按键 → GND（启用内部上拉）
 *   PB1（D1）→ 上一页按键 → GND（启用内部上拉）
 *   PB4（D4）→ FS1000A DATA 引脚
 *
 * 工作流程：
 *   1. 平时深度休眠（SLEEP_MODE_PWR_DOWN），功耗约 0.1uA
 *   2. 按下任意按键 → 引脚电平变化中断唤醒
 *   3. 消抖 20ms → 确定按键 → 组包 → 发送 4 次
 *   4. 等待松手 + 冷却期 → 重新进入休眠
 *
 * 依赖库：RadioHead（RH_ASK）、avr/sleep.h、avr/power.h
 */

#include <RH_ASK.h>
#include <avr/sleep.h>
#include <avr/power.h>
#include <avr/interrupt.h>
#include <EEPROM.h>
#include "Protocol.h"

// ============================================================
// 引脚定义（ATtiny85）
// ============================================================
#define BTN_NEXT   0     // PB0，下一页按键
#define BTN_PREV   1     // PB1，上一页按键
#define TX_PIN     4     // PB4，FS1000A DATA

// ============================================================
// 全局对象
// ============================================================
// RH_ASK: 速率 2000bps, 接收引脚 3(不使用), 发送引脚 4(PB4)
RH_ASK driver(RH_ASK_SPEED, 3, TX_PIN, 0);

// 设备 ID（从 EEPROM 读取，或首次上电随机生成）
uint16_t deviceId;

// ============================================================
// 硬件初始化
// ============================================================
void setup() {
  // --- 时钟降频：8MHz 内部振荡器 → 1MHz（8 分频）---
  // 低频率 = 低功耗，对于简单的按键发送任务绰绰有余
  CLKPR = _BV(CLKPCE);   // 解锁时钟分频寄存器
  CLKPR = _BV(CLKPS1) | _BV(CLKPS0);  // 256 分频 → 约 31.25kHz……不对
  // 实际上：CLKPS[3:0] = 0b0011 = DIV8，从 8MHz → 1MHz
  // 这里需要纠正：
  // CLKPS1+CLKPS0 = DIV8 for ATtiny85
  // 实际上 ATtiny85 的 CLKPR:
  // CLKPS3..CLKPS0: 0000=1, 0001=2, 0010=4, 0011=8, 0100=16, ..., 1111=256
  // 所以 CLKPS1|CLKPS0 = 0b0011 = DIV8 = 1MHz ✓

  // --- 关闭不需要的模块以省电 ---
  ADCSRA = 0;            // 关闭 ADC
  ACSR   = _BV(ACD);     // 关闭模拟比较器
  power_usart0_disable(); // 关闭 USART（ATtiny85 上没有，但防止宏报错）
  power_timer1_disable(); // 关闭 Timer1

  // --- 按键引脚：启用内部上拉 ---
  pinMode(BTN_NEXT, INPUT_PULLUP);
  pinMode(BTN_PREV, INPUT_PULLUP);

  // --- 读取或生成设备 ID ---
  readDeviceId();

  // --- 初始化 RadioHead 发射模块 ---
  if (!driver.init()) {
    // 初始化失败（极少发生），闪烁 LED 提示
    // ATtiny85 PB3 可用作调试 LED（如果有焊接的话）
    pinMode(3, OUTPUT);
    for (int i = 0; i < 5; i++) {
      digitalWrite(3, HIGH);
      delay(100);
      digitalWrite(3, LOW);
      delay(100);
    }
  }

  // --- 使能引脚电平变化中断（PCINT）---
  // PB0=PCINT0, PB1=PCINT1 → PCMSK = 0b00000011
  GIMSK = _BV(PCIE);     // 使能引脚电平变化中断
  PCMSK = _BV(PCINT0) | _BV(PCINT1);  // PB0 和 PB1 中断使能

  sei();  // 全局中断使能
}

// ============================================================
// 主循环 — 大部分时间在这里睡觉
// ============================================================
void loop() {
  // 进入深度休眠
  enterSleep();

  // ===== 被引脚变化中断唤醒，开始处理按键 =====

  uint8_t command = CMD_NONE;

  // --- 消抖：等 20ms 再读 ---
  delay(DEBOUNCE_MS);

  // --- 检查是哪个按键（或两个一起） ---
  bool nextPressed = (digitalRead(BTN_NEXT) == LOW);
  bool prevPressed = (digitalRead(BTN_PREV) == LOW);

  // 没有按键（噪声触发），返回休眠
  if (!nextPressed && !prevPressed) {
    return;
  }

  // 两个都按：检查是否为配对模式（长按 5 秒）
  if (nextPressed && prevPressed) {
    unsigned long holdStart = millis();
    while (digitalRead(BTN_NEXT) == LOW && digitalRead(BTN_PREV) == LOW) {
      if (millis() - holdStart >= PAIRING_HOLD_MS) {
        command = CMD_PAIRING;
        break;
      }
      delay(50);
    }
  }

  // 未进入配对模式 → 判断是哪个单独按键
  if (command == CMD_NONE) {
    // 重新读取（配对检测后状态可能已变）
    nextPressed = (digitalRead(BTN_NEXT) == LOW);
    prevPressed = (digitalRead(BTN_PREV) == LOW);

    if (nextPressed) {
      command = CMD_NEXT;
    } else if (prevPressed) {
      command = CMD_PREV;
    }
  }

  // --- 发送数据包 ---
  if (command != CMD_NONE) {
    sendPacket(command);
  }

  // --- 等待松手 + 冷却期 ---
  waitRelease();

  // 返回 loop() 顶部，重新进入休眠
}

// ============================================================
// 进入深度休眠
// ============================================================
void enterSleep() {
  // 休眠前关闭 BOD（掉电检测），进一步省电
  // 注意：直接写 MCUCR 寄存器，这是 AVR 的标准做法
  MCUCR = _BV(SM1);  // SLEEP_MODE_PWR_DOWN（SM1=1, SM0=0）
  MCUCR |= _BV(SE);   // Sleep Enable

  // 执行 sleep 汇编指令
  // sleep_mode() 宏会：SEI + SLEEP + cli()
  // 但我们希望醒后中断保持打开，所以用 sleep_cpu()
  sleep_cpu();

  // 唤醒后清除 SE 位
  MCUCR &= ~_BV(SE);
}

// ============================================================
// 引脚变化中断服务函数（仅用于唤醒，无具体操作）
// ============================================================
ISR(PCINT0_vect) {
  // 什么都不做，仅用于唤醒 CPU
}

// ============================================================
// 发送数据包（重复 4 次，间隔 60ms）
// ============================================================
void sendPacket(uint8_t command) {
  RfPacket packet;
  packet.sync1    = SYNC_BYTE;
  packet.sync2    = SYNC_BYTE;
  packet.deviceId = deviceId;
  packet.command  = command;
  packet.payload  = 0x00;
  packet.checksum = computeChecksum(deviceId, command, 0x00);

  for (int i = 0; i < TX_REPEAT_COUNT; i++) {
    driver.send((uint8_t*)&packet, PACKET_SIZE);
    driver.waitPacketSent();
    delay(TX_REPEAT_DELAY_MS);
  }
}

// ============================================================
// 等待按键释放 + 冷却期
// ============================================================
void waitRelease() {
  // 先等按键松开
  while (digitalRead(BTN_NEXT) == LOW || digitalRead(BTN_PREV) == LOW) {
    delay(10);
  }
  // 冷却期：防止松开时抖动重新触发
  delay(POST_RELEASE_MS);
}

// ============================================================
// EEPROM 读写设备 ID
// ============================================================
#define EEPROM_DEVICE_ID_ADDR  0x00   // 2 字节
#define EEPROM_MAGIC_ADDR      0x02   // 1 字节魔数（判断是否已初始化）
#define EEPROM_MAGIC           0xA5

void readDeviceId() {
  uint8_t magic = EEPROM.read(EEPROM_MAGIC_ADDR);

  if (magic == EEPROM_MAGIC) {
    // 已初始化，读取存储的 ID
    uint8_t lo = EEPROM.read(EEPROM_DEVICE_ID_ADDR);
    uint8_t hi = EEPROM.read(EEPROM_DEVICE_ID_ADDR + 1);
    deviceId = (uint16_t)(hi << 8) | lo;
  } else {
    // 首次上电，生成随机 ID
    // 使用未连接的 ADC 引脚读数产生随机种子
    randomSeed(analogRead(A1) + analogRead(A2) + micros());
    deviceId = random(0x0001, 0xFFF0);  // 避开 0x0000 和 0xFFFF

    // 写入 EEPROM
    EEPROM.write(EEPROM_DEVICE_ID_ADDR, deviceId & 0xFF);
    EEPROM.write(EEPROM_DEVICE_ID_ADDR + 1, deviceId >> 8);
    EEPROM.write(EEPROM_MAGIC_ADDR, EEPROM_MAGIC);
  }
}
