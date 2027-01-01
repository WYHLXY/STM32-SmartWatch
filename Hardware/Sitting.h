#ifndef __SITTING_H
#define __SITTING_H

#include "main.h"

/* ============================================================
 * 久坐提醒模块 —— 基于MPU6050软件轮询运动检测
 *
 * 工作原理(无需MPU6050 INT引脚)：
 *   1. Sitting_Init() 上电自动初始化状态
 *   2. Sitting_Tick() 在TIM2 1ms中断内累加久坐计时器
 *   3. Sitting_Poll() 在主循环空闲时采样MPU6050，通过
 *      加速度方差 + 连续稳定判定区分大幅度运动
 *      - 打字、轻微抬手等小幅晃动不会重置计时
 *      - 走路、甩手等大幅度运动清零久坐计时器
 *   4. 达到设定时长(30/40分钟)后置alert_flag标志
 *   5. 主循环检测到alert后弹出OLED提醒弹窗
 *   6. MCU空闲进入STOP1低功耗(复用现有休眠机制)
 * ============================================================ */

/* 久坐时长选项(单位：分钟) */
#define SITTING_DURATION_30_MIN   30
#define SITTING_DURATION_40_MIN   40

/* 久坐提醒状态枚举 */
typedef enum {
    SITTING_STATE_TIMING = 0,    /* 计时中，未到久坐阈值 */
    SITTING_STATE_ALERT  = 1,    /* 达到久坐时长，需要弹窗提醒 */
} SittingState_t;

/**
 * @brief  初始化久坐模块，上电自动启动后台计时，无需外部中断配置
 */
void Sitting_Init(void);

/**
 * @brief  后台计时函数，必须放在TIM2 1ms中断中调用
 */
void Sitting_Tick(void);

/**
 * @brief  软件轮询运动检测，主循环空闲时调用
 *         读取MPU6050数据，判断是否存在大幅度活动并重置计时
 */
void Sitting_Poll(void);

/**
 * @brief  进入STOP1前调用，记录RTC时间戳用于唤醒后补偿计时
 */
void Sitting_OnEnterStop(void);

/**
 * @brief  STOP1唤醒后调用，用RTC补偿休眠期间的计时
 */
void Sitting_OnExitStop(void);

/**
 * @brief  获取当前久坐状态
 * @retval SittingState_t 计时中 / 提醒触发
 */
SittingState_t Sitting_GetState(void);

/**
 * @brief  获取已经持续久坐的总秒数
 * @retval uint32_t 累计静止时长(秒)
 */
uint32_t Sitting_GetElapsedSeconds(void);

/**
 * @brief  设置久坐触发阈值时长
 * @param  minutes 仅支持30 / 40
 */
void Sitting_SetDuration(uint8_t minutes);

/**
 * @brief  获取当前配置的久坐提醒时长
 * @retval uint8_t 分钟数
 */
uint8_t Sitting_GetDuration(void);

/**
 * @brief  清除提醒标志位，弹窗消失后调用
 */
void Sitting_ClearAlert(void);

/**
 * @brief  OLED绘制久坐提醒弹窗（图标+文字）
 * @retval int 0=弹窗绘制完成
 */
int Sitting_ShowAlertPopup(void);

/**
 * @brief  久坐设置查看页面入口（菜单UI界面）
 * @retval int 页面退出标志
 */
int Sedentary(void);

#endif /* __SITTING_H */
