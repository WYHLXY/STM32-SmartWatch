/**
  ******************************************************************************
  * @file    MPU6050.c
  * @brief   MPU6050 六轴（加速度+陀螺仪）驱动，硬件 I2C1：PB6=SCL、PB7=SDA，
  *          AF4 开漏复用并强制上拉。7 位地址 AD0=低为 0x68（写 0xD0），
  *          AD0=高为 0x69（写 0xD2），WHO_AM_I 寄存器值固定为 0x68。
  *          本工程量程：陀螺 ±2000°/s（16.4 LSB/(°/s)），加速度 ±16g
  *          （2048 LSB/g）；采样率约 20Hz，DLPF 带宽约 5Hz。
  *          读取失败时返回上一次有效缓存 last_acc/last_gyro，避免上层拿到异常零值。
  ******************************************************************************
  */
#include "stm32l4xx.h"                  // Device header
#include "i2c.h"
#include "MPU6050_Reg.h"
#include "Debug.h"

#define MPU6050_ADDR_DEFAULT  0xD0		// 0x68<<1，AD0 接低电平
#define MPU6050_ADDR_ALT      0xD2		// 0x69<<1，AD0 接高电平

/* 运行时可变的本机 I2C 地址，WHO_AM_I 验证后确定 */
static uint8_t mpu_addr = MPU6050_ADDR_DEFAULT;

/* 静态缓存上次有效数据，I2C 失败时返回 */
static int16_t last_acc[3] = {0, 0, 0};
static int16_t last_gyro[3] = {0, 0, 0};

/**
  * @brief  写 MPU6050 单个寄存器（I2C 内存写，8 位寄存器地址，超时 20ms）。
  * @param  RegAddress 寄存器地址，见 MPU6050_Reg.h
  * @param  Data 写入值
  */

/**
  * 函    数：MPU6050 写寄存器
  */
void MPU6050_WriteReg(uint8_t RegAddress, uint8_t Data)
{
	HAL_I2C_Mem_Write(&hi2c1, mpu_addr, RegAddress,
	                  I2C_MEMADD_SIZE_8BIT, &Data, 1, 20);
}

/**
  * @brief  读 MPU6050 单个寄存器。
  * @param  RegAddress 寄存器地址
  * @retval 读到的字节；通信失败时 HAL 保持 Data=0。
  */

/**
  * 函    数：MPU6050 读寄存器
  */
uint8_t MPU6050_ReadReg(uint8_t RegAddress)
{
	uint8_t Data = 0;
	HAL_I2C_Mem_Read(&hi2c1, mpu_addr, RegAddress,
	                 I2C_MEMADD_SIZE_8BIT, &Data, 1, 20);
	return Data;
}

/**
  * @brief  初始化 I2C1 与 MPU6050：总线恢复、补 I2C 上拉、就绪与 WHO_AM_I 检测、
  *         复位并配置采样率/带宽/量程，最后清空缓存。
  * @note   运行时从机地址记录在 mpu_addr，会根据 WHO_AM_I 在 0xD0/0xD2 间自动选择。
  */

/**
  * 函    数：MPU6050 初始化
  */
