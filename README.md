# 433MHz 无线 PPT 翻页器

低成本、DIY 的无线 PPT 翻页遥控器。通过 433MHz 无线通信，手持发射端→USB 接收端→模拟键盘，控制电脑演示文稿上下翻页。

## 功能特性

- 两个按键：下一页 / 上一页
- 通过 433MHz 无线通信，室内距离 10–30 米（穿墙）
- 接收端通过 USB 插入电脑，模拟 HID 键盘，免驱、即插即用
- 兼容 PowerPoint / WPS / Google Slides / Keynote / LibreOffice Impress
- 发射端 CR2032 纽扣电池供电，深度休眠功耗 0.1µA，可用数年
- 支持设备配对，防止多遥控器串扰
- 全硬件成本约 ¥42（15 美元）

## 项目结构

```
appCueLight/
├── firmware/
│   ├── Protocol.h                       # 共享通信协议
│   ├── transmitter/transmitter.ino       # ATtiny85 发射端固件
│   └── receiver/receiver.ino             # Pro Micro 接收端固件
├── hardware/
│   ├── transmitter-schematic.md          # 发射端接线图
│   ├── receiver-schematic.md             # 接收端接线图
│   └── BOM.md                            # 物料清单
├── docs/
│   ├── protocol-spec.md                  # 协议规范
│   └── getting-started.md                # 制作与烧录指南
└── README.md
```

## 快速开始

1. 按 [物料清单](hardware/BOM.md) 采购元件
2. 按 [接线图](hardware/transmitter-schematic.md) 搭建发射端
3. 按 [接线图](hardware/receiver-schematic.md) 搭建接收端
4. 按 [制作指南](docs/getting-started.md) 烧录固件
5. 接收端插上电脑，按发射端按键，PPT 开始翻页

## 工作原理

```
┌──────────────────┐         ┌──────────────────┐         ┌──────────┐
│  发射端（遥控器）  │  433MHz │  接收端（USB）    │   USB    │  电脑    │
│                  │ ──────→ │                  │ ──────→ │          │
│  ATtiny85        │  ASK    │  Pro Micro       │  HID    │  PPT     │
│  + FS1000A       │         │  + XY-MK-5V      │  键盘   │  翻页    │
│  + 按键 + 电池    │         │  + LED           │         │          │
└──────────────────┘         └──────────────────┘         └──────────┘
```

按下按键 → 发射端发送 7 字节数据包 → 接收端解码校验 → 模拟键盘按 Page Down/Up → PPT 翻页

## 技术栈

| 层 | 技术 |
|----|------|
| 物理层 | 433MHz ASK, FS1000A TX, XY-MK-5V RX |
| 链路层 | RadioHead RH_ASK（Manchester 编码 + 16-bit CRC） |
| 协议层 | 7 字节自定义协议（同步头 + 设备 ID + 命令 + XOR 校验和） |
| 应用层 | USB HID Keyboard（Page Up / Page Down） |
| 发射端 MCU | ATtiny85, 1MHz, AVR deep sleep |
| 接收端 MCU | ATmega32U4（Arduino Pro Micro）, 16MHz |

## 成本估算

| 部分 | 人民币 |
|------|-------|
| 发射端 | ≈¥16 |
| 接收端 | ≈¥26 |
| **合计** | **≈¥42** |

## 许可

MIT License — 欢迎修改和二次创作。
