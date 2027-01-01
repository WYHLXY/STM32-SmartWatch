/*
 * 文件名：Debug.h
 * 描述：USART2 调试串口打印（PA2 = TX，PA3 = RX，115200 8N1）
 *       接 USB-TTL 到电脑，串口助手就能看到各个任务的运行数据
 *       正式跑的时候把 DBG_ENABLE 改成 0，所有打印连同代码一起被裁掉
 */

#ifndef __DEBUG_H__
#define __DEBUG_H__

#include "main.h"

#define DBG_ENABLE      1       /* 0=关掉全部调试打印 */
#define DBG_TX_TIMEOUT  50      /* 单次发送超时(ms) */

#if DBG_ENABLE
void Debug_Printf(const char *fmt, ...);
#define DBG_LOG(...)    Debug_Printf(__VA_ARGS__)
#else
#define DBG_LOG(...)    do { } while (0)
#endif

#endif
