/*
 * 文件名：Bluetooth.h
 * 描述：经典蓝牙串口透传模块数据上报（HC-05 / JDY-31 / JY901B 等通用）
 *       硬件：USART3，PC10 = TX 接模块 RX，PC11 = RX 接模块 TX
 *       手机端用“蓝牙串口助手”一类 App 连上模块，就能收到 JSON 帧
 */

#ifndef __BLUETOOTH_H__
#define __BLUETOOTH_H__

#include "main.h"

/* ======================= 可改参数 ======================= */
#define BT_REPORT_PERIOD_MS     1000    /* 上报周期(ms)，1s 一帧；太快手机端会刷屏 */
#define BT_TX_TIMEOUT_MS        100     /* 单帧发送超时，9600 下 60 个字节约 62ms */
#define BT_KEEP_AWAKE           1       /* 1=上报期间禁止进STOP1（插电调试用，很费电） */

/* ======================= 对外接口 ======================= */
void BT_Init(void);                                 /* 上电握手，确认模块在线 */
void BT_SendString(const char *str);                /* 原始字符串透传 */
void BT_SendBytes(const uint8_t *data, uint16_t len);/* 需要发二进制时用 */
void BT_Report(void);                               /* 组一帧 JSON 发出去，1s 调一次 */

/* 心率/血氧由 menu.c 的测量函数回填：valid=0 表示这一轮没测到 */
void BT_PushHeartRate(int32_t hr, uint8_t valid);
void BT_PushSpO2(int32_t spo2, uint8_t valid);

/* 最近一次缓存值，给调试串口打印核对 */
int32_t BT_GetHeartRate(void);
int32_t BT_GetSpO2(void);

#endif
