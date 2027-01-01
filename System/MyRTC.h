/**
  ******************************************************************************
  * @file    MyRTC.h
  * @brief   RTC 日历驱动接口（LSE 32.768kHz，24 小时制，纯寄存器实现）。
  *          时间通过全局数组 MyRTC_Time[] 交换，顺序：[年,月,日,时,分,秒]。
  ******************************************************************************
  */
#ifndef __RTC_H
#define __RTC_H

#include "stm32l4xx_hal.h"


/* 日期时间数组：[0]年(四位) [1]月 [2]日 [3]时 [4]分 [5]秒 */
extern int  MyRTC_Time[];

/* 初始化 RTC 时钟源/分频，并在首次上电时写入初始时间 */
void MyRTC_Init(void);
/* 把 MyRTC_Time[] 写入 RTC（设置时间前先改好该数组） */
void MyRTC_SetTime(void);
/* 从 RTC 读取当前时间到 MyRTC_Time[]（BCD 已转十进制） */
void MyRTC_ReadTime(void);

#endif
