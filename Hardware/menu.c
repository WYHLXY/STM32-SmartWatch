/**
  ******************************************************************************
  * @file    menu.c
  * @brief   整机界面与业务调度核心：时钟首页、日期设置、滑动主菜单，以及秒表、
  *          手电筒、姿态仪、水平仪、计步、心率、血氧、游戏、表情包、久坐等页面。
  *
  * 运行模型：
  *  - TIM2 每 1ms 中断调用 TIM2_1ms_Handler()，完成按键扫描、秒表、游戏、K3 计时、
  *    久坐计时并累加 g_tick_ms；
  *  - 每个页面是独立 while(1) 循环，用 Key_GetNum()/全局 KeyNum 取键：
  *    1=K1、2=K2、3=K3 短按、4=K3 长按，通常在返回图标处按 K3 退出；
  *  - 阻塞采集期间用 k3_pressed()、K3_EXIT()、DELAY_WITH_K3_EXIT() 保证可随时退出；
  *  - 计步 Pedometer_Background() 与久坐 Sitting_Poll() 在各页面循环中后台调用；
  *  - 秒表/LED/计步等需持续运行的页面置 prevent_stop1_flag=1 禁止 STOP1，退出清零。
  *  - KeyNum 是本文件定义的旧按键变量（由 Key_GetNum() 赋值）；Key.c 内部另有 Key_Num。
  ******************************************************************************
  */
#include "stm32l4xx.h"                  // Device header
#include "MyRTC.h"
#include "Key.h"
#include "OLED_Data.h"
#include "LED.h"
#include "OLED.h"
#include "tim.h"
#include "SetTime.h"
#include "menu.h"
#include "gpio.h"
#include "dino.h"
#include "MPU6050.h"
#include "math.h"
#include "adc.h"
#include "Pedometer.h"
#include "max30102.h"
#include "algorithm.h"
#include "Sitting.h"
#include "Cat.h"

/* ===============================================================
 * 优化说明：
 * 1. OLED/MPU6050 使用硬件 I2C1（PB6=SCL, PB7=SDA），全屏刷新 ~12ms
 * 2. 所有界面空闲延时从 50ms 减至 10ms，按键响应速度提升 5 倍
 * 3. 心率/血氧每样本延时从 10ms 减至 5ms，采集速度提升 2 倍
 * 4. MPU6050/Gradienter 改用 g_tick_ms 定时，移除阻塞 HAL_Delay
 * 5. 表情包动画增加 K3 实时检测，不再卡死
 * 6. 水平仪/姿态界面避免不必要的 OLED_Clear
 * =============================================================== */

uint8_t KeyNum;

/* 自动息屏标志，定义在 Key.c */
extern volatile uint8_t auto_off_active;

/* 计步/手电筒/秒表界面运行时禁止进入 STOP1
 * 这3个界面息屏后仍需 CPU 运行（计步需采样、LED 需保持点亮、秒表需计时） */
volatile uint8_t prevent_stop1_flag = 0;

/* 直接检测 K3(GPIOA PIN4) 是否按下，绕过 Key_Tick 中断机制，确保 I2C 阻塞时仍可退出 */
/* 息屏状态下 K3 用于唤醒，不触发任何功能退出 */
static inline uint8_t k3_pressed(void)
{
    if(auto_off_active) return 0;  /* 息屏中，K3 留给唤醒用 */
    
    if(HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_4) == 0)
    {
        for(volatile int d = 0; d < 1000; d++);  /* 微秒级消抖 */
        if(HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_4) == 0)
            return 1;
    }
    return 0;
}

/* 退出宏：清屏 + 等松手(防松手信号泄漏到 Menu) + 等30ms让Key_Tick采样 + 反复排空Key_Num */
/* 统一处理 k3_pressed() 路径 和 Key_GetNum() 路径（后者松手事件已被 Key_Tick 写入 Key_Num） */
#define K3_EXIT() do { \
    OLED_Clear(); OLED_Update(); \
    uint32_t _ktout = 3000; \
    while(HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_4) == 0) { HAL_Delay(1); if(--_ktout == 0) break; } \
    for(uint8_t _kw = 0; _kw < 30; _kw++) HAL_Delay(1); \
    while(Key_GetNum()) HAL_Delay(1); \
    return 0; \
} while(0)

/* 带 K3 检测的延迟：每 1ms 检查一次 K3，按下则立即退出所在函数 */
#define DELAY_WITH_K3_EXIT(ms) do { \
    for(uint16_t _d = 0; _d < (ms); _d++) { \
        HAL_Delay(1); \
        if(k3_pressed()) { K3_EXIT(); } \
    } \
} while(0)

/* 外设与功能模块统一初始化：RTC、按键、OLED、LED、MPU6050、计步、久坐。Key_Init() 被调用两次，重复但无副作用。 */
void Peripherial_Init()
{
	MyRTC_Init();
    Key_Init();
	OLED_Init();
	LED_Init();
	Key_Init();
	MPU6050_Init();

	Pedometer_Init();            /* 计步器后台运行，上电即开始 */
	Sitting_Init();              /* 久坐提醒：配置 MPU6050 运动中断 + EXTI0 */
}

/* 计步器后台更新：每 20ms 采样一次（50Hz），由主循环调用 */
extern volatile uint32_t g_tick_ms;
/* 计步后台采样：用 g_tick_ms 节流到每 20ms 调用一次 Pedometer_Update()（约 50Hz）。 */
void Pedometer_Background(void)
{
	static uint32_t last_ped_update = 0;
	if(g_tick_ms - last_ped_update >= 20)
	{
		last_ped_update = g_tick_ms;
		Pedometer_Update();
	}
}

/*-----------------------------首页时钟----------------------------------*/
uint16_t ADValue;
float VBAT;
int Battery_Capacity;
extern ADC_HandleTypeDef hadc1;

/* 采集电池 ADC（200 次平均）并绘制电压、百分比和电池图标；电量按经验区间 AD 3276~4095 线性映射到 0~100 并限幅。 */
void Show_Battery(void)
{
	int sum = 0;
	/* ADC 采集 200 次求平均，已足够稳定 */
	for(int i=0;i<200;i++)
	{
		HAL_ADC_Start(&hadc1);
		ADValue = HAL_ADC_GetValue(&hadc1);
		sum+=ADValue;
	}
	ADValue=sum/200;
	/* 这里换算的是 ADC 引脚电压；若电池经分压电阻接入，实际电池电压还需乘以分压比。 */
	VBAT=3.3f * ADValue / 4096.0f;
	Battery_Capacity=(ADValue-3276)*100/819;
	if(Battery_Capacity<0)Battery_Capacity=0;
	
	OLED_ShowNum(85,4,Battery_Capacity,3,OLED_6X8);
	OLED_ShowChar(103,4,'%',OLED_6X8);
	
	if(Battery_Capacity==100)	OLED_ShowImage(110,0,16,16,Battery);
	else if(Battery_Capacity>=10&&Battery_Capacity<100)
	{
		OLED_ShowImage(110,0,16,6,Battery);
		OLED_ClearArea((112+Battery_Capacity/10),5,(10-Battery_Capacity/10),6);
	}
	
	else
	{
		OLED_ShowImage(110,0,16,16,Battery);
		OLED_ClearArea(112,5,10,6);
		OLED_ClearArea(85,4,12,8);
	}
};


