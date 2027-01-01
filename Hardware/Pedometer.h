/**
  ******************************************************************************
  * @file    Pedometer.h
  * @brief   计步器接口：周期采样更新、步数读取/清零/修正、新步伐标志查询。
  ******************************************************************************
  */
#ifndef __PEDOMETER_H
#define __PEDOMETER_H

#include <stdint.h>
#include <stdbool.h>

// 初始化计步器（采样周期和阈值可调）
void Pedometer_Init(void);

// 每采样一次调用一次（建议 50~100Hz）
void Pedometer_Update(void);

// 获取当前步数
uint32_t Pedometer_GetStepCount(void);

// 重置步数为零
void Pedometer_Reset(void);

// 步数减1
void Pedometer_Decrease(void);

// 是否检测到新的一步（可选，用于实时更新显示）
bool Pedometer_HasNewStep(void);

#endif
