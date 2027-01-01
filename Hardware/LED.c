/**
  ******************************************************************************
  * @file    LED.c
  * @brief   板载 LED 驱动（引脚 PB15）。
  *          硬件为低电平点亮：输出 RESET(0) 灯亮，输出 SET(1) 灯灭。
  ******************************************************************************
  */

#include "LED.h"
#include "gpio.h"
#include "stm32l4xx.h"                  // Device header


/**
  * @brief  LED 初始化。
  * @note   PB15 的时钟和输入/输出模式已由 CubeMX 生成的 MX_GPIO_Init() 配好，
  *         这里再调用一次，使引脚回到初始化后的默认状态。
  * @param  无
  * @retval 无
  */
void LED_Init(void)
{
	MX_GPIO_Init();
}

/**
  * @brief  点亮 LED（PB15 输出低电平，低有效）。
  * @param  无
  * @retval 无
  */
void LED_On(void)
{
	HAL_GPIO_WritePin(GPIOB, GPIO_PIN_15, GPIO_PIN_RESET);
}

/**
  * @brief  熄灭 LED（PB15 输出高电平）。
  * @param  无
  * @retval 无
  */
void LED_Off(void)
{
	HAL_GPIO_WritePin(GPIOB, GPIO_PIN_15, GPIO_PIN_SET);
}
