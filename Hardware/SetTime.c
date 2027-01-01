/**
  ******************************************************************************
  * @file    SetTime.c
  * @brief   RTC 日期时间调整界面：年/月/日/时/分/秒共 6 项，K1 加、K2 减、
  *          K3 确认；每次增减立即经 Change_RTC_Time() 写入 RTC。
  * @note    现有越界处理为简单回绕：月在 >13 时回 1、日固定按 31 回绕、
  *          时在 >24 时回 0（严格日历应为 12、按大小月/闰年、23 时）。
  *          按“只加注释、不改代码”要求保留原逻辑，仅在此说明。
  ******************************************************************************
  */
#include "stm32l4xx.h"                  // Device header
#include "menu.h"
#include "MyRTC.h"
#include "Key.h"
#include "OLED.h"
#include "OLED_Data.h"

/* 日期页：显示年、月、日三行；选中项的反白区域由调用处指定。 */
void Show_SetTime_FirstUI(void)
{
	OLED_ShowImage (0,0,16,16,Return);
	OLED_Printf(0,16,OLED_8X16,"年:%4d",MyRTC_Time[0]);
	OLED_Printf(0,32,OLED_8X16,"月:%2d",MyRTC_Time[1]);
	OLED_Printf(0,48,OLED_8X16,"日:%2d",MyRTC_Time[2]);
}

/* 时间页：显示时、分、秒三行；反白区域由调用处指定。 */
void Show_SetTime_SecondUI(void)
{
	OLED_Printf(0,0,OLED_8X16,"时:%2d",MyRTC_Time[3]);
	OLED_Printf(0,16,OLED_8X16,"分:%2d",MyRTC_Time[4]);
	OLED_Printf(0,32,OLED_8X16,"秒:%2d",MyRTC_Time[5]);
}

/**
  * @brief  修改 MyRTC_Time[i] 并立即写入 RTC。
  * @param  i 数组下标：0年 1月 2日 3时 4分 5秒
  * @param  flag 1=加 1，其它=减 1
  */
void Change_RTC_Time(uint8_t i,uint8_t flag) 
{
    if(flag == 1)  { MyRTC_Time[i]++; }
    else           { MyRTC_Time[i]--; }	
    MyRTC_SetTime();
}

extern uint8_t  KeyNum;

/* 年份调整循环：K1/K2 加减，K3 确认返回。 */
int SetYear(void)
{
	while(1)
	{
		KeyNum=Key_GetNum();
		if(KeyNum==1)		//数值加1
		{
			Change_RTC_Time(0,1);
		}
		
		else if(KeyNum==2)	//数值减1
		{
			Change_RTC_Time(0,0);
		}
		
		else if(KeyNum==3)  //确认保存并退出
		{
			return 0;
		}
		Show_SetTime_FirstUI();
		OLED_ReverseArea (24,16,32,16);
		OLED_Update();
	}
}

/* 月份调整：在 1~12 附近回绕（原代码上限写作 13，详见文件头说明）。 */
int SetMonth(void)//月设置
{
	while(1)
	{
		KeyNum=Key_GetNum();
		if(KeyNum==1)		//数值加1
		{
			Change_RTC_Time(1,1);
			if(MyRTC_Time[1]>13)		{MyRTC_Time[1]=1;MyRTC_SetTime(); }//越界判断
		}
		
		else if(KeyNum==2)	//数值减1
		{
			Change_RTC_Time(1,0);
			if(MyRTC_Time[1]<1)		{MyRTC_Time[1]=12;MyRTC_SetTime(); }
		}
		
		else if(KeyNum==3)  //确认保存并退出
		{
			return 0;
		}
		Show_SetTime_FirstUI();
		OLED_ReverseArea (24,32,16,16);
		OLED_Update();
	}
}

/* 日期调整：固定按 1~31 回绕，未区分大小月与闰年。 */
int SetDay(void)//天设置
{
	while(1)
	{
		KeyNum=Key_GetNum();
		if(KeyNum==1)		//数值加1
		{
			Change_RTC_Time(2,1);
			if(MyRTC_Time[2]>31)		{MyRTC_Time[2]=1;MyRTC_SetTime(); }//越界判断
		}
		
		else if(KeyNum==2)	//数值减1
		{
			Change_RTC_Time(2,0);
			if(MyRTC_Time[2]<=0)		{MyRTC_Time[2]=31;MyRTC_SetTime(); }
		}
		
		else if(KeyNum==3)  //确认保存并退出
		{
			return 0;
		}
		Show_SetTime_FirstUI();
		OLED_ReverseArea (24,48,16,16);
		OLED_Update();
	}
}

