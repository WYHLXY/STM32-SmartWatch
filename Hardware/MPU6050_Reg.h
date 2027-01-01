/**
  ******************************************************************************
  * @file    MPU6050_Reg.h
  * @brief   MPU6050 寄存器地址定义（地址值取自数据手册寄存器映射表）。
  ******************************************************************************
  */
#ifndef __MPU6050_REG_H
#define __MPU6050_REG_H

/* ---------------- 采样率、低通滤波与量程配置寄存器 ---------------- */
#define	MPU6050_SMPLRT_DIV		0x19
#define	MPU6050_CONFIG			0x1A
#define	MPU6050_GYRO_CONFIG		0x1B
#define	MPU6050_ACCEL_CONFIG	0x1C

/* ---------------- 测量数据输出寄存器：加速度(0x3B~40)、温度(0x41~42)、陀螺(0x43~48) ---------------- */
#define	MPU6050_ACCEL_XOUT_H	0x3B
#define	MPU6050_ACCEL_XOUT_L	0x3C
#define	MPU6050_ACCEL_YOUT_H	0x3D
#define	MPU6050_ACCEL_YOUT_L	0x3E
#define	MPU6050_ACCEL_ZOUT_H	0x3F
#define	MPU6050_ACCEL_ZOUT_L	0x40
#define	MPU6050_TEMP_OUT_H		0x41
#define	MPU6050_TEMP_OUT_L		0x42
#define	MPU6050_GYRO_XOUT_H		0x43
#define	MPU6050_GYRO_XOUT_L		0x44
#define	MPU6050_GYRO_YOUT_H		0x45
#define	MPU6050_GYRO_YOUT_L		0x46
#define	MPU6050_GYRO_ZOUT_H		0x47
#define	MPU6050_GYRO_ZOUT_L		0x48

/* ---------------- 运动/零运动检测阈值、中断引脚与状态寄存器 ---------------- */
#define	MPU6050_MOT_THR			0x1F	/* 运动检测阈值，1LSB=31.25mg */
#define	MPU6050_MOT_DUR			0x20	/* 运动检测持续时间，1LSB=1ms */
#define	MPU6050_ZRMOT_THR		0x21	/* 零运动检测阈值 */
#define	MPU6050_ZRMOT_DUR		0x22	/* 零运动检测持续时间 */
#define	MPU6050_INT_PIN_CFG		0x37	/* 中断引脚配置 */
#define	MPU6050_INT_ENABLE		0x38	/* 中断使能 */
#define	MPU6050_INT_STATUS		0x3A	/* 中断状态 */
#define	MPU6050_MOT_DETECT_CTRL	0x69	/* 运动检测控制 */

/* ---------------- 电源管理与器件 ID ---------------- */
#define	MPU6050_PWR_MGMT_1		0x6B
#define	MPU6050_PWR_MGMT_2		0x6C
#define	MPU6050_WHO_AM_I		0x75

#endif
