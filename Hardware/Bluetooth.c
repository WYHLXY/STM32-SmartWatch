/*
 * 文件名：Bluetooth.c
 * 描述：USART3 蓝牙透传上报实现
 *       一帧格式（ASCII，\r\n 结尾）：
 *           {"step":1234,"hr":78,"spo2":98}
 *       hr / spo2 为 0 表示这一轮没测到（手指没贴 / 还没进对应页面）
 *       9600 8N1 下，一帧约 40 字节，约 42ms 发完
 */

#include "Bluetooth.h"
#include "usart.h"
#include "Pedometer.h"
#include "string.h"
#include "stdio.h"

/* 最近一次有效测量值：UI 任务写，蓝牙任务读，volatile 防止被优化 */
static volatile int32_t bt_heart_rate = 0;      /* 0 = 无效 */
static volatile int32_t bt_spo2       = 0;      /* 0 = 无效 */

/* ----------------------------------------------------------
 * 上电握手
 * 模块上电到能透传要 100~300ms，这里只发一句不含业务数据的话：
 * 手机第一次收到 "BT READY" 就说明链路是通的
 * ---------------------------------------------------------- */
void BT_Init(void)
{
    bt_heart_rate = 0;
    bt_spo2 = 0;

    BT_SendString("BT READY\r\n");
}

/* ----------------------------------------------------------
 * 原始字符串透传
 * ---------------------------------------------------------- */
void BT_SendString(const char *str)
{
    if (str == NULL) return;

    BT_SendBytes((const uint8_t *)str, (uint16_t)strlen(str));
}

/* ----------------------------------------------------------
 * 原始字节发送：阻塞式 + 超时，模块没接也不会把任务卡死
 * ---------------------------------------------------------- */
void BT_SendBytes(const uint8_t *data, uint16_t len)
{
    if ((data == NULL) || (len == 0)) return;

    HAL_UART_Transmit(&huart1, data, len, BT_TX_TIMEOUT_MS);
}

/* ----------------------------------------------------------
 * 组一帧 JSON 发出去
 * 步数直接问计步器，心率/血氧读缓存（UI 页测量时回填）
 * snprintf 只在这里用一次，栈开销不到 200 字节
 * ---------------------------------------------------------- */
void BT_Report(void)
{
    char     frame[64];
    uint32_t step = Pedometer_GetStepCount();
    int32_t  hr   = bt_heart_rate;
    int32_t  spo2 = bt_spo2;

    snprintf(frame, sizeof(frame),
             "{\"step\":%lu,\"hr\":%ld,\"spo2\":%ld}\r\n",
             (unsigned long)step, (long)hr, (long)spo2);

    BT_SendBytes((const uint8_t *)frame, (uint16_t)strlen(frame));
}

/* ----------------------------------------------------------
 * 心率回填：只有 40~200 BPM 才认，其余一律当无效
 * ---------------------------------------------------------- */
void BT_PushHeartRate(int32_t hr, uint8_t valid)
{
    if (valid && (hr >= 40) && (hr <= 200))
        bt_heart_rate = hr;
    else
        bt_heart_rate = 0;
}

/* ----------------------------------------------------------
 * 血氧回填：只有 60~100% 才认
 * ---------------------------------------------------------- */
void BT_PushSpO2(int32_t spo2, uint8_t valid)
{
    if (valid && (spo2 >= 60) && (spo2 <= 100))
        bt_spo2 = spo2;
    else
        bt_spo2 = 0;
}

/* 最近一次缓存值，调试串口打印核对用 */
int32_t BT_GetHeartRate(void)
{
    return bt_heart_rate;
}

int32_t BT_GetSpO2(void)
{
    return bt_spo2;
}