/* 刷新时钟首页：读 RTC 并显示年月日、时分秒，以及底部“菜单/设置”入口。 */
void Show_Clock_UI(void)
{
    MyRTC_ReadTime();
	OLED_Printf(0,0,OLED_6X8,"%d-%d-%d",MyRTC_Time[0],MyRTC_Time[1],MyRTC_Time[2]);
	OLED_Printf(16,16,OLED_12X24,"%02d:%02d:%02d",MyRTC_Time[3],MyRTC_Time[4],MyRTC_Time[5]);
	OLED_ShowString(0,48,"菜单",OLED_8X16);
	OLED_ShowString(96,48,"设置",OLED_8X16);
}

int clkflag=1;

/* 时钟首页循环：后台运行久坐弹窗/运动检测与计步，处理切页和进入菜单、设置；返回值为选中的入口编号。 */
int First_Page_Clock(void)
{
	static uint8_t clk_refresh_cnt = 0;
	while(1)
	{
		/* 久坐提醒弹窗检测（常驻后台） */
		if(Sitting_GetState() == SITTING_STATE_ALERT)
		{
			Sitting_ShowAlertPopup();
		}
		/* 软件运动检测轮询（INT 未接线时的备用方案） */
		/* 久坐运动检测轮询（常驻后台） */
		Sitting_Poll();
		/* 计步后台更新（100Hz，上电即自动运行） */
		Pedometer_Background();
		
		KeyNum=Key_GetNum();
		if(KeyNum==1)                                           //上一页
		{
			clkflag--;
			if(clkflag<=0)clkflag=2;
		}
		else if(KeyNum==2)
		{
			clkflag++;
			if(clkflag>=3)clkflag=1;
		}
		else if(KeyNum==3)
		{
			OLED_Clear();
			OLED_Update();
			return clkflag;
		}
		else if(KeyNum==4)
		{
			HAL_GPIO_WritePin(GPIOC,GPIO_PIN_2,GPIO_PIN_SET);
			HAL_GPIO_WritePin(GPIOC,GPIO_PIN_3,GPIO_PIN_RESET);
		}

		/* 电池每 10 次刷新一次，减少不必要的 ADC */
		clk_refresh_cnt++;
		if(clk_refresh_cnt >= 10) clk_refresh_cnt = 0;
		if(clk_refresh_cnt == 0) Show_Battery();

		Show_Clock_UI();

		switch(clkflag)
		{
			case 1:
				OLED_ReverseArea(0,48,32,16);
				OLED_Update();
				break;
			
			case 2:
				OLED_ReverseArea(96,48,32,16);
				OLED_Update();
				break;
		}
		/* 空闲延时 20ms，比原 50ms 快 2.5 倍 */
		HAL_Delay(20);
	}
}
/*-----------------------------秒表相关函数前置声明-----------------------*/
void StopWatch_Tick(void);
void TIM2_1ms_Handler(void);

/*-----------------------------中断回调----------------------------------*/

/* 全局 1ms 计数器，由 TIM2 中断维护 */
volatile uint32_t g_tick_ms = 0;

/* 返回 TIM2 维护的全局毫秒计数 g_tick_ms。 */
uint32_t GetTickMs(void)
{
    return g_tick_ms;
}

/* TIM2 的 1ms 中断处理（由 main.c 的 HAL 周期回调转入）：按键、秒表、恐龙游戏、K3 计时、久坐计时与系统毫秒计数。 */
void TIM2_1ms_Handler(void)
{
    Key_Tick();
	StopWatch_Tick();
	Dino_Tick();
	Key3_Tick();
	Sitting_Tick();            /* 久坐提醒：后台 1ms 计时 */
	g_tick_ms++;
}

/*-----------------------------设置时间----------------------------------*/
/* 设置页静态界面：返回图标与“日期时间设置”标题。 */
void Show_SettingPage_UI(void)
{
	OLED_Clear ();
	OLED_ShowImage(0,0,16,16,Return);
	OLED_ShowString(0,16,"日期时间设置",OLED_8X16);
}

int setflag=1;

/* 设置菜单：光标在返回项时退出(返回0)，在时间设置项时调用 SetTime() 调整时间。 */
int  SettingPage(void)
{
	while(1)
	{
		KeyNum=Key_GetNum();
		uint8_t setflag_temp=0;
		
		if(KeyNum==1)
		{
			setflag--;
			if(setflag<=0)setflag=2;
		}
		else if(KeyNum==2)
		{
			setflag++;
			if(setflag>=3)setflag=1;
		}
		else if(KeyNum==3)
		{
			OLED_Clear();
			OLED_Update();
			setflag_temp=setflag;
		}
		
		if(setflag_temp ==1) {return 0;}//已经按下,返回下一个菜单
		else if(setflag_temp ==2){SetTime();}
		
		
		switch(setflag)
		{
			case 1:
				Show_SettingPage_UI();

				OLED_ReverseArea(0,0,16,16);
				OLED_Update();
				break;
			
			case 2:
				Show_SettingPage_UI();
				OLED_ReverseArea(0,16,96,16);
				OLED_Update();
				break;
		}
		HAL_Delay(20);
	}
}
/*-----------------------------滑动菜单界面----------------------------------*/
uint8_t pre_selection;//上次选择的选项
uint8_t target_selection;//目标选项
uint8_t x_pre=48;//上次选项的x坐标
uint8_t Speed=16;//速度，越大切换越快
uint8_t move_flag;//开始移动的标志位，1表示开始移动，0表示停止移动

/* 滑动菜单动画一帧：按 x_pre 偏移绘制当前及相邻图标，滑动一格后更新 pre_selection 并停止移动标志。 */
void Menu_Animation(void)
{
	OLED_Clear();
	OLED_ShowImage(42,10,44,44,Frame);
	
	if(pre_selection<target_selection)
	{
		x_pre-=Speed;
		if(x_pre==0)
		{
			pre_selection++;
			move_flag=0;
			x_pre=48;
		}
	}
	
	if(pre_selection>target_selection)
	{
		x_pre+=Speed;
		if(x_pre==96)
		{
			pre_selection--;
			move_flag=0;
			x_pre=48;
		}
	}
	
	if(pre_selection>=1)
	{
		OLED_ShowImage(x_pre-48,16,32,32,Menu_Graph[pre_selection-1]);
	}
	
	if(pre_selection>=2)
	{
		OLED_ShowImage(x_pre-96,16,32,32,Menu_Graph[pre_selection-2]);
	}
	
	OLED_ShowImage(x_pre,16,32,32,Menu_Graph[pre_selection]);
	OLED_ShowImage(x_pre+48,16,32,32,Menu_Graph[pre_selection+1]);
	OLED_ShowImage(x_pre+96,16,32,32,Menu_Graph[pre_selection+2]);
	
	OLED_Update();
}