void MPU6050_Init(void)
{
	uint8_t id;
	uint8_t ready_ok = 0;

	/* 先复位 I2C 外设，防止上次断电/总线抖动留下的错误状态 */
	HAL_I2C_DeInit(&hi2c1);
	HAL_Delay(10);
	MX_I2C1_Init();

	/* CubeMX 每次生成都会把 PB6/PB7 的上拉改回 NOPULL，这里强制补回上拉 */
	{
		GPIO_InitTypeDef gpio = {0};
		gpio.Pin       = GPIO_PIN_6 | GPIO_PIN_7;
		gpio.Mode      = GPIO_MODE_AF_OD;
		gpio.Pull      = GPIO_PULLUP;
		gpio.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
		gpio.Alternate = GPIO_AF4_I2C1;
		HAL_GPIO_Init(GPIOB, &gpio);
	}
	HAL_Delay(200);

	/* 等待 MPU6050 上电稳定 */
	HAL_Delay(200);

	/* 设备检测：轮询等待 MPU6050 就绪，最多约 500ms */
	for (int retry = 0; retry < 5; retry++)
	{
		if (HAL_I2C_IsDeviceReady(&hi2c1, MPU6050_ADDR_DEFAULT, 5, 100) == HAL_OK) { ready_ok = 1; break; }
		HAL_Delay(100);
	}

	/* WHO_AM_I 验证 */
	id = 0;
	HAL_I2C_Mem_Read(&hi2c1, MPU6050_ADDR_DEFAULT, MPU6050_WHO_AM_I,
	                 I2C_MEMADD_SIZE_8BIT, &id, 1, 100);
	if (id == 0x68)
	{
		mpu_addr = MPU6050_ADDR_DEFAULT;
	}
	else
	{
		/* 尝试备用地址 0xD2（0x69<<1） */
		HAL_I2C_Mem_Read(&hi2c1, MPU6050_ADDR_ALT, MPU6050_WHO_AM_I,
		                 I2C_MEMADD_SIZE_8BIT, &id, 1, 100);
		if (id == 0x68)
			mpu_addr = MPU6050_ADDR_ALT;
	}

	DBG_LOG("MPU6050 ready=%d WHO_AM_I=0x%02X addr=0x%02X\r\n", ready_ok, id, mpu_addr);
	/* 复位 MPU6050 */
	MPU6050_WriteReg(MPU6050_PWR_MGMT_1, 0x80);
	HAL_Delay(200);

	/* 配置寄存器 */
	/* 解除复位（0x80 已先软复位），选 X 轴陀螺 PLL 作为时钟源，比内部 RC 更稳。 */
	MPU6050_WriteReg(MPU6050_PWR_MGMT_1, 0x01);
	HAL_Delay(50);
	MPU6050_WriteReg(MPU6050_PWR_MGMT_2, 0x00);
	/* 采样率分频 SMPLRT_DIV=49：1kHz/(1+49)=20Hz（使能 DLPF 时基准为 1kHz）。 */
	MPU6050_WriteReg(MPU6050_SMPLRT_DIV, 0x31);
	/* CONFIG=0x06，DLPF_CFG=6：陀螺/加速度带宽约 5Hz、延迟约 19ms，适合慢速计步与姿态检测。 */
	MPU6050_WriteReg(MPU6050_CONFIG, 0x06);
	/* GYRO_CONFIG=0x18，FS_SEL=3：陀螺满量程 ±2000°/s，灵敏度 16.4 LSB/(°/s)。 */
	MPU6050_WriteReg(MPU6050_GYRO_CONFIG, 0x18);
	/* ACCEL_CONFIG=0x18，AFS_SEL=3：加速度满量程 ±16g，灵敏度 2048 LSB/g。 */
	MPU6050_WriteReg(MPU6050_ACCEL_CONFIG, 0x18);

	/* 清零缓存 */
	last_acc[0] = last_acc[1] = last_acc[2] = 0;
	last_gyro[0] = last_gyro[1] = last_gyro[2] = 0;
}

/**
  * @brief  读取 WHO_AM_I（0x75）器件 ID，正常返回 0x68，可用于判断接线/地址是否正确。
  */

/**
  * 函    数：MPU6050 读取 ID
  */
uint8_t MPU6050_GetID(void)
{
	return MPU6050_ReadReg(MPU6050_WHO_AM_I);
}

/**
  * @brief  从 ACCEL_XOUT_H(0x3B) 起一次连读 14 字节并拆出六轴原始数据。
  * @param  AccX/AccY/AccZ 加速度原始有符号值（按 2048 LSB/g 换算 g）
  * @param  GyroX/GyroY/GyroZ 陀螺原始有符号值（按 16.4 LSB/(°/s) 换算 °/s）
  * @note   14 字节布局：加速度 0~5、温度 6~7（本函数跳过）、陀螺 8~13；
  *         读取失败时输出上一次缓存值。
  */

/**
  * 函    数：MPU6050 读取数据（一次连读 14 字节）
  */
void MPU6050_GetData(int16_t *AccX, int16_t *AccY, int16_t *AccZ,
                     int16_t *GyroX, int16_t *GyroY, int16_t *GyroZ)
{
	uint8_t buf[14];

	/* 硬件 I2C1 一次读取从 ACCEL_XOUT_H 开始的 14 字节，超时 20ms */
	if (HAL_I2C_Mem_Read(&hi2c1, mpu_addr, MPU6050_ACCEL_XOUT_H,
	                     I2C_MEMADD_SIZE_8BIT, buf, 14, 20) == HAL_OK)
	{
		last_acc[0]  = (int16_t)((buf[0]  << 8) | buf[1]);
		last_acc[1]  = (int16_t)((buf[2]  << 8) | buf[3]);
		last_acc[2]  = (int16_t)((buf[4]  << 8) | buf[5]);
		last_gyro[0] = (int16_t)((buf[8]  << 8) | buf[9]);
		last_gyro[1] = (int16_t)((buf[10] << 8) | buf[11]);
		last_gyro[2] = (int16_t)((buf[12] << 8) | buf[13]);
	}

	*AccX  = last_acc[0];
	*AccY  = last_acc[1];
	*AccZ  = last_acc[2];
	*GyroX = last_gyro[0];
	*GyroY = last_gyro[1];
	*GyroZ = last_gyro[2];
}
