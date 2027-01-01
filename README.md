# STM32L431 多功能智能手表

一个从**面包板原型**走到 **V1.0 定制 PCB** 的嵌入式项目：基于 **STM32L431RCT6 + FreeRTOS**，实现 0.96 寸 OLED 多级菜单、RTC 时钟、MPU-6050 姿态/计步、MAX30102 心率/血氧、小游戏与动画、手电筒、秒表、久坐提醒，以及蓝牙 JSON 数据上报。

**技术栈：** C · STM32 HAL · FreeRTOS（CMSIS-RTOS v2）· Keil MDK · I²C / UART / ADC / RTC · 嘉立创 EDA

## 项目亮点

- **完整功能闭环**：12 项主菜单功能，覆盖显示、交互、传感器采集、低功耗和串口通信。
- **软硬件资料齐全**：包含 Keil MDK 工程、CubeMX `.ioc`、嘉立创 `.epro` 工程、64 引脚分配表，以及面包板原型和 V1.0 PCB 实物照片。
- **低功耗设计**：35 秒无操作自动息屏，普通页面进入 STOP1，K3/EXTI4 下降沿唤醒。
- **真实调试记录**：记录了中文乱码、MPU-6050 漂移、MAX30102 心率异常、飞线干扰、OLED 卡死 5 个开发问题与排查过程。