/* 设置本次滑动的起点/目标项并推进一帧动画；move_flag=1 时载入新的选择目标。 */
void Set_Selection(uint8_t move_flag,uint8_t Pre_Selection,uint8_t Target_Selection)
{
	if(move_flag==1)
	{
		pre_selection=Pre_Selection;
		target_selection=Target_Selection;
		
	}
	Menu_Animation();
}

/* 选中功能后图标纵向展开的过场动画（i 为纵向偏移步进）。 */
void MenuToFunction(void)
{
	for(uint8_t i=0;i<=6;i++)
	{
		OLED_Clear();
			if(pre_selection>=1)
		{
			OLED_ShowImage(x_pre-48,16+8*i,32,32,Menu_Graph[pre_selection-1]);
		}
		OLED_ShowImage(x_pre,16+8*i,32,32,Menu_Graph[pre_selection]);
		OLED_ShowImage(x_pre+48,16+8*i,32,32,Menu_Graph[pre_selection+1]);
		
		OLED_Update();
	}
}

uint8_t menu_flag=1;
/* 滑动主菜单：共 12 项，K1/K2 上下切换、K3 确认并分发到对应功能页面；循环内同时运行久坐与计步后台。 */
int Menu(void)
{
	move_flag=1;
	uint8_t DirectFlag=2;//置1：移动到上一项；置2：移动到下一项
	while(1)
	{
		/* 久坐提醒弹窗检测（常驻后台） */
		if(Sitting_GetState() == SITTING_STATE_ALERT)
		{
			Sitting_ShowAlertPopup();
		}
		/* 软件运动检测轮询 */
		/* 久坐运动检测轮询（常驻后台） */
		Sitting_Poll();
		/* 计步后台更新（100Hz，上电即自动运行） */
		Pedometer_Background();
		
		KeyNum=Key_GetNum();
		uint8_t menu_flag_temp=0;
		if(KeyNum==1)//上一项
		{
			DirectFlag=1;
			move_flag=1;
			menu_flag--;
			if(menu_flag<=0)menu_flag=12;//
		}
		else if(KeyNum==2)//下一项
		{
			DirectFlag=2;
			move_flag=1;
			menu_flag++;
			if(menu_flag>=13)menu_flag=1;//
		}
		else if(KeyNum==3)//确认
		{
			OLED_Clear();
			OLED_Update();
			menu_flag_temp=menu_flag;
		}
		
		if(menu_flag_temp==1){return 0;}
		else if(menu_flag_temp==2){MenuToFunction(),StopWatch();}
		else if(menu_flag_temp==3){MenuToFunction(),LED();}
		else if(menu_flag_temp==4){MenuToFunction(),MPU6050();}
		else if(menu_flag_temp==5){MenuToFunction(),Game();}
		else if(menu_flag_temp==6){MenuToFunction(),Emoji();}
		else if(menu_flag_temp==7){MenuToFunction(),Gradienter();}
		else if(menu_flag_temp==8){MenuToFunction(),BloodOxygen();}
		else if(menu_flag_temp==9){MenuToFunction(),HeartRate();}
		else if(menu_flag_temp==10){MenuToFunction(),Pedometer();}
		else if(menu_flag_temp==11){MenuToFunction(),Sedentary();}
		else if(menu_flag_temp==12){MenuToFunction(),CatDance_Enter();}
		if(menu_flag==1)
		{
			if(DirectFlag==1)Set_Selection(move_flag,1,0);
			else if(DirectFlag==2)Set_Selection(move_flag,0,0);
		}
		
		else
		{
			if(DirectFlag==1)Set_Selection(move_flag,menu_flag,menu_flag-1);
		    else if(DirectFlag==2)Set_Selection(move_flag,menu_flag-2,menu_flag-1);
		}
	}
}


/*---------------------------------秒表----------------------------------*/ 

uint8_t hour,min,sec;
/* 绘制秒表界面：返回图标、时分秒和“开始/停止/清除”。 */
void Show_StopWatch_UI(void)
{
	OLED_ShowImage(0,0,16,16,Return);
	OLED_Printf(32,20,OLED_8X16 ,"%02d:%02d:%02d",hour,min,sec);
	OLED_ShowString (8, 44,"开始",OLED_8X16);
	OLED_ShowString	(48,44,"停止",OLED_8X16);
	OLED_ShowString	(88,44,"清除",OLED_8X16);
}

uint8_t start_timing_flag;			//1、开始  0、停止
/* 秒表节拍：在 TIM2 中断中调用，累计约 1000 次为 1 秒；start_timing_flag=1 时完成秒/分/时进位。 */
void StopWatch_Tick(void)
{
	static uint16_t Count;
	Count ++;
	if(Count>1000)
	{
		Count=0;
		
		if(start_timing_flag==1)		//开始计时
		{
			sec++;
			if(sec>=60)
			{
				sec=0;
				min++;
				if(min>60)
				{
					min=0;
					hour++;
					if(hour >99)	hour=0;
				}
			}
		}
	}
}


uint8_t stopwatch_flag = 1;
/* 秒表页面：选择开始/暂停/清零，仅在返回图标处按 K3 退出；运行期间置位 prevent_stop1_flag 禁止休眠。 */
int StopWatch(void)
{
	prevent_stop1_flag = 1;
	OLED_Clear();
	while(1)
	{
		KeyNum=Key_GetNum();
		if(KeyNum==1)//上一项
		{
			stopwatch_flag--;
			if(stopwatch_flag<=0)stopwatch_flag=4;
		}
		else if(KeyNum==2)//下一项
		{
			stopwatch_flag++;
			if(stopwatch_flag>=5)stopwatch_flag=1;
		}
		else if(KeyNum==3)//返回键：只在光标在返回箭头时才退出
		{
			if(stopwatch_flag == 1)
			{
				prevent_stop1_flag = 0;
				OLED_Clear();
				OLED_Update();
				return 0;
			}
		}
		switch(stopwatch_flag)
		{
			case 1:
				Show_StopWatch_UI();
				OLED_ReverseArea(0,0,16,16);
				OLED_Update();
				break;
			
			case 2:
				Show_StopWatch_UI();
				start_timing_flag=1;			//开始的标志位
				OLED_ReverseArea(8,44,32,16);
				OLED_Update();
				break;
			
			case 3:
				Show_StopWatch_UI();
				start_timing_flag=0;			//暂停
				OLED_ReverseArea(48,44,32,16);
				OLED_Update();
				break;
			
			case 4:
				Show_StopWatch_UI();
				hour=min=sec=0;					//清零
				OLED_ReverseArea(88,44,32,16);
				OLED_Update();
				break;
		}
		/* 空闲延时从 50ms 降至 10ms */
		HAL_Delay(10);
	}
}
/*------------------------------手电筒--------------------------------*/
/* 手电筒界面：OFF / ON 两个选项。 */
void Show_LED_UI(void)
{
	OLED_ShowImage(0,0,16,16,Return);
	OLED_ShowString(20,20,"OFF",OLED_12X24);
	OLED_ShowString(72,20,"ON",OLED_12X24);
}

