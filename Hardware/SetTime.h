/**
  ******************************************************************************
  * @file    SetTime.h
  * @brief   RTC 时间设置界面接口。
  ******************************************************************************
  */
#ifndef SET_TIME_H
#define SET_TIME_H

/* 时间设置总入口（日期/时间两页，六项调整），返回 0 回到菜单。 */
int SetTime(void);
/* 绘制年月日页 */
void Show_SetTime_FirstUI(void);
/* 绘制时分秒页 */
void Show_SetTime_SecondUI(void);
/* 修改第 i 项并写入 RTC（i：0年…5秒，flag=1 加，否则减） */
void Change_RTC_Time(uint8_t i,uint8_t flag);
int SetYear(void);
int StopWatch(void);
#endif // SET_TIME_H    
