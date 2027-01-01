# STM32L431 多功能智能手表（FreeRTOS）

基于 STM32L431RCT6 的多功能手表/健康监测终端，使用 STM32 HAL + FreeRTOS，Keil MDK 工程，包含 OLED 多级菜单、传感器采集与蓝牙数据上报。

## 功能

- 表盘首页：时间、日期、电量显示，自动息屏 / STOP1 低功耗
- 日期与时间设置、滑动主菜单
- 秒表、手电筒（LED）
- 姿态仪、水平仪（MPU6050）
- 计步与久坐提醒
- 心率、血氧测量（MAX30102）
- 小恐龙游戏、表情包 / 猫猫动画
- 蓝牙串口数据上报，每秒一帧：`{"step":1234,"hr":78,"spo2":98}`
- 串口调试打印

## 硬件平台

- MCU：STM32L431RCT6（Cortex-M4F，LQFP64）
- 显示：OLED（I2C）
- 按键：K1 / K2 / K3
- 传感器：MPU6050（六轴）、MAX30102（心率 / 血氧）
- 其他：RTC、电池电压 ADC、LED、蓝牙串口模块
- 下载调试：ST-Link（SWD）

详细接线和蓝牙协议见 [`Hardware/说明.md`](Hardware/说明.md)。

## 开发环境

- STM32Cube FW_L4 V1.18.2（HAL 驱动）
- FreeRTOS V10.3.1（CMSIS-RTOS v2 封装）
- Keil MDK-ARM 5.43a
- 编译器：**Arm Compiler 5.06 update 5 (build 528)**（工程锁定 AC5）

> 工程里的 FreeRTOS 移植层是 `Middlewares/Third_Party/FreeRTOS/Source/portable/RVDS/ARM_CM4F`，只适用于 Arm Compiler 5。若切换到 AC6，需要自行改用对应编译器的 FreeRTOS port。

## 目录结构

| 路径 | 内容 |
| --- | --- |
| `Core/` | `main.c`、系统时钟、HAL 外设初始化、FreeRTOS 任务（`freertos.c`） |
| `Hardware/` | 板级驱动与业务：`menu.c`（页面调度）、`OLED.c`、`MPU6050.c`、`max30102.c`、`Pedometer.c`、`Sitting.c`、`SetTime.c`、`Key.c`、`LED.c`、`Bluetooth.c`、`Cat.c`、`dino.c`、`algorithm.c` 等 |
| `System/` | `MyRTC.c/.h` 实时时钟 |
| `Drivers/` | STM32L4 HAL 驱动与 CMSIS |
| `Middlewares/` | FreeRTOS 源码与 CMSIS-RTOS v2 |
| `MDK-ARM/` | Keil 工程 `Project.uvprojx`、启动文件 `startup_stm32l431xx.s` 与 RTE 配置 |
| `Project.ioc` | STM32CubeMX 工程文件 |

## 编译与下载

1. 用 Keil MDK 5.43a 打开 `MDK-ARM/Project.uvprojx`。
2. 确认器件包 `Keil.STM32L4xx_DFP.1.4.0` 和 Arm Compiler 5（AC5）已安装。
3. 打开 `Options for Target` → `Target` → `ARM Compiler`，应显示 `V5.06 update 5 (build 528)`。
4. 按 `F7` 编译，产物在 `MDK-ARM/1-1 Home Frist UI/`（`.axf` / `.hex`）。
5. 连接 ST-Link，按 `F8` 下载。

当前源码编译结果：`0 Error(s), 1 Warning(s)`，唯一警告是 `Hardware/max30102.c` 最后一行缺换行，不影响运行。

## 注意事项

- 源码为 GBK / UTF-8 混合编码、CRLF / LF 混合行尾，仓库通过 `.gitattributes` 设置 `* -text` 保留原始字节；编辑时不要批量转码或统一行尾，否则 Keil 中文注释可能乱码。
- `Core/Src/usart.c` 等 CubeMX 生成文件中有手工改动；重新用 CubeMX 生成代码前，请先在 `.ioc` 里配置对应外设，详见 `Hardware/说明.md`。
- 仓库已通过 `.gitignore` 忽略 Keil 编译产物、调试器用户文件、日志和备份文件。

## 许可证

仓库暂未添加 `LICENSE`。如果公开分享，请补充你选择的许可证；ST HAL、CMSIS、FreeRTOS 等第三方代码遵循各自原有许可证。