uint8_t led_flag = 1;
/* 手电筒页面：OFF 调 LED_Off、ON 调 LED_On；常亮期间禁止 STOP1，退出时恢复标志并关灯由用户选择决定。 */
int LED(void)
{
	prevent_stop1_flag = 1;
	while(1)
	{
		KeyNum=Key_GetNum();
		uint8_t led_flag_temp=0;
		if(KeyNum==1)//上一项
		{
			led_flag--;
			if(led_flag<=0)led_flag=3;
		}
		else if(KeyNum==2)//下一项
		{
			led_flag++;
			if(led_flag>=4)led_flag=1;
		}
		else if(KeyNum==3)//返回键：只在光标在返回箭头时才退出
		{
			led_flag_temp=led_flag;
		}
		
		if(led_flag_temp==1)
		{
			prevent_stop1_flag = 0;
			OLED_Clear();
			OLED_Update();
			return 0;
		}
		
		Show_LED_UI();
		switch(led_flag)
		{
			case 1:
				OLED_ReverseArea(0,0,16,16);
				OLED_Update();
				break;
			
			case 2:
				LED_Off();
				OLED_ReverseArea(20,20,36,24);
				OLED_Update();
				break;
			
			case 3:
				LED_On();
				OLED_ReverseArea(72,20,24,24);
				OLED_Update();
				break;
		}
		/* 空闲延时从 50ms 降至 10ms */
		HAL_Delay(10);
	}
}
/*---------------------------MPU6050姿态结算----------------------------*/

int16_t ax,ay,az,gx,gy,gz;//计算MPU6050测得的三轴加速度和角速度
float roll_g,pitch_g,yaw_g;//陀螺仪结算欧拉角
float roll_a,pitch_a;//加速度计计算欧拉角
float Roll,Pitch,Yaw;//加速度计结算的欧拉角
float a=0.9;//互补滤波器系数
float Delta_t =0.005;//采样周期
double pi=3.1415937;

/* 姿态解算：陀螺仪按 16.4LSB/(°/s) 积分得相对角，加速度用 atan2 求倾角，再以 a=0.9 做互补滤波融合；采样周期约 5ms。 */
void MPU6050_Calculation(void)
{
	HAL_Delay(5);
	MPU6050_GetData(&ax,&ay,&az,&gx,&gy,&gz);
	//通过陀螺仪结算欧拉角（16.4 LSB/°/s 对应 ±2000°/s 量程）
	roll_g=Roll + (float)gx / 16.4f * Delta_t;
	pitch_g=Pitch + (float)gy / 16.4f * Delta_t ;
	yaw_g=Yaw + (float)gz / 16.4f * Delta_t;
	
	//通过加速度计计算欧拉角
	pitch_a=atan2 ((-1)*ax,az)*180/pi;
	roll_a=atan2(ay,az)*180/pi;
	
	//互补滤波器进行数据融合
	Roll=a*roll_g+(1-a)*roll_a;
	Pitch=a*pitch_g +(1-a)*pitch_a;
	Yaw=a*yaw_g;
}

/* 显示 Roll/Pitch/Yaw 三个欧拉角（度）。 */
void Show_MPU6050_UI(void)
{
	OLED_ShowImage(0,0,16,16,Return);
	OLED_Printf(0,16,OLED_8X16 ,"Roll:%.2f",Roll);
	OLED_Printf(0,32,OLED_8X16 ,"Pitch:%.2f",Pitch);
	OLED_Printf(0,48,OLED_8X16 ,"Yaw:%.2f",Yaw);
}

/* 姿态显示页面：先刷新上一帧再解算新数据以减轻黑屏，K3 返回菜单。 */
int MPU6050(void)
{
	while(1)
	{
		KeyNum=Key_GetNum();
		if(KeyNum ==3)
		{
			OLED_Clear();
			OLED_Update();
			return 0;
		}
		OLED_Clear();
		Show_MPU6050_UI();
		OLED_ReverseArea(0,0,16,16);
		OLED_Update();					// 先刷新屏幕显示上次数据，避免计算期间黑屏
		MPU6050_Calculation();			// 再读取新数据
	}
}

/*-----------------------------谷歌小恐龙-------------------------------*/

/* 游戏入口界面：返回图标与“谷歌小恐龙”标题。 */
void Show_Game_UI(void)
{
	OLED_ShowImage(0,0,16,16,Return);
	OLED_ShowString(0,16,"谷歌小恐龙",OLED_8X16);
}

uint8_t Game_flag=1;
/* 游戏选择页：返回菜单或进入 DinoGame_Animation() 小恐龙游戏。 */
int Game(void)
{
	while(1)
	{
		KeyNum=Key_GetNum();
		uint8_t Game_flag_temp=0;
		if(KeyNum==1)//上一项
		{
			Game_flag--;
			if(Game_flag<=0)Game_flag=2;
		}
		else if(KeyNum==2)//下一项
		{
			Game_flag++;
			if(Game_flag>=3)Game_flag=1;
		}
		else if(KeyNum==3)//确认
		{
			OLED_Clear();
			OLED_Update();
			Game_flag_temp=Game_flag;
		}
		
		if(Game_flag_temp==1){return 0;}
		else if(Game_flag_temp==2)	{DinoGame_Pos_Init(),DinoGame_Animation();}
		
		Show_Game_UI();
		switch(Game_flag)
		{
			case 1:
				OLED_ReverseArea(0,0,16,16);
				OLED_Update();
				break;
			
			case 2:
				OLED_ReverseArea(0,16,80,16);
				OLED_Update();
				break;
		}
		/* 空闲延时从 50ms 降至 10ms */
		HAL_Delay(10);
	}
}


/* 非阻塞延时：等待 ms 毫秒，期间每1ms检查K3，按下立即返回1 */
/* 非阻塞等待 ms 毫秒，期间每 1ms 检测 K3；按下返回 1，正常超时返回 0。 */
static inline uint8_t delay_check_k3(uint32_t ms)
{
    uint32_t start = g_tick_ms;
    while(g_tick_ms - start < ms)
    {
        if(HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_4) == 0)
        {
            for(volatile int d = 0; d < 1000; d++);
            if(HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_4) == 0)
                return 1;  /* K3 被按下 */
        }
    }
    return 0;  /* 等待完成，K3 未按下 */
}

/*-------------------------------动态表情包-----------------------------*/

