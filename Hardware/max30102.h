/**
  ******************************************************************************
  * @file    max30102.h
  * @brief   MAX30102 PPG/心率血氧传感器接口（I2C2，地址 0xAE，INT=PB12）。
  *          寄存器宏覆盖中断、FIFO、模式、SpO2 配置与 LED 电流(LED1/LED2/PILOT)。
  ******************************************************************************
  */
#ifndef __MAX30102_H__
#define __MAX30102_H__
#include "stm32l4xx_hal.h"
#include "i2c.h"

// MAX30102设备地址
#define MAX30102_ADDR        0xAE

// MAX30102寄存器地址
#define REG_INTR_STATUS_1      0x00
#define REG_INTR_STATUS_2      0x01
#define REG_INTR_ENABLE_1      0x02
#define REG_INTR_ENABLE_2      0x03
#define REG_FIFO_WR_PTR        0x04
#define REG_OVF_COUNTER        0x05
#define REG_FIFO_RD_PTR        0x06
#define REG_FIFO_DATA          0x07
#define REG_FIFO_CONFIG        0x08
#define REG_MODE_CONFIG        0x09
#define REG_SPO2_CONFIG        0x0A
#define REG_LED1_PA            0x0C
#define REG_LED2_PA            0x0D
#define REG_PILOT_PA           0x10

// INT引脚：你的PB12
#define MAX30102_INT_PIN       GPIO_PIN_12
#define MAX30102_INT_PORT      GPIOB

// 函数声明
/* 初始化并校验器件 ID，成功返回 1 */
uint8_t max30102_init(void);
/* 软复位器件 */
void max30102_reset(void);
/* 写寄存器，1=成功 0=失败 */
uint8_t max30102_Bus_Write(uint8_t Register_Address, uint8_t Word_Data);
/* 读寄存器，返回字节值 */
uint8_t max30102_Bus_Read(uint8_t Register_Address);
/* 从 FIFO 相关寄存器连读 6 字节 */
uint8_t max30102_FIFO_ReadBytes(uint8_t Register_Address, uint8_t* Data);
/* 读 INT(PB12) 引脚电平 */
uint8_t max30102_Read_INT(void);
/* 官方例程风格的写寄存器封装 */
void maxim_max30102_write_reg(uint8_t uch_addr, uint8_t uch_data);
/* 官方例程风格的读寄存器封装 */
void maxim_max30102_read_reg(uint8_t uch_addr, uint8_t *puch_data);
/* 读取一组 RED/IR 的 18 位 FIFO 样本，1=成功 */
uint8_t maxim_max30102_read_fifo(uint32_t *pun_red_led, uint32_t *pun_ir_led);
/* 清空 FIFO 读写指针与溢出计数 */
void max30102_flush_fifo(void);
#endif
