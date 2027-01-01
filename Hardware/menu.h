/**
  ******************************************************************************
  * @file    menu.h
  * @brief   菜单/页面调度与 TIM2 后台任务接口，以及心率血氧结果全局变量。
  ******************************************************************************
  */
#ifndef __MENU_H__
#define __MENU_H__

#include "main.h"

/* 最近一次血氧(%)、心率(BPM)及有效标志，定义在 menu.c，可供蓝牙上报等模块读取。 */
extern int32_t SpO2;
extern int32_t HeartRate_BPM;
extern volatile uint8_t SpO2_Valid;
extern volatile uint8_t HeartRate_Valid;

/* ---------------- 初始化与主入口 ---------------- */
void Peripherial_Init(void);
void Show_Clock_UI(void);
int First_Page_Clock(void);
int  SettingPage(void);
int Menu(void);
void Menu_Animation(void);
/* ---------------- 各功能页面（返回 0 表示退回主菜单） ---------------- */
int LED(void);
int Game(void);
int Emoji(void);
int MPU6050(void);
int Gradienter(void);
int Pedometer(void);
int HeartRate(void);
int BloodOxygen(void);
/* 久坐设置页（实现在 Sitting.c）；Sedentary 与 Sitting_Poll 分别为页面和后台轮询接口。 */
int Sedentary(void);
void Sitting_Poll(void);
/* ---------------- 中断后台与周期任务 ---------------- */
void TIM2_1ms_Handler(void);
void Pedometer_Background(void);
#endif // __MENU_H__
