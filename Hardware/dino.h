/**
  ******************************************************************************
  * @file    dino.h
  * @brief   小恐龙游戏接口；Dino_Tick 由 1ms 定时中断周期调用。
  ******************************************************************************
  */
#ifndef ___dino_H_
#define ___dino_H_

/* 游戏动画与主循环，碰撞结束后返回 0 */
int DinoGame_Animation(void);
/* 游戏运动节拍（TIM2 1ms 中断调用） */
void Dino_Tick(void);
/* 进入游戏前初始化位置与分数 */
void DinoGame_Pos_Init(void);
#endif
