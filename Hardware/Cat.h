#ifndef __CAT_H
#define __CAT_H

#include "stm32l4xx_hal.h"

/* 依赖你工程现有头文件，不要改动原有驱动 */
#include "OLED.h"
#include "Key.h"



/*==============================================================================
 * 月薪喵「捂鼻子扇风跳舞」界面
 *   多帧点阵动画，光标固定在左上角返回箭头，按 Key3 进出
 *============================================================================*/

/* 光标锁定位置（左上角返回箭头） */
#define CATDANCE_CURSOR_X   0
#define CATDANCE_CURSOR_Y   0

/* 月薪喵表情包总帧数 */
#define CATDANCE_FRAME_COUNT   164

/**
 * @brief  进入月薪喵「捂鼻子扇风跳舞」界面，阻塞调用，按 Key3 退出
 * @retval none
 */
void CatDance_Enter(void);
#endif