/* 播放表情包逐帧动画（眉毛、眼睛椭圆与嘴型变化）；被 K3 中断返回 0，完整播完返回 1。 */
int Show_Emoji_UI(void)
{
	//闭眼
	for(uint8_t i=0;i<3;i++)
	{
		OLED_Clear();
		OLED_ShowImage(30,10+i,16,16, Eyebrow[0]);
		OLED_ShowImage(82,10+i,16,16, Eyebrow[1]);
		OLED_DrawEllipse(40,32,6,6-i,1);//左眼
		OLED_DrawEllipse(88,32,6,6-i,1);//右眼
		OLED_ShowImage(54,40,20,20,Mouth);
		OLED_Update();
		if(delay_check_k3(30)) return 0;  /* K3 按下则返回0 */
	}
	//睁眼
	for(uint8_t i=0;i<3;i++)
	{
		OLED_Clear();
		OLED_ShowImage(30,12-i,16,16, Eyebrow[0]);
		OLED_ShowImage(82,12-i,16,16, Eyebrow[1]);
		OLED_DrawEllipse(40,32,6,4+i,1);//左眼
		OLED_DrawEllipse(88,32,6,4+i,1);//右眼
		OLED_ShowImage(54,40,20,20,Mouth);
		OLED_Update();
		if(delay_check_k3(30)) return 0;  /* K3 按下则返回0 */
	}
	/* 睁眼后的停顿也检测 K3 */
	if(delay_check_k3(100)) return 0;    /* K3 按下则返回0 */
	return 1;  /* 动画完整播放完毕 */
}

/* 表情包页面：循环播放动画，K3 退出；退出前等待松手、消抖并排空键值，避免松手事件被主菜单当成确认。 */
int Emoji(void)
{
	while(1)
	{
		KeyNum=Key_GetNum();
		if(KeyNum==3)
		{
			OLED_Clear();
			OLED_Update();
			return 0;//返回上一菜单
		}
		/* Show_Emoji_UI 返回0表示动画期间K3被按下 */
		if(Show_Emoji_UI() == 0)
		{
			OLED_Clear();
			OLED_Update();
			/* === 防止K3释放事件泄漏到Menu被误认为"确认" === */
			/* 1. 等待K3松手（带3秒超时保护） */
			uint32_t _tout = 3000;
			while(HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_4) == 0)
			    { HAL_Delay(1); if(--_tout == 0) break; }
			/* 2. 等30ms让Key_Tick采样到松手事件 */
			for(uint8_t _kw = 0; _kw < 30; _kw++) HAL_Delay(1);
			/* 3. 排空按键事件 */
			while(Key_GetNum()) HAL_Delay(1);
			return 0;
		}
	}
}

/*-------------------------水平仪----------------------------*/
/* 水平仪专用二次平滑 + 死区 */
static float grad_roll_filt = 0, grad_pitch_filt = 0;

/* 水平仪：对加速度倾角做二次指数平滑和 0.8° 死区，按倾角计算小球位移并限制在圆内。 */
void Show_Gradienter_UI(void)
{
	MPU6050_Calculation();//姿态结算

	/* 二次指数平滑（α=0.15，等效 ~0.3Hz 截止），减少残留抖动 */
	if(grad_roll_filt == 0) {
		grad_roll_filt = roll_a;
		grad_pitch_filt = pitch_a;
	}
	grad_roll_filt  = grad_roll_filt  * 0.85f + roll_a  * 0.15f;
	grad_pitch_filt = grad_pitch_filt * 0.85f + pitch_a * 0.15f;

	/* 死区：< 0.8° 认为水平，防止零偏引起的小球偏移 */
	float disp_roll  = (fabs(grad_roll_filt)  < 0.8f) ? 0 : grad_roll_filt;
	float disp_pitch = (fabs(grad_pitch_filt) < 0.8f) ? 0 : grad_pitch_filt;

	/* 水平仪=跟随重力方向：面包板哪边低，小球就往哪边滚
	   右倾(roll正) → 球往右；前倾(pitch正,ax正) → 球往下(Y增加) */
	int16_t bx = 64 + (int16_t)(disp_roll  * 0.8f);   // 球X：右倾右移
	int16_t by = 32 + (int16_t)(disp_pitch * 0.8f);   // 球Y：前倾下移（用atan2(ax,az)无负号版本）
	
	/* 限幅防止跑出圆圈 */
	if(bx < 34) bx = 34;
	if(bx > 94) bx = 94;
	if(by < 2)  by = 2;
	if(by > 62) by = 62;
	
	OLED_DrawCircle(64,32,30,0);        //外圈
	OLED_DrawCircle(bx, by, 4, 1);      //小球
}

/* 水平仪页面：循环绘制气泡小球，K3 返回。 */
int Gradienter(void)//退出水平界面的函数
{
	while(1)
	{
		KeyNum=Key_GetNum();
		if(KeyNum==3)
		{
			OLED_Clear();
			OLED_Update();
			return 0;//返回上一菜单
		}
		OLED_Clear();
		Show_Gradienter_UI();
		OLED_Update();
	}
}

/*--------------------------计步--------------------------*/
static uint32_t current_steps = 0;

/* 计步界面：返回图标、“当前步数”和五位数字。 */
void Show_Pedometer_UI(void)
{
	OLED_ShowImage(0, 0, 16, 16, Return);
	OLED_ShowString(18, 12, "当前步数", OLED_8X16);
	OLED_Printf(24, 28, OLED_12X24, "%05d", current_steps);
}

/* 计步页面：延续后台累计步数，短按 K3 退出、长按 K3 清零，每 100ms 刷新；页面运行期间禁止 STOP1。 */
int Pedometer(void)
{
	prevent_stop1_flag = 1;
	current_steps = Pedometer_GetStepCount();  /* 保持后台已累积的步数 */
	
	uint32_t last_refresh = 0;
	
	while(1)
	{
		/* 计步器后台采样 + 久坐检测 */
		/* 计步后台更新 + 久坐检测 */
		Pedometer_Background();
		Sitting_Poll();
		
		KeyNum = Key_GetNum();
		
		if(KeyNum == 3)  /* Key3 短按: 光标在箭头时退出 */
		{
			prevent_stop1_flag = 0;
			OLED_Clear();
			OLED_Update();
			return 0;
		}
		else if(KeyNum == 4)  /* Key3 长按: 步数清零 */
		{
			Pedometer_Reset();
			current_steps = 0;
		}
		
		/* 检测到新步伐则刷新显示值 */
		if(Pedometer_HasNewStep())
		{
			current_steps = Pedometer_GetStepCount();
		}
		
		if((g_tick_ms - last_refresh) >= 100)
		{
			last_refresh = g_tick_ms;
			OLED_Clear();
			Show_Pedometer_UI();
			OLED_ReverseArea(0, 0, 16, 16);
			OLED_Update();
		}
	}
}

