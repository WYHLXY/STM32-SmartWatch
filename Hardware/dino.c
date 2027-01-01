/**
  ******************************************************************************
  * @file    dino.c
  * @brief   谷歌小恐龙跑酷小游戏：滚动地面、随机障碍、云朵、跳跃抛物线与
  *          AABB 碰撞判定。位置推进由 Dino_Tick() 在 TIM2 的 1ms 中断中完成，
  *          DinoGame_Animation() 负责绘制、取键和碰撞结束判定。
  ******************************************************************************
  */
#include "stm32l4xx.h"                  // Device header
#include "OLED.h"
#include "OLED_Data.h"
#include "stdio.h"
#include <stdlib.h>
#include "Key.h"
#include <math.h>


/* 轴对齐包围盒（AABB）：minX/minY 为左上角，maxX/maxY 为右下角，用于碰撞检测。 */
struct Object_Position{
    uint8_t minX, minY, maxX, maxY;
};
int Score;

/* 在右上角显示当前分数（5 位数字）。 */
void Show_Score(void)//显示分数
{
    OLED_ShowNum(98, 0, Score, 5, OLED_6X8);
}

uint8_t Ground_Pos;
/* 按 Ground_Pos 从 256 字节地面图样中取 128 点显示，形成向左滚动；绕回处修正了源数组索引。 */
void Show_Ground(void)//显示地面的函数
{
    if(Ground_Pos < 128)
    {
        for(uint8_t i=0;i<128;i++)
        {
            OLED_DisplayBuf[7][i]=Ground[i+Ground_Pos];
        }
    }
    else
    {
        for(uint8_t i=0;i<255-Ground_Pos;i++)
        {
            OLED_DisplayBuf[7][i]=Ground[i+Ground_Pos];
        }
        for(uint8_t i=255-Ground_Pos;i<128;i++)
        {
            // 原代码错误：索引越界，应使用i-(255-Ground_Pos)访问Ground数组的起始部分
            OLED_DisplayBuf[7][i]=Ground[i-(255-Ground_Pos)];
        }
    }
}

uint8_t barrier_flag;
uint8_t Barrier_Pos;

struct Object_Position barrier;

/* 显示障碍并更新其碰撞盒；障碍移出屏幕后用 rand()%3 随机选下一种造型（0/1/2）。 */
void Show_Barrier(void)
{
    if(Barrier_Pos>=143)
    {
        barrier_flag=rand()%3;      //生成0到2的随机数（原代码注释写1-3，逻辑有误，%3得到的是0/1/2）
    }
    OLED_ShowImage(127-Barrier_Pos, 44, 16, 18, Barrier[barrier_flag]);//显示障碍物函数

    barrier.minX=127-Barrier_Pos ;
    barrier.maxX=143-Barrier_Pos;
    barrier.minY=44;
    barrier.maxY=62;
}

uint8_t Cloud_Pos;
/* 按 Cloud_Pos 显示一朵滚动的云。 */
void Show_Cloud(void)
{
    OLED_ShowImage(127-Cloud_Pos, 9, 16, 8, Cloud);
}

uint8_t dino_jump_flag=0;           //0表示奔跑，1表示跳跃
extern uint8_t KeyNum;
uint16_t jump_t;
uint8_t Jump_Pos;
#define pi 3.14159265358979323846

struct Object_Position dino;

/* 显示恐龙：地面时两帧奔跑动画切换，跳跃时按 sin 曲线计算高度；K1 触发起跳，并更新碰撞盒。 */
void Show_Dino(void)
{
    KeyNum=Key_GetNum();
    if(KeyNum==1) dino_jump_flag=1;
    Jump_Pos=28*sin((float)(pi*jump_t/1000));

    if(dino_jump_flag==0)
    {
        if(Cloud_Pos%2==0)OLED_ShowImage(0, 44, 16, 18, Dino[0]);
        else OLED_ShowImage(0, 44, 16, 18, Dino[1]);
    }
    else
    {
        OLED_ShowImage(0, 44-Jump_Pos, 16, 18, Dino[2]);
    }

    dino.minX=0;
    dino.maxX=16;
    dino.minY=44-Jump_Pos;
    dino.maxY=62-Jump_Pos;
}

/**
  * @brief  两个矩形包围盒的 AABB 相交检测。
  * @retval 1=发生碰撞（显示 Game Over 并延时），0=未碰撞。
  */
int isColliding(struct Object_Position *a, struct Object_Position *b)
{
    if((a->maxX>b->minX) && (a->minX<b->maxX) && (a->maxY>b->minY) && (a->minY<b->maxY))
    {
        OLED_Clear();
        OLED_ShowString(28, 24, "Game Over", OLED_8X16);
        OLED_Update();
        HAL_Delay(1000);
        OLED_Clear();
        OLED_Update();
        return 1;
    }
    return 0;
}

/* 游戏主循环：逐帧绘制分数/障碍/地面/云/恐龙并检测碰撞，碰撞后返回菜单。 */
int DinoGame_Animation(void)
{
    while(1)
    {
        int return_flag;
        OLED_Clear();
        Show_Score();
        Show_Barrier();
        Show_Ground();
        Show_Cloud();
        Show_Dino();
        OLED_Update();
        return_flag=isColliding(&dino, &barrier);
        if(return_flag==1)
        {
            return 0;//返回上一个菜单
        }
    }
}

/* 1ms 节拍推进：约 100ms 加分、20ms 移动地面与障碍、50ms 移动云，跳跃过程约 1s。由 TIM2 中断调用。 */
void Dino_Tick(void)
{
    static uint8_t Score_Count, Ground_Count, Cloud_Count;
    Score_Count++;
    Ground_Count++;
    Cloud_Count++;

    if(Score_Count>=100)
    {
        Score_Count=0;
        Score++;
    }

    if(Ground_Count>=20)
    {
        Ground_Count=0;//清零
        Ground_Pos++;
        Barrier_Pos++;
        if(Ground_Pos>=256) Ground_Pos=0;
        if(Barrier_Pos>=144) Barrier_Pos=0;
    }

    if(Cloud_Count>=50)
    {
        Cloud_Count=0;
        Cloud_Pos++;
        if(Cloud_Pos >=200) Cloud_Pos=0;
    }

    if(dino_jump_flag==1)
    {
        jump_t++;
        if(jump_t >1000)
        {
            jump_t=0;
            dino_jump_flag=0;
        }
    }
}

/* 每次进入游戏前把分数、各滚动位置与跳跃计数清零。 */
void DinoGame_Pos_Init(void)//每次进入之前清零
{
    Score=Ground_Pos=Barrier_Pos=Cloud_Pos=    Jump_Pos=0;
    jump_t=0;       
}