> 本项目为个人学习与求职展示项目；开发中的问题与处理说明见[排查记录](#开发中的问题与排查记录)。

## 实物与界面

<p align="center">
  <img src="docs/images/mainboard.jpg" alt="STM32L431 智能手表 V1.0 定制主板" width="72%"/>
</p>
<p align="center"><sub>图 1：V1.0 定制主板（4 层 PCB）：STM32L431RCT6、MPU-6050、MAX30102、TP4056 充电、8MHz/32.768kHz 晶振、侧边按键与电池线</sub></p>

<table>
<tr>
<td align="center" width="50%">
<img src="docs/images/home_clock.jpg" alt="首页时钟" width="100%"/><br/>
<sub>图 2：首页时钟界面（日期/时间/电量，底部“菜单 / 设置”）</sub>
</td>
<td align="center" width="50%">
<img src="docs/images/spo2.jpg" alt="血氧检测原型" width="100%"/><br/>
<sub>图 3：血氧检测（前期蓝板原型 + MAX30102 模块 + OLED，SpO₂ 约 98%）</sub>
</td>
</tr>
</table>

> 说明：图 2、图 3 为功能验证阶段的原型照片（图 3 使用蓝板 + 模块飞线验证传感器算法），图 1 为整合后的 V1.0 绿色定制 PCB 实物；V1.0 板在修正下方 P0 电源脚问题前不能直接上电。

## 系统框图

<p align="center">
  <img src="docs/images/system_block_diagram.svg" alt="STM32L431 智能手表系统框图" width="100%"/>
</p>
<p align="center"><sub>图 4：系统框图：电源子系统、STM32L431 主控与时钟/外设接口、FreeRTOS 软件任务</sub></p>

> 框图根据 `Project.ioc` 固件配置与嘉立创 V1.0 原理图整理，引脚与下方“核心引脚速查”及 `docs/STM32L431_SmartWatch_Pinout.xlsx` 一致。

## 面包板原型与功能验证

以下为面包板原型阶段的实测界面照片（核心板/蓝板 + 0.96 寸 OLED + MAX30102 心率/血氧模块 + LED），通过面包板和杜邦线飞线逐项验证显示、交互与传感器功能。

<table>
<tr>
<td align="center" width="33%">
<img src="docs/images/prototype/prototype_ui_switch.jpg" alt="原型 OLED 开关选项界面" width="100%"/><br/>
<sub>图 5：开关选项界面（OFF / ON）</sub>
</td>
<td align="center" width="33%">
<img src="docs/images/prototype/prototype_stopwatch.jpg" alt="原型 OLED 秒表界面" width="100%"/><br/>
<sub>图 6：秒表界面（00:00:00 / 开始 停止 清除）</sub>
</td>
<td align="center" width="33%">
<img src="docs/images/prototype/prototype_heart_rate.jpg" alt="原型 OLED 心率测量界面" width="100%"/><br/>
<sub>图 7：心率测量界面（手指按压 MAX30102 模块，BPM 134）</sub>
</td>
</tr>
<tr>
<td align="center" width="33%">
<img src="docs/images/prototype/prototype_datetime_set.jpg" alt="原型 OLED 日期时间设置界面" width="100%"/><br/>
<sub>图 8：日期时间设置界面（年 / 月 / 日）</sub>
</td>
<td align="center" width="33%">
<img src="docs/images/prototype/prototype_dino_game.jpg" alt="原型 OLED 小恐龙游戏界面" width="100%"/><br/>
<sub>图 9：小恐龙游戏界面（得分 00006）</sub>
</td>
<td align="center" width="33%">
<img src="docs/images/prototype/prototype_sedentary.jpg" alt="原型 OLED 久坐提醒设置界面" width="100%"/><br/>
<sub>图 10：久坐提醒设置界面（SEDENTARY SET，04:43 / 30min）</sub>
</td>
</tr>
<tr>
<td align="center" width="33%">
<img src="docs/images/prototype/prototype_pedometer.jpg" alt="原型 OLED 当前步数界面" width="100%"/><br/>
<sub>图 11：计步界面（当前步数 00000）</sub>
</td>
<td align="center" width="33%">
<img src="docs/images/prototype/prototype_emoji.jpg" alt="原型 OLED 表情包界面" width="100%"/><br/>
<sub>图 12：表情包界面</sub>
</td>
<td align="center" width="33%">
<img src="docs/images/prototype/prototype_spo2.jpg" alt="原型 OLED 血氧测量界面" width="100%"/><br/>
<sub>图 13：血氧测量界面（手指按压 MAX30102 模块，SpO2 099%）</sub>
</td>
</tr>
</table>

## 功能一览

| 分类 | 功能 | 说明 |
| --- | --- | --- |
| 系统 | FreeRTOS 任务框架 | `StartDefaultTask` / `WatchUI` / `TaskBT` 三个任务，TIM2 提供 1ms 时基中断 |
| 表盘 | 首页时钟 | 日期（YYYY-MM-DD）、时间（HH:MM:SS）、电池图标与百分比；K1/K2 高亮“菜单/设置”，K3 进入 |
| 时间 | 日期时间设置 | 设置页调整 RTC 日期时间，掉电由 32.768kHz LSE + 备份域维持计时 |
| 菜单 | 滑动主菜单 | 12 项：返回、秒表、手电筒、姿态仪、小恐龙游戏、表情包、水平仪、血氧、心率、计步、久坐、猫猫动画 |
| 工具 | 秒表 | 1ms 时基；K3 开始/暂停，K1/K2 清零；运行期间禁止进入 STOP1 |
| 工具 | 手电筒 | PB15 低电平点亮白色 LED1（XL-302UWC）；K3 切换 ON/OFF；常亮期间禁止 STOP1 |
| 运动 | 姿态仪 | MPU-6050 加速度/角速度姿态显示 |
| 运动 | 水平仪 | 基于 MPU-6050 倾角的水平气泡显示 |
| 健康 | 心率测量 | MAX30102 PPG 信号 → 心率 BPM |
| 健康 | 血氧测量 | MAX30102 红光/红外 PPG → SpO₂ 百分比（原型实测约 98%） |
| 健康 | 计步器 | MPU-6050 后台 10ms 轮询计步，显示步数与距离；短按 K3 退出、长按 K3 清零 |
| 健康 | 久坐提醒 | 后台计时 + 运动检测，30/40 分钟两档可选；超时在首页弹窗提醒，K3 确认 |
| 娱乐 | 小恐龙游戏 | 跑酷/跳跃/障碍计分；K3 开始/跳跃/重开，K1/K2 退出 |
| 娱乐 | 表情包 / 猫猫动画 | 8 帧表情切换与多帧猫猫跳舞动画 |
| 通信 | 蓝牙数据上报 | `TaskBT` 每秒一帧 JSON：`{"step":1234,"hr":78,"spo2":98}`，huart1（USART1，9600 8N1） |
| 通信 | 串口调试日志 | `DBG_LOG` 走 huart2（USART2，9600 8N1） |
| 低功耗 | 自动息屏 / STOP1 | 35s 无操作自动息屏；普通页面进入 STOP1，K3（PA4/EXTI4）下降沿唤醒；计步/手电筒/秒表仅关屏不休眠 |

完整功能清单（含操作方式、源码位置、状态）见 [`docs/STM32L431_SmartWatch_Pinout.xlsx`](docs/STM32L431_SmartWatch_Pinout.xlsx) 的“功能清单”工作表。

## 硬件架构

### 主要器件

| 位号 | 器件/型号 | 功能 | 连接/接口 |
| --- | --- | --- | --- |
| U1 | STM32L431RCT6（LQFP64） | 主控，Cortex-M4F 80MHz，256KB Flash / 64KB SRAM | 3.3V 供电，SWD 调试 |
| U2 | MPU-6050 | 六轴加速度计 + 陀螺仪 | 硬件 I2C1：PB6=SCL、PB7=SDA |
| U6 | MAX30102EFD+T | 心率 / 血氧 PPG 传感器 | 硬件 I2C2：PB10=SCL、PB11=SDA；INT 接 PB14；U7 提供 1.8V |
| U7 | TPS7A2018PDBVR | 1.8V LDO，为 MAX30102 供电 | 输入 3V3 |
| — | 0.96 寸 128×64 OLED（外接模块） | 显示界面 | 4P 排针 H2：GND、3V3、PB8=SCL、PB9=SDA（软件 I2C） |
| U4 | TP4056-MS | 单节锂电池线性充电 | USB Micro-B +5V 输入，充电/充满指示 LED3（红）/ U5（绿） |
| U3 | 302530 锂电池 | 系统电源 | 接 VBAT+ |
| LDO1 | ME6211C33M5G-N | 3.3V / 500mA LDO | 输入经 Q1 开关后的 VBAT，输出 3V3 |
| Q1 / Q2 | SI2301 P-MOS / SS8050 NPN | 电源自锁开关 | SW2 开机拉低 Q1 栅极，PA1/CTL 经 Q2 保持导通 |
| Q3 | SI2301 P-MOS | 电池 ADC 分压开关 | 栅极接 PC2/BAT_ADC_INT，R24 上拉 |
| X1 / X2 | 8MHz / 32.768kHz 晶振 | HSE / LSE 时钟 | PH0/PH1；PC14/PC15 |
| SW1 | 复位键 | NRST 复位 | 10k 上拉 + 100nF 电容 |
| SW2 / SW3 / SW4 | 侧边按键 | 电源键/K3；K1；K2 | PA4（EXTI4）；PB1；PA6 |
| LED1 / LED2 | 白光 LED / 电源指示灯 | 手电筒 / 上电指示 | PB15 低电平点亮 / 3V3 |
| H1 | 4P 2.54mm 排针 | ST-Link SWD 下载调试 | 1=SWCLK，2=SWDIO，3=GND，4=3V3 |
| H2 | 4P 2.54mm 母座 | OLED 显示接口 | 1=GND，2=3V3，3=I2C_SCL(PB8)，4=I2C_SDA(PB9) |

- **PCB**：4 层板（TOP/BOTTOM 信号层，内层 GND/PWR），嘉立创专业版工程见 [`docs/hardware/STM32L431_SmartWatch_V1.0.epro`](docs/hardware/STM32L431_SmartWatch_V1.0.epro)。
- **电源路径**：USB +5V → TP4056 充电 → 锂电池 → Q1 电源开关 → ME6211C33 3.3V → MCU/传感器/OLED；TPS7A2018 产生 1.8V 给 MAX30102。
- **电池采样**：VBAT+ → Q3 → R14(1k)/R15(4k) 分压 → PC0（ADC1_IN1）；PC2 控制 Q3 栅极。

### 核心引脚速查

> 完整 64 引脚（含电源/地/悬空脚、PCB 原始网络、固件配置、核对备注）见 [`docs/STM32L431_SmartWatch_Pinout.xlsx`](docs/STM32L431_SmartWatch_Pinout.xlsx)。

| MCU 引脚 | 脚号 | PCB 网络 / 连接 | 用途与说明 |
| --- | --- | --- | --- |
| PA9 / PA10 | 42 / 43 | NC（V1.0 未引出） | USART1 TX/RX，9600 8N1，蓝牙 `huart1` |
| PA2 / PA3 | 16 / 17 | NC（V1.0 未引出） | USART2 TX/RX，9600 8N1，调试 `huart2` |
| PB6 / PB7 | 58 / 59 | I2C1_SCL / I2C1_SDA → U2(23/24) | 硬件 I2C1，MPU-6050 |
| PB8 / PB9 | 61 / 62 | I2C_SCL / I2C_SDA → H2(3/4) | 软件 I2C，OLED 显示 |
| PB10 / PB11 | 29 / 30 | I2C2_SCL / I2C2_SDA → U6(2/3) | 硬件 I2C2，MAX30102 |
| PB14 | 35 | INT → U6(13)、R23 | 板载 MAX30102 中断（固件宏误写为 PB12） |
| PB12 | 33 | NC | 固件 `max30102.h` 定义的中断脚，实际未连接 |
| PB1 | 27 | Key1 → SW3、R12 | K1 输入（上拉） |
| PA6 | 22 | Key2 → SW4、R11 | K2 输入（上拉） |
| PA4 | 20 | Key3 → R7、D1 → SW2 | K3/电源键输入，EXTI4 下降沿唤醒 |
| PB15 | 36 | LED → LED1、R4 | 手电筒白光 LED，低电平点亮 |
| PC0 | 8 | ADC → R14/R15 | ADC1_IN1 电池电压采样 |
| PC2 | 10 | BAT_ADC_INT → Q3 栅极、R24 | 电池分压开关控制（输出） |
| PA1 | 15 | CTL → R10 → Q2 基极 | 电源自锁控制（固件尚未初始化，见下方问题） |
| PA13 / PA14 | 46 / 49 | SWDIO / SWCLK → H1(2/1) | ST-Link SWD |
| PC14 / PC15 | 3 / 4 | OSC32_IN / OSC32_OUT → X2 | 32.768kHz RTC 晶振 |
| PH0 / PH1 | 5 / 6 | OSC_IN / OSC_OUT → X1 | 8MHz HSE 晶振 |
| NRST | 7 | NRST → SW1、R1、C9 | 硬件复位 |
| VDD | 13/19/32/64 | 3V3 | 数字/模拟电源 |
| VSS | 12/18/31/63 | GND | 数字/模拟地 |
| **VSS (Pin47)** | **47** | **3V3（❌ 错误）** | **应接 GND，当前与 3V3 反接，必须修正** |
| **VDD (Pin48)** | **48** | **GND（❌ 错误）** | **应接 3V3，当前与 GND 反接，必须修正** |
| PB2 | 28 | GND（⚠ 非常规） | PB2 为 GPIO，建议断开地线 |
| BOOT0/PH3 | 60 | GND | BOOT0=0，从主 Flash 启动 |

## 开发环境与编译下载

| 项目 | 版本/配置 |
| --- | --- |
| IDE | Keil MDK-ARM 5.43a（`F:\Keil5\MDK\UV4\UV4.exe`） |
| 编译器 | **Arm Compiler 5.06 update 5 (build 528)**，工程锁定 AC5 |
| 器件包 | `Keil.STM32L4xx_DFP.1.4.0` |
| HAL | STM32Cube FW_L4 V1.18.2 |
| RTOS | FreeRTOS V10.3.1 + CMSIS-RTOS v2，移植层 `RVDS/ARM_CM4F` |

编译步骤：

1. 用 Keil MDK 5.43a 打开 `MDK-ARM/Project.uvprojx`。
2. 打开 `Options for Target` → `Target`，`ARM Compiler` 应显示 `V5.06 update 5 (build 528)`。
3. 按 `F7` 编译，产物输出到 `MDK-ARM/1-1 Home Frist UI/`（目录名沿用工程原拼写），生成 `.axf` / `.hex`。
4. ST-Link 按 `H1` 丝印连接：`SWCLK、SWDIO、GND、3V3`，按 `F8` 下载，按 `SW1` 复位。

当前源码构建结果：**0 Error(s), 1 Warning(s)**，唯一警告为 `Hardware/max30102.c` 文件末尾缺少换行，不影响运行。

> **AC5/AC6 注意**：FreeRTOS 的 `portable/RVDS/ARM_CM4F` 移植层仅适用于 Arm Compiler 5；若切换到 AC6，需要改用 GCC/ARMCLANG 对应的 FreeRTOS port 并重新验证启动文件与汇编语法。工程默认保持在 AC5。

> **CubeMX 注意**：`Core/Src` 下有手工改动（如 `usart.c`、`gpio.c`），重新生成前请先同步修改 `Project.ioc` 并备份工程；源码为 GBK/UTF-8 混合编码、CRLF/LF 混合行尾，仓库已用 `.gitattributes` 设置 `* -text` 保留原始字节。

## 软件结构

| 路径 | 内容 |
| --- | --- |
| `Core/Src/main.c` | 时钟配置（HSE 8MHz → PLL → 80MHz）、外设初始化、FreeRTOS 启动 |
| `Core/Src/freertos.c` | `WatchUI`（页面调度）、`TaskBT`（蓝牙周期上报）等任务 |
| `Core/Src/gpio.c` / `tim.c` / `adc.c` / `i2c.c` / `usart.c` | CubeMX 生成的外设初始化（含手工修改） |
| `Hardware/menu.c` | 首页时钟、设置页、12 项菜单及各功能页面调度 |
| `Hardware/Key.c` | 三按键扫描、长短按判定、35s 自动息屏、STOP1 休眠/EXTI4 唤醒 |
| `Hardware/OLED.c` | 0.96 寸 OLED 软件 I2C 驱动、显存刷新、反显区域 |
| `Hardware/MPU6050.c` | MPU-6050 初始化与加速度/角速度读取（硬件 I2C1） |
| `Hardware/max30102.c` | MAX30102 初始化与 FIFO 读取（硬件 I2C2，软件轮询） |
| `Hardware/algorithm.c` | 心率/血氧 PPG 算法 |
| `Hardware/Pedometer.c` / `Sitting.c` | 计步与久坐提醒（纯软件轮询 MPU-6050，无需 INT） |
| `Hardware/LED.c` / `dino.c` / `Cat.c` / `SetTime.c` | 手电筒、小恐龙游戏、猫猫动画、时间设置 |
| `Hardware/Bluetooth.c` | JSON 打包与 Bluetooth 上报（huart1 已配置为 USART1） |
| `System/MyRTC.c` | RTC 驱动，使用 LSE 32.768kHz |
| `docs/` | 实物照片、嘉立创 `.epro` 工程、引脚与功能 Excel |

### 串口与协议

- **蓝牙上报（huart1）**：USART1 异步，PA9=TX、PA10=RX，**9600 8N1**；`TaskBT` 每秒发送一帧：`{"step":1234,"hr":78,"spo2":98}\r\n`。
- **调试日志（huart2）**：USART2 异步，PA2=TX、PA3=RX，**9600 8N1**，由 `DBG_LOG` 宏输出。
- 旧版 `Hardware/说明.md` 中的 “USART3 PC10/PC11、115200” 是早期方案描述，与当前源码和 V1.0 PCB 不符；本 README / Excel 以实际代码和 `.epro` 为准。

## 硬件版本说明（V1.0）

以下问题来自 `docs/hardware/STM32L431_SmartWatch_V1.0.epro`（嘉立创专业版原理图 + PCB）与 `Project.ioc` / `Hardware` 源码的逐项对照；详细表见 [`docs/STM32L431_SmartWatch_Pinout.xlsx`](docs/STM32L431_SmartWatch_Pinout.xlsx) 的“核对与待办”。

> **⚠️ 硬件修订提醒（V1.0）**
> **U1 的 47 脚（VSS）接到的网络是 `3V3`，48 脚（VDD）接到的网络是 `GND`，电源脚接反**。在修正原理图/PCB 之前，**不要给 V1.0 新板打样或上电**。其余差异见下表与 Excel 的“核对与待办”页。

| 优先级 | 问题 | 现状 | 修正建议 |
| --- | --- | --- | --- |
| **P0** | U1 电源脚 47/48 接反 | Pin47（VSS）网络为 `3V3`，Pin48（VDD）网络为 `GND`（原理图导线与 PCB PAD_NET 均确认） | 对调为 47→GND、48→3V3；**修正前不要打样/上电** |
| P1 | PA1/CTL 电源自锁未驱动 | 原理图 pin15（PA1）经 R10 接 Q2 基极，用于保持 Q1 导通；但 `Project.ioc` 无 PA1、`gpio.c` 未初始化 PA1 | 在 `MX_GPIO_Init` 增加 PA1 推挽输出并置高；设计关机逻辑时拉低释放自锁 |
| P1 | MAX30102 INT 不一致 | PCB 的 `INT` 接 PB14（Pin35，R23 上拉）；`max30102.h` 却定义 `MAX30102_INT_PIN=GPIO_PIN_12`（PB12，未连接） | 若启用中断：固件改为 PB14 并配置输入/EXTI；若保持轮询：删除 PB12 宏避免误解 |
| P1 | USART1/USART2 未引出 | V1.0 PCB 中 PA9/PA10（USART1）和 PA2/PA3（USART2）均无网络、无排针 | V1.0 飞线接 TX/RX/GND 使用蓝牙/调试；下一版增加 4P 蓝牙排针和调试排针 |
| P1 | PB2 接地 | U1 Pin28（PB2）直接接 GND（PB2 是 GPIO，非常规） | 建议断开接地，保留 GPIO 或作其他用途 |
| P2 | PC3 未连接但固件仍输出 | `gpio.c` 配 PC3 输出低，`menu.c` 首页 K3 长按会同时写 PC2 高、PC3 低；PCB 上 PC3 无网络 | 清理旧板逻辑；若 K3 长按原意是关机，应改为控制 PA1/CTL 自锁 |
| P2 | VBAT 脚（Pin1）分压供电 | R17(1k) 接 VBAT+、R16(1k) 到 GND、C18 100nF；Pin1 约为电池电压一半 | 复核是否笔误；常规应直连 3V3 或接备份电池，保证 1.55–3.6V 且低内阻 |
| P2 | 元件库字段不一致 | 部分元件 `Value` 与 `Manufacturer Part` 不一致（如 C16/C17 标 1uF 但 MPN 为 100nF 型号；R21/R22 标 4.7kΩ 但 MPN 为 10kΩ 型号） | 导出 BOM 下单前逐项核对 Value 与 MPN/LCSC 编号 |

除以上条目外，引脚、时钟、I2C、SWD、按键、LED 等连接与固件配置已在 Excel 中逐脚标注。

## 开发中的问题与排查记录

下面记录开发过程中遇到的几个典型问题、排查思路和处理结果。部分问题只定位到可疑方向，未做过度推断。

### 1. 中文显示乱码：文件编码不一致
调试时，如果代码或显示内容里带有中文，屏幕会显示乱码。排查后确认是**文件编码没选对**：源码实际使用的是 **GB2312** 编码，但当时按 UTF-8 方式处理，两者不一致，于是中文变成了乱码。把工程和编辑器的编码统一为 GB2312 后，显示恢复正常；后续修改源码时也保持原编码，避免再次出现同样的问题。

### 2. 陀螺仪漂移、计步数据不稳定：软件 I²C 改硬件 I²C
使用 MPU-6050 做姿态和计步时，**陀螺仪读数存在漂移**，采集到的数据不够理想，计步效果也受到影响。最初使用软件 I²C 读取 MPU-6050，后来改为硬件 I²C1（PB6=SCL、PB7=SDA）。改用硬件 I²C 后，数据采集稳定下来，问题得到解决。

这里记录的是陀螺仪读数漂移和采集稳定性问题，与心率、血氧无关。

### 3. 心率测量异常：读数偏高与输出不稳定
心率部分调试中出现了两类现象，都属于**心率读数异常，不是心率或血氧“漂移”**。

**第一类是数值异常偏高。** 调试 MAX30102 时，第一次测得 **224 BPM**，另一张现场照片中显示 **240 BPM**，都明显偏离正常范围。

**第二类是输出不稳定。** 页面原本的设计是：手指离开时显示“--”，手指放上去后显示测量数值。但实际测试时，有时手指长时间放在 MAX30102 上，屏幕仍然一直显示“--”，没有正常给出读数。最初采用倒计时方案，倒计时结束后给出结果，但后续多次出现**倒计时已经结束、结果却没有显示**的情况。后来把倒计时改成了**柱状信号条（柱状图）**：手指放上去后，柱状条随采集信号逐渐增长，用来反映当前信号状态，等信号达到条件后再显示结果。

**处理说明：** 这两部分心率调试都是借助 AI 完成的，我本人对背后的原因和具体实现没有完全理解；再加上所用的 MAX30102 模块本身也存在一定局限和缺陷，因此这里只记录现象和改动结果，不对根因下结论。

<p align="center">
  <img src="docs/images/issues/heart_rate_240.jpg" alt="MAX30102 心率测量异常读数 240 BPM 现场照片" width="58%"/>
</p>
<p align="center"><sub>图 14：心率页面异常读数现场照片（OLED 显示 BPM: 240）</sub></p>

### 4. 面包板飞线干扰：转向自制 PCB
原型阶段使用面包板、杜邦线和模块飞线搭建电路，测试中存在干扰，读数与运行不够稳定。为了改善连接可靠性和抗干扰能力，后续设计并制作了 V1.0 定制 PCB。目前 PCB 方案仍在继续完善；V1.0 已知的硬件问题另见[硬件版本说明](#硬件版本说明v10)。

### 5. OLED 画面卡住、显示错乱：复位后恢复
运行过程中遇到过 OLED 卡住的情况：屏幕停在当前界面，时间区域显示成错乱字符（对应现场照片）。按复位键后画面恢复正常。

初步怀疑是 **OLED 底层驱动没有处理好**，可能与驱动初始化、显存刷新或软件 I²C 时序有关；目前还没有定位到具体根因，也还没有稳定的修复方案。当前的处理方式是通过复位恢复运行，后续需要继续检查 OLED 驱动和刷新逻辑。

<p align="center">
  <img src="docs/images/issues/oled_freeze.jpg" alt="OLED 画面卡住、显示错乱现场照片" width="72%"/>
</p>
<p align="center"><sub>图 15：OLED 画面卡住/显示错乱现场照片（时间区域字符异常，复位后恢复）</sub></p>

## 许可证

仓库暂未添加 `LICENSE`，公开分享前请选择许可证；ST HAL、CMSIS、FreeRTOS 等第三方代码遵循各自原有许可证。
