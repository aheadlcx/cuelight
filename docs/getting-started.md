# 制作与烧录指南

## 准备工具

- Arduino IDE（1.8 或 2.x，推荐 2.x）
- 烙铁 + 焊锡丝 + 松香
- 面包板 + 杜邦线（调试用）
- 万用表（调试用）
- 一台充当 ISP 烧录器的 Arduino UNO（给 ATtiny85 烧录用）

---

## 第一步：安装依赖库

在 Arduino IDE 中打开 **库管理器**（Tools → Manage Libraries），搜索并安装：

1. **RadioHead**（作者：AirSpayce，版本 ≥ 1.131）
   - 这是 433MHz 通信的核心库

不需要额外安装 `Keyboard.h` 和 `EEPROM.h`，它们是 Arduino AVR 核心自带的。

---

## 第二步：安装 ATtiny85 开发板支持

1. Arduino IDE → File → Preferences → Additional Boards Manager URLs，填入：
   ```
   https://drazzy.com/package_drazzy.com_index.json
   ```
2. Tools → Board → Boards Manager，搜索 **ATTinyCore**，安装（作者：Spence Konde）
3. 安装完成后，Tools → Board 中选择 **ATtiny85 (No bootloader)**

---

## 第三步：搭建 ISP 烧录器（用 UNO 烧录 ATtiny85）

1. 打开 Arduino IDE → File → Examples → 11.ArduinoISP → **ArduinoISP**，烧录到 UNO
2. 按照下表连接 UNO 和 ATtiny85：

| Arduino UNO | ATtiny85 引脚 |
|-------------|-------------|
| D13 (SCK) | PB2（脚 7） |
| D12 (MISO) | PB1（脚 6） |
| D11 (MOSI) | PB0（脚 5） |
| D10 (SS) | PB5 / RESET（脚 1） |
| 5V | VCC（脚 8） |
| GND | GND（脚 4） |

3. 在 UNO 的 RESET 和 GND 之间接一个 **10µF 电解电容**（防止 UNO 自己复位）

4. Arduino IDE 设置：
   - Tools → Board → ATtiny85 (No bootloader)
   - Tools → Clock → **1 MHz (internal)**
   - Tools → Programmer → **Arduino as ISP**
   - Tools → Burn Bootloader（这步实际不会烧 bootloader，但会设置正确的熔丝位）

---

## 第四步：烧录发射端固件

1. 打开 `firmware/transmitter/transmitter.ino`（需要将 `Protocol.h` 放在同目录下；实际上 Arduino IDE 会把 .ino 和 .h 都加载）
   > **重要提示**：将 `Protocol.h` 拷贝到 Arduino IDE 的 sketch 目录，与 `transmitter.ino` 同在 `transmitter/` 目录下。由于 Arduino IDE 在编译前会先把 sketch 拷贝到临时目录，你需要确保 `Protocol.h` 也被包含。最简单的方式是确保所有文件在同一目录下，并且 `#include "Protocol.h"` 使用双引号。

2. 确认设置：
   - Board → ATtiny85 (No bootloader)
   - Clock → 1 MHz (internal)
   - Programmer → Arduino as ISP

3. Sketch → **Upload Using Programmer**

4. 看到 "Done uploading" 即成功

---

## 第五步：烧录接收端固件

1. 用 Micro USB 线将 Pro Micro 连接到电脑
2. 确保 `Protocol.h` 在 `receiver/` 目录下，与 `receiver.ino` 同目录
3. Arduino IDE 设置：
   - Tools → Board → **Arduino Micro**（或 **SparkFun Pro Micro**）
   - 端口 → 选择对应的串口
4. 点击 **Upload** 按钮
5. 如果上传失败（Pro Micro 进入不了下载模式），在编译完成后、上传开始前快速按一下板上的 **RESET** 按钮（或连续按两下），看到 "Uploading..." 即可

---

## 第六步：测试

### 功能测试

1. 接收端插上电脑 USB，打开 Arduino IDE 的 **串口监视器**（波特率 9600）
2. 发射端装好电池，分别按下 "下一页" 和 "上一页" 按键
3. 串口监视器应输出：
   ```
   → 下一页 (Page Down)
   ← 上一页 (Page Up)
   ```

### PPT 测试

1. 打开 PowerPoint / WPS / Google Slides 的任意演示文稿
2. 按下发射端 "下一页" 按键 → PPT 应翻到下一页
3. 按 "上一页" 按键 → PPT 回到上一页

### 配对测试

1. 接收端首次上电（EEPROM 为空），自动进入配对模式
2. 按住发射端 **两个按键同时** 5 秒以上
3. 接收端 LED 慢闪 5 次，串口输出 `*** 配对成功！`
4. 之后只有已配对的遥控器能控制该接收端

---

## 常见问题

### 发射端：距离近、丢包多
- 检查 FS1000A 的 100µF 电容是否焊接牢固
- 检查天线是否焊好、长度是否够 17.3cm
- 尝试把 ATtiny85 时钟频率提高到 8MHz（注意功耗会增大）

### 接收端：接不到数据
- 检查 XY-MK-5V 的 VCC 是否为 5V（用万用表量）
- 检查 DATA 引脚是否接在 Pro Micro 的 D2
- 打开串口监视器，看是否有 `[丢弃]` 输出（同步头错误/校验和错误）
- 把 Antenna 拉直并远离 Pro Micro 的铜箔面

### 电脑不识别键盘
- Pro Micro 被识别为 "Arduino Micro" 串口时，不代表键盘功能正常
- 打开记事本，按发射端按键，看是否有 Page Up/Page Down 的效果（光标会动）
- 如果串口正常输出 `→ 下一页` 但键盘不工作，检查 `Keyboard.begin()` 是否被调用

### Pro Micro 变砖 / 上传说失败
- 拔掉 USB，按住 RESET 不放，插入 USB，松开 RESET → 进入 8 秒下载窗口
- 或者：连接 RST 和 GND 两次快速短接（进入 DFU 模式）
- 重试上传