/* 小时调整：原代码在 >24 时回 0（24 会被短暂写入），严格应为 0~23。 */
int SetHour(void)
{
	while(1)
	{
		KeyNum=Key_GetNum();
		if(KeyNum==1)		//数值加1
		{
			Change_RTC_Time(3,1);
			if(MyRTC_Time[3]>24)		{MyRTC_Time[3]=0;MyRTC_SetTime(); }//越界判断
		}
		
		else if(KeyNum==2)	//数值减1
		{
			Change_RTC_Time(3,0);
			if(MyRTC_Time[3]<0)		    {MyRTC_Time[3]=23;MyRTC_SetTime(); }
		}
		
		else if(KeyNum==3)  //确认保存并退出
		{
			return 0;
		}
		Show_SetTime_SecondUI();
		OLED_ReverseArea (24,0,16,16);
		OLED_Update();
	}
}

/* 分钟调整：0~59 回绕。 */
int SetMin(void)
{
	while(1)
	{
		KeyNum=Key_GetNum();
		if(KeyNum==1)		//数值加1
		{
			Change_RTC_Time(4,1);
			if(MyRTC_Time[4]>59)		{MyRTC_Time[4]=0;MyRTC_SetTime(); }//越界判断
		}
		
		else if(KeyNum==2)	//数值减1
		{
			Change_RTC_Time(4,0);
			if(MyRTC_Time[4]<0)		    {MyRTC_Time[4]=59;MyRTC_SetTime(); }
		}
		
		else if(KeyNum==3)  //确认保存并退出
		{
			return 0;
		}
		Show_SetTime_SecondUI();
		OLED_ReverseArea (24,16,16,16);
		OLED_Update();
	}
}

/* 秒调整：0~59 回绕。 */
int  SetSec(void)
{
	while(1)
	{
		KeyNum=Key_GetNum();
		if(KeyNum==1)		//数值加1
		{
			Change_RTC_Time(5,1);
			if(MyRTC_Time[5]>59)		{MyRTC_Time[5]=0;MyRTC_SetTime(); }//越界判断
		}
		
		else if(KeyNum==2)	//数值减1
		{
			Change_RTC_Time(5,0);
			if(MyRTC_Time[5]<0)		    {MyRTC_Time[5]=59;MyRTC_SetTime(); }
		}
		
		else if(KeyNum==3)  //确认保存并退出
		{
			return 0;
		}
		Show_SetTime_SecondUI();
		OLED_ReverseArea (24,32,16,16);
		OLED_Update();
	}
}

int set_time_flag=1;

/* 优化：只在首次进入和切换页面时清屏，避免每次循环都 OLED_Clear */
/**
  * @brief  时间设置总菜单（菜单设置页进入）。set_time_flag 1=返回，
  *         2~7 依次为年月日时分秒；1~4 属日期页、5~7 属时间页，仅在切页时清屏。
  * @retval 0 返回上一级菜单。
  */
int SetTime(void)
{
	uint8_t last_page = 0;  /* 0=初始，1=第一页，2=第二页 */
	
	while(1)
	{
		KeyNum=Key_GetNum();
		uint8_t set_time_flag_temp=0;
		
		if(KeyNum==1)		//上一项
		{
			set_time_flag--;
			if(set_time_flag<=0)set_time_flag=7;
		}
		else if(KeyNum==2)  //下一项
		{
			set_time_flag++;
			if(set_time_flag>=8)set_time_flag=1;
		}
		else if(KeyNum==3)	//确认件
		{
			set_time_flag_temp=set_time_flag;
		}
		
		if(set_time_flag_temp==1)
		{
			OLED_Clear();
			OLED_Update();
			return 0;//返回上一次的菜单
		}
		
		if(set_time_flag_temp==2)   { SetYear(); }	//年
		if(set_time_flag_temp==3)   { SetMonth();}	//月
		if(set_time_flag_temp==4)   { SetDay();  }	//日
		if(set_time_flag_temp==5)   { SetHour(); }	//时
		if(set_time_flag_temp==6)   { SetMin();  }    //分
		if(set_time_flag_temp==7)   { SetSec();  }	//秒
		
		/* 判断当前属于哪一页 */
		uint8_t cur_page = (set_time_flag <= 4) ? 1 : 2;
		
		/* 只在页面切换时清屏，避免不必要的全屏清除 */
		if(cur_page != last_page)
		{
			OLED_Clear();
			last_page = cur_page;
		}
		
		switch(set_time_flag)
		{
			case 1:
				Show_SetTime_FirstUI();
				OLED_ReverseArea(0,0,16,16);
				OLED_Update();
				break;
			
			case 2:
				Show_SetTime_FirstUI();
				OLED_ReverseArea(0,16,16,16);
				OLED_Update();
				break;
			case 3:
				Show_SetTime_FirstUI();
				OLED_ReverseArea(0,32,16,16);
				OLED_Update();
				break;
			case 4:
				Show_SetTime_FirstUI();
				OLED_ReverseArea(0,48,16,16);
				OLED_Update();
				break;
			case 5:
				Show_SetTime_SecondUI();
				OLED_ReverseArea(0,0,16,16);
				OLED_Update();
				break;
			case 6:
				Show_SetTime_SecondUI();
				OLED_ReverseArea(0,16,16,16);
				OLED_Update();
				break;
			case 7:
				Show_SetTime_SecondUI();
				OLED_ReverseArea(0,32,16,16);
				OLED_Update();
				break;
		}
	}
}
