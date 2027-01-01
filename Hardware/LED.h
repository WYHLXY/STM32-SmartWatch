/**
  ******************************************************************************
  * @file    LED.h
  * @brief   板载 LED 驱动接口（PB15，低电平点亮）。
  ******************************************************************************
  */
#ifndef __LED_H
#define __LED_H

/* 初始化 LED 引脚（内部复用 CubeMX 的 MX_GPIO_Init） */
void LED_Init(void);
/* 点亮 LED：PB15 输出低电平 */
void LED_On(void);
/* 熄灭 LED：PB15 输出高电平 */
void LED_Off(void);
#endif