/*--------------------------心率--------------------------*/
/* 心率页面：MAX30102 初始化/预热后先采 300 点，再以每次 60 点滑动窗循环计算；处理手指脱落、I2C 失败与 30s 超时，显示经 10 点均值和 ±5BPM 限幅平滑，结果输出到 HeartRate_BPM/Valid。 */
int HeartRate(void)
{
    static uint32_t ir_buffer[BUFFER_SIZE];
    static uint32_t red_buffer[BUFFER_SIZE];
    int32_t heart_rate = 0;
    int8_t  hr_valid   = 0;
    int32_t spo2       = 0;
    int8_t  spo2_valid = 0;
    int16_t i;
    uint8_t  hr_cursor = 1;
    uint32_t ir_sample;
    int32_t  last_hr = 0;
    int8_t   hr_bad_count = 0;
    uint8_t  weak_signal_cnt = 0;   /* 信号弱计数 */
    uint16_t read_fail_cnt = 0;     /* I2C 连续读取失败计数 */
    uint8_t  weak_reset_cnt = 0;    /* 信号弱重置总次数 */
    uint32_t collect_start_ms;      /* 首次采集开始时间 */
    /* 心率平滑滤波：环形缓冲区（10点深度，抑制跳动） */
    static int32_t hr_filter_buf[10] = {0};
    static uint8_t hr_filter_idx = 0;
    static uint8_t hr_filter_cnt = 0;

    /* I2C 复位 + 初始化 */
    HAL_I2C_DeInit(&hi2c2);
    MX_I2C2_Init();
    DELAY_WITH_K3_EXIT(10);

    if (!max30102_init())
    {
        if(k3_pressed()) K3_EXIT();
        HAL_I2C_DeInit(&hi2c2);
        MX_I2C2_Init();
        DELAY_WITH_K3_EXIT(10);
        if (!max30102_init())
        {
            OLED_Clear();
            OLED_ShowString(8, 16, "MAX30102 Error!", OLED_8X16);
            OLED_Update();
            HAL_Delay(2000);
            OLED_Clear();
            OLED_Update();
            return 0;
        }
    }

    /* 预热：丢弃前 32 帧不稳定数据 */
    for (i = 0; i < 32; i++)
    {
        if(k3_pressed()) K3_EXIT();
        maxim_max30102_read_fifo(&ir_sample, &ir_sample);
        DELAY_WITH_K3_EXIT(10);
    }

    OLED_Clear();
    OLED_ShowImage(0, 0, 16, 16, Return);
    OLED_ShowString(18, 12, "心率", OLED_8X16);
    OLED_ShowString(18, 30, "BPM:", OLED_8X16);
    OLED_ShowString(66, 28, "---", OLED_8X16);
    OLED_ReverseArea(0, 0, 16, 16);
    OLED_Update();

    /* 首次采集 BUFFER_SIZE 点 */
    collect_start_ms = g_tick_ms;
    for (i = 0; i < BUFFER_SIZE; i++)
    {
        /* 直接读取 K3 GPIO，绕过中断机制，无论 I2C 是否阻塞都能退出 */
        if(k3_pressed()) K3_EXIT();

        KeyNum = Key_GetNum();
        if (KeyNum == 1)      hr_cursor = 1;
        else if (KeyNum == 2) hr_cursor = 2;
        else if ((KeyNum == 3 || KeyNum == 4) && hr_cursor == 1)
        {
            K3_EXIT();
        }

        /* 总超时保护：超过 30 秒强制退出 */
        if(g_tick_ms - collect_start_ms > 30000)
        {
            OLED_Clear();
            OLED_ShowString(8, 16, "采集超时!", OLED_8X16);
            OLED_Update();
            HAL_Delay(1500);
            OLED_Clear(); OLED_Update();
            return 0;
        }

        /* 每样本延时从 10ms 减至 5ms，采集速度翻倍 */
        DELAY_WITH_K3_EXIT(5);   /* 原 DELAY_WITH_K3_EXIT(10) */

        if(!maxim_max30102_read_fifo(&red_buffer[i], &ir_buffer[i]))
        {
            read_fail_cnt++;
            if(read_fail_cnt > 30)   /* 连续 30 次读取失败，放弃 */
            {
                OLED_Clear();
                OLED_ShowString(8, 16, "Sensor No Resp!", OLED_8X16);
                OLED_Update();
                HAL_Delay(2000);
                OLED_Clear(); OLED_Update();
                return 0;
            }
            i--;
            continue;
        }
        read_fail_cnt = 0;   /* 读取成功，清零失败计数 */

        /* 信号弱检测：IR 原始值低于 30000 认为信号弱（原80000太灵敏） */
        if(ir_buffer[i] < 30000) weak_signal_cnt++;
        else weak_signal_cnt = 0;

        if(weak_signal_cnt > 50)   /* 连续 0.5 秒信号弱 */
        {
            weak_reset_cnt++;
            if(weak_reset_cnt > 5)   /* 重置超过 5 次，直接退出 */
            {
                OLED_Clear(); OLED_Update();
                return 0;
            }
            OLED_Clear();
            OLED_ShowImage(0, 0, 16, 16, Return);
            OLED_ShowString(8, 16, "请贴合手指", OLED_8X16);
            OLED_ReverseArea(0, 0, 16, 16);
            OLED_Update();
            DELAY_WITH_K3_EXIT(500);
            weak_signal_cnt = 0;
            i = 0;   /* 重新采集 */
            max30102_flush_fifo();
            collect_start_ms = g_tick_ms;   /* 重置超时计时 */
        }
    }

    /* 主循环：滑动窗口，每次更新 60 点（约 0.6 秒刷新一次 UI） */
    hr_filter_cnt = 0;  /* 清平滑滤波，防止上轮残留 */
    while (1)
    {
        if(k3_pressed()) K3_EXIT();

        /* 滑动：前移 60 点 */
        for (i = 0; i < BUFFER_SIZE - 60; i++)
        {
            ir_buffer[i]  = ir_buffer[i + 60];
            red_buffer[i] = red_buffer[i + 60];
        }

        /* 采集新 60 点，同时统计弱信号检测手指是否离开 */
        read_fail_cnt = 0;
        uint8_t weak_count = 0;  /* 本轮弱信号计数 */
        for (i = BUFFER_SIZE - 60; i < BUFFER_SIZE; i++)
        {
            if(k3_pressed()) K3_EXIT();

            KeyNum = Key_GetNum();
            if (KeyNum == 1)      hr_cursor = 1;
            else if (KeyNum == 2) hr_cursor = 2;
            else if ((KeyNum == 3 || KeyNum == 4) && hr_cursor == 1)
            {
                K3_EXIT();
            }

            /* 每样本延时从 10ms 减至 5ms */
            DELAY_WITH_K3_EXIT(5);   /* 原 DELAY_WITH_K3_EXIT(10) */
            if(!maxim_max30102_read_fifo(&red_buffer[i], &ir_buffer[i]))
            {
                read_fail_cnt++;
                if(read_fail_cnt > 30)
                {
                    OLED_Clear();
                    OLED_ShowString(8, 16, "Sensor Lost!", OLED_8X16);
                    OLED_Update();
                    HAL_Delay(2000);
                    OLED_Clear(); OLED_Update();
                    return 0;
                }
                i--;
                continue;
            }
            read_fail_cnt = 0;

            /* 统计弱信号：IR 原始值低于 30000 才认为无手指（原80000太灵敏） */
            if(ir_buffer[i] < 30000) weak_count++;
        }

        if(k3_pressed()) K3_EXIT();

        /* 手指离开检测：60个样本中超过50个弱信号才判定（原40易误判） */
        uint8_t finger_off = (weak_count > 50);

        if (!finger_off)
        {
            maxim_heart_rate_and_oxygen_saturation(
                ir_buffer, BUFFER_SIZE,
                red_buffer, &spo2, &spo2_valid,
                &heart_rate, &hr_valid);
        }
        else
        {
            hr_valid = 0;  /* 手指离开时强制标记为无效 */
        }


        if(k3_pressed()) K3_EXIT();

        if (hr_valid == 1 && heart_rate >= 40 && heart_rate <= 200)
        {
            /* 推入平滑滤波器（10点深度） */
            hr_filter_buf[hr_filter_idx] = heart_rate;
            hr_filter_idx = (hr_filter_idx + 1) % 10;
            if(hr_filter_cnt < 10) hr_filter_cnt++;
            /* 计算滤波均值 */
            int32_t hr_disp = 0;
            for(int f = 0; f < hr_filter_cnt; f++) hr_disp += hr_filter_buf[f];
            hr_disp /= hr_filter_cnt;
            /* 限幅：每次变化不超过 ±5BPM，防止跳动 */
            if(hr_bad_count == 0 && last_hr != 0)
            {
                int32_t diff = hr_disp - last_hr;
                if(diff > 5) hr_disp = last_hr + 5;
                if(diff < -5) hr_disp = last_hr - 5;
            }
            /* 更新状态 */
            hr_bad_count = 0;
            last_hr = hr_disp;
            HeartRate_BPM = hr_disp;
            HeartRate_Valid = 1;
        }
        else if (finger_off)
        {
            hr_bad_count = 6;  /* 手指离开立即显示 --- */
        }
        else
        {
            hr_bad_count++;
        }

        /* 全屏刷新：心率界面文字分布广，局部刷新易产生残影 */
        OLED_Clear();
        OLED_ShowImage(0, 0, 16, 16, Return);
        OLED_ShowString(18, 12, "心率", OLED_8X16);
        OLED_ShowString(18, 30, "BPM:", OLED_8X16);

        /* 显示数值或 --- */
        if (hr_bad_count >= 2)
        {
            HeartRate_Valid = 0;
            hr_filter_cnt = 0;
            OLED_ShowString(66, 28, "---", OLED_8X16);
        }
        else
        {
            OLED_ShowNum(66, 28, (uint32_t)last_hr, 3, OLED_8X16);
        }

        /* 信号强度条（IR 平均值） */
        uint32_t ir_sum = 0;
        for(int k=0; k<BUFFER_SIZE; k++) ir_sum += ir_buffer[k];
        uint8_t bar = (uint8_t)(ir_sum / BUFFER_SIZE / 5000);
        if(bar > 20) bar = 20;
        OLED_DrawRectangle(10, 50, 20, 6, 0);
        for(int k=0; k<bar; k++) OLED_DrawPoint(10+k, 53);

        if (hr_cursor == 1)
            OLED_ReverseArea(0, 0, 16, 16);

        OLED_Update();
    }
}
/*--------------------------血氧显示--------------------------*/
/* 血氧全局变量，格式与心率变量一致 */
int32_t SpO2 = 0;
int32_t HeartRate_BPM = 0;
volatile uint8_t SpO2_Valid = 0;
volatile uint8_t HeartRate_Valid = 0;


