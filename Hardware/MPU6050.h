/**
  ******************************************************************************
  * @file    MPU6050.h
  * @brief   MPU6050 六轴传感器驱动接口（I2C1）。原始数据为 int16_t，
  *          量程换算见 MPU6050.c 文件头：加速度 /2048 得 g，陀螺 /16.4 得 °/s。
  ******************************************************************************
  */
#ifndef __MPU6050_H
#define __MPU6050_H

/* 写单个寄存器 */
void MPU6050_WriteReg(uint8_t RegAddress, uint8_t Data);
/* 读单个寄存器，返回寄存器值 */
uint8_t MPU6050_ReadReg(uint8_t RegAddress);

/* 初始化 I2C、检测地址与 ID、配置量程采样率 */
void MPU6050_Init(void);
/* 读 WHO_AM_I，正常为 0x68 */
uint8_t MPU6050_GetID(void);
/* 一次读取加速度三轴与陀螺三轴原始值（指针输出，顺序 X/Y/Z） */
void MPU6050_GetData(int16_t *AccX, int16_t *AccY, int16_t *AccZ, 
						int16_t *GyroX, int16_t *GyroY, int16_t *GyroZ);

#endif
