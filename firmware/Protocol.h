/**
 * Protocol.h — 433MHz PPT 翻页器 通信协议定义
 * 发射端和接收端共用此文件
 */

#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>

// ============================================================
// 数据包结构体（7 字节）
// ============================================================
typedef struct __attribute__((packed)) {
  uint8_t  sync1;      // 同步字节 1，固定 0xAA
  uint8_t  sync2;      // 同步字节 2，固定 0xAA
  uint16_t deviceId;   // 设备 ID（16 位），防止多遥控器串扰
  uint8_t  command;    // 命令码
  uint8_t  payload;    // 负载数据（备用）
  uint8_t  checksum;   // 校验和 = deviceId[低] ^ deviceId[高] ^ command ^ payload
} RfPacket;

// ============================================================
// 命令码定义
// ============================================================
#define CMD_NONE             0x00   // 空命令（保留）
#define CMD_NEXT             0x01   // 下一页（→ Page Down）
#define CMD_PREV             0x02   // 上一页（→ Page Up）
#define CMD_BATTERY_REPORT   0x03   // 电量报告（预留）
#define CMD_PAIRING          0xFF   // 配对请求

// ============================================================
// 协议常量
// ============================================================
#define PACKET_SIZE           7      // 数据包字节数
#define SYNC_BYTE             0xAA   // 同步字节值
#define TX_REPEAT_COUNT       4      // 每次按键重复发送次数
#define TX_REPEAT_DELAY_MS    60     // 重复发送间隔（毫秒）
#define DUPLICATE_WINDOW_MS   200    // 接收端去重窗口（毫秒）
#define PAIRING_HOLD_MS       5000   // 配对模式：两键同时按住 5 秒
#define DEBOUNCE_MS           20     // 按键消抖时间（毫秒）
#define POST_RELEASE_MS       200    // 松手后冷却期（毫秒）
#define PAIRING_LED_BLINKS    5      // 配对成功 LED 闪烁次数

// ============================================================
// RadioHead RH_ASK 配置
// ============================================================
#define RH_ASK_SPEED          2000   // 通信速率（bps），越低距离越远
#define RH_ASK_RX_PIN         2      // 接收端数据引脚（Pro Micro PD1）
#define RH_ASK_TX_PIN         4      // 发射端数据引脚（ATtiny85 PB4）

// ============================================================
// 校验和计算
// ============================================================
inline uint8_t computeChecksum(uint16_t deviceId, uint8_t command, uint8_t payload) {
  uint8_t lo = (uint8_t)(deviceId & 0xFF);
  uint8_t hi = (uint8_t)(deviceId >> 8);
  return lo ^ hi ^ command ^ payload;
}

#endif  // PROTOCOL_H