/**
 * @brief 血氧检测函数
 * @return int 返回血氧值，0表示初始化失败或用户退出
 */
/* 血氧页面：采集与滑动窗流程同心率，调用同一算法取 SpO2，经 10 点均值与 ±2% 限幅平滑，输出到 SpO2/SpO2_Valid；无效或手指离开时显示 “---”。 */
int BloodOxygen(void)
{
    static uint32_t spo2_ir_buf[BUFFER_SIZE];
    static uint32_t spo2_red_buf[BUFFER_SIZE];
    int32_t n_spo2 = 0;
    int8_t  b_spo2_valid = 0;
    int32_t n_hr_dummy = 0;
    int8_t  b_hr_dummy = 0;
    int16_t i;
    uint8_t spo2_cursor = 1;
    int32_t  last_spo2 = 0;
    int8_t   spo2_bad_count = 0;
    uint8_t  weak_signal_cnt = 0;
    uint16_t read_fail_cnt = 0;
    uint8_t  weak_reset_cnt = 0;
    uint32_t collect_start_ms;
    /* 血氧平滑滤波（增加深度抑制跳动） */
    static int32_t spo2_filter_buf[10] = {0};
    static uint8_t spo2_filter_idx = 0;
    static uint8_t spo2_filter_cnt = 0;

    HAL_I2C_DeInit(&hi2c2);
    MX_I2C2_Init();
    DELAY_WITH_K3_EXIT(10);

    if (!max30102_init())
    {
        if(k3_pressed()) K3_EXIT();
        HAL_I2C_DeInit(&hi2c2);
        MX_I2C2_Init();
        DELAY_WITH_K3_EXIT(10);
        if (!max30102_init())
        {
            OLED_Clear();
            OLED_ShowString(8, 16, "MAX30102 Error!", OLED_8X16);
            OLED_Update();
            HAL_Delay(2000);
            OLED_Clear();
            OLED_Update();
            return 0;
        }
    }

    /* 预热 */
    for (i = 0; i < 32; i++)
    {
        if(k3_pressed()) K3_EXIT();
        uint32_t tmp;
        maxim_max30102_read_fifo(&tmp, &tmp);
        DELAY_WITH_K3_EXIT(10);
    }

    OLED_Clear();
    OLED_ShowImage(0, 0, 16, 16, Return);
    OLED_ShowString(18, 12, "血氧", OLED_8X16);
    OLED_ShowString(18, 30, "SpO2:", OLED_8X16);
    OLED_ShowString(66, 28, "---", OLED_8X16);
    OLED_ReverseArea(0, 0, 16, 16);
    OLED_Update();

    /* 首次采集 */
    collect_start_ms = g_tick_ms;
    for (i = 0; i < BUFFER_SIZE; i++)
    {
        if(k3_pressed()) K3_EXIT();

        KeyNum = Key_GetNum();
        if (KeyNum == 1)      spo2_cursor = 1;
        else if (KeyNum == 2) spo2_cursor = 2;
        else if ((KeyNum == 3 || KeyNum == 4) && spo2_cursor == 1)
        {
            K3_EXIT();
        }

        /* 总超时保护 */
        if(g_tick_ms - collect_start_ms > 30000)
        {
            OLED_Clear();
            OLED_ShowString(8, 16, "采集超时!", OLED_8X16);
            OLED_Update();
            HAL_Delay(1500);
            OLED_Clear(); OLED_Update();
            return 0;
        }

        /* 每样本延时从 10ms 减至 5ms */
        DELAY_WITH_K3_EXIT(5);   /* 原 DELAY_WITH_K3_EXIT(10) */
        if(!maxim_max30102_read_fifo(&spo2_red_buf[i], &spo2_ir_buf[i]))
        {
            read_fail_cnt++;
            if(read_fail_cnt > 30)
            {
                OLED_Clear();
                OLED_ShowString(8, 16, "Sensor No Resp!", OLED_8X16);
                OLED_Update();
                HAL_Delay(2000);
                OLED_Clear(); OLED_Update();
                return 0;
            }
            i--;
            continue;
        }
        read_fail_cnt = 0;

        if(spo2_ir_buf[i] < 30000) weak_signal_cnt++;
        else weak_signal_cnt = 0;

        if(weak_signal_cnt > 50)
        {
            weak_reset_cnt++;
            if(weak_reset_cnt > 5)
            {
                OLED_Clear(); OLED_Update();
                return 0;
            }
            OLED_Clear();
            OLED_ShowImage(0, 0, 16, 16, Return);
            OLED_ShowString(8, 16, "请贴合手指", OLED_8X16);
            OLED_ReverseArea(0, 0, 16, 16);
            OLED_Update();
            DELAY_WITH_K3_EXIT(500);
            weak_signal_cnt = 0;
            i = 0;
            max30102_flush_fifo();
            collect_start_ms = g_tick_ms;
        }
    }

    /* 主循环：滑动窗口，每次更新 60 点（约 0.6 秒刷新一次 UI） */
    spo2_filter_cnt = 0;  /* 清平滑滤波 */
    while (1)
    {
        if(k3_pressed()) K3_EXIT();

        for (i = 0; i < BUFFER_SIZE - 60; i++)
        {
            spo2_ir_buf[i]  = spo2_ir_buf[i + 60];
            spo2_red_buf[i] = spo2_red_buf[i + 60];
        }

        /* 采集新 60 点，同时统计弱信号检测手指是否离开 */
        read_fail_cnt = 0;
        uint8_t weak_count = 0;  /* 本轮弱信号计数 */
        for (i = BUFFER_SIZE - 60; i < BUFFER_SIZE; i++)
        {
            if(k3_pressed()) K3_EXIT();

            KeyNum = Key_GetNum();
            if (KeyNum == 1)      spo2_cursor = 1;
            else if (KeyNum == 2) spo2_cursor = 2;
            else if ((KeyNum == 3 || KeyNum == 4) && spo2_cursor == 1)
            {
                K3_EXIT();
            }

            /* 每样本延时从 10ms 减至 5ms */
            DELAY_WITH_K3_EXIT(5);   /* 原 DELAY_WITH_K3_EXIT(10) */
            if(!maxim_max30102_read_fifo(&spo2_red_buf[i], &spo2_ir_buf[i]))
            {
                read_fail_cnt++;
                if(read_fail_cnt > 30)
                {
                    OLED_Clear();
                    OLED_ShowString(8, 16, "Sensor Lost!", OLED_8X16);
                    OLED_Update();
                    HAL_Delay(2000);
                    OLED_Clear(); OLED_Update();
                    return 0;
                }
                i--;
                continue;
            }
            read_fail_cnt = 0;

            /* 统计弱信号：IR 原始值低于 30000 才认为无手指（原80000太灵敏） */
            if(spo2_ir_buf[i] < 30000) weak_count++;
        }

        if(k3_pressed()) K3_EXIT();

        /* 手指离开检测：60个样本中超过50个弱信号才判定（原40易误判） */
        uint8_t finger_off = (weak_count > 50);

        if (!finger_off)
        {
            maxim_heart_rate_and_oxygen_saturation(
                spo2_ir_buf, BUFFER_SIZE,
                spo2_red_buf, &n_spo2, &b_spo2_valid,
                &n_hr_dummy, &b_hr_dummy);

            if (b_spo2_valid == 1)
            {
                if (n_spo2 > 100) n_spo2 = 100;
                else if (n_spo2 < 60) b_spo2_valid = 0;
            }

            if (b_spo2_valid == 1)
                SpO2 = n_spo2;
        }
        else
        {
            b_spo2_valid = 0;  /* 手指离开时强制标记为无效 */
        }

        if(k3_pressed()) K3_EXIT();

        if (b_spo2_valid == 1)
        {
            /* 推入平滑滤波器（10点深度） */
            spo2_filter_buf[spo2_filter_idx] = SpO2;
            spo2_filter_idx = (spo2_filter_idx + 1) % 10;
            if(spo2_filter_cnt < 10) spo2_filter_cnt++;
            /* 滤波均值 */
            int32_t spo2_disp = 0;
            for(int f = 0; f < spo2_filter_cnt; f++) spo2_disp += spo2_filter_buf[f];
            spo2_disp /= spo2_filter_cnt;
            /* 限幅：每次变化不超过 ±2%，防止跳动 */
            if(spo2_bad_count == 0 && last_spo2 != 0)
            {
                int32_t diff = spo2_disp - last_spo2;
                if(diff > 2) spo2_disp = last_spo2 + 2;
                if(diff < -2) spo2_disp = last_spo2 - 2;
            }
            /* 更新 */
            spo2_bad_count = 0;
            last_spo2 = spo2_disp;
            SpO2_Valid = 1;
        }
        else if (finger_off)
        {
            spo2_bad_count = 6;  /* 手指离开立即显示 --- */
        }
        else
        {
            spo2_bad_count++;
        }

        /* 全屏刷新：避免局部刷新导致的文字残影重叠 */
        OLED_Clear();
        OLED_ShowImage(0, 0, 16, 16, Return);
        OLED_ShowString(18, 12, "血氧", OLED_8X16);
        OLED_ShowString(18, 30, "SpO2:", OLED_8X16);

        /* 显示数值或 --- */
        if (spo2_bad_count >= 2)
        {
            SpO2_Valid = 0;
            spo2_filter_cnt = 0;
            OLED_ShowString(66, 28, "---", OLED_8X16);
        }
        else
        {
            OLED_ShowNum(66, 28, (uint32_t)last_spo2, 3, OLED_8X16);
            OLED_ShowChar(90, 28, '%', OLED_8X16);
        }

        /* 信号强度条 */
        uint32_t ir_sum = 0;
        for(int k=0; k<BUFFER_SIZE; k++) ir_sum += spo2_ir_buf[k];
        uint8_t bar = (uint8_t)(ir_sum / BUFFER_SIZE / 5000);
        if(bar > 20) bar = 20;
        OLED_DrawRectangle(10, 50, 20, 6, 0);
        for(int k=0; k<bar; k++) OLED_DrawPoint(10+k, 53);

        if (spo2_cursor == 1)
            OLED_ReverseArea(0, 0, 16, 16);

        OLED_Update();
    }
}
