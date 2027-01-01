/**
  ******************************************************************************
  * @file    Key.c
  * @brief   三按键扫描、键值锁存与自动省电（息屏 / STOP1 休眠）。
  *
  * TIM2 每 1ms 中断，在 menu.c 的 TIM2_1ms_Handler() 中调用 Key_Tick() 与
  * Key3_Tick()：前者约 20ms 采样一次并在“松手沿”把键号锁存到 Key_Num，
  * 后者累计 K3 按下时长用于长按判定。菜单任务通过 Key_GetNum() 取走事件。
  * 空闲 35s 后按业务状态选择进入 STOP1（K3 经 EXTI4 唤醒）或仅关闭 OLED。
  * 键号：1=K1(PB1)，2=K2(PA6)，3=K3(PA4) 短按，4=K3(PA4) 长按。
  ******************************************************************************
  */
#include "Key.h"
#include "gpio.h"
#include "stm32l4xx.h"					// Device header
#include "OLED.h"						// 自动息屏需要操作OLED
#include "LED.h"
#include "tim.h"
#include "Sitting.h"

/* 锁存的按键事件：0=无事件，1~4=键号；Key_Tick() 写入，Key_GetNum() 读走后清零。 */
uint8_t Key_Num;

/* 自动息屏相关 */
extern volatile uint32_t g_tick_ms;		// 定义在 menu.c
volatile uint32_t LastActivityTick = 0;	// 最后按键活动时间
volatile uint8_t auto_off_active = 0;	// 息屏标志
#define AUTO_OFF_MS  35000				// 35 秒无操作自动息屏

/* 外部函数/变量声明 */
extern void SystemClock_Config(void);
extern TIM_HandleTypeDef htim2;
extern uint8_t start_timing_flag;		// 秒表运行标志（menu.c）
extern volatile uint8_t prevent_stop1_flag;	// 计步/LED/秒表界面禁止 STOP1（menu.c）

/**
  * @brief  按键模块初始化：重新执行 GPIO 初始化，并清空活动时间与息屏状态。
  * @param  无
  * @retval 无
  */
void Key_Init(void)
{
	MX_GPIO_Init();
	LastActivityTick = 0;
	auto_off_active = 0;
}

/**
  * @brief  判断当前业务是否允许进入 STOP1 深度休眠。
  * @retval 1=允许；0=秒表运行中、LED 正点亮，或计步/LED/秒表界面要求保持运行。
  * @note   PB15 即 LED 引脚，输出低电平 RESET 表示灯亮；prevent_stop1_flag
  *         由 menu.c 在禁止休眠的界面置位。
  */

/* 判断能否进入 STOP1 */
static uint8_t CanEnterSTOP1(void)
{
	if(start_timing_flag == 1) return 0;
	if(HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_15) == GPIO_PIN_RESET)
		return 0;
	if(prevent_stop1_flag) return 0;

	return 1;
}

/**
  * @brief  进入 STOP1 深度休眠并用 K3(PA4) 的 EXTI4 下降沿唤醒。
  * @note   流程：关 OLED、停 TIM2、记录久坐计时起点、配置唤醒中断后 WFI；
  *         唤醒返回前恢复系统时钟与 TIM2 基准、用 RTC 补偿久坐计时、恢复 PA4
  *         为普通上拉输入和 OLED 显示，最后等待 K3 松手并消抖、清空键值，
  *         避免唤醒用的那次长按被菜单当成按键事件。函数在 WFI 处阻塞。
  */

/* ===========================================================================
 * STOP1 真休眠（秒表停、LED 保持当前状态）
 * =========================================================================== */
static void Enter_STOP1_Sleep(void)
{
	/* ---------- 1. 关 OLED，不关 LED（GPIO 在 STOP1 下冻结保持） ---------- */
	OLED_WriteCommand(0xAE);
	HAL_Delay(5);

	/* ---------- 2. 停 TIM2 ---------- */
	HAL_NVIC_DisableIRQ(TIM2_IRQn);

	/* ---------- 2.5 久坐提醒：记录STOP1进入时间 ---------- */
	Sitting_OnEnterStop();

	/* ---------- 3. 配置 K3(PA4) 为 EXTI4 下降沿唤醒 ---------- */
	__HAL_RCC_SYSCFG_CLK_ENABLE();
	SYSCFG->EXTICR[1] &= ~SYSCFG_EXTICR2_EXTI4;
	SYSCFG->EXTICR[1] |= SYSCFG_EXTICR2_EXTI4_PA;
	EXTI->FTSR1 |= EXTI_FTSR1_FT4;
	EXTI->PR1 |= EXTI_PR1_PIF4;
	EXTI->IMR1 |= EXTI_IMR1_IM4;
	HAL_NVIC_SetPriority(EXTI4_IRQn, 0, 0);
	HAL_NVIC_EnableIRQ(EXTI4_IRQn);

	/* ---------- 4. 进入 STOP1 ---------- */
	__HAL_PWR_CLEAR_FLAG(PWR_FLAG_WU);
	HAL_PWREx_EnterSTOP1Mode(PWR_STOPENTRY_WFI);

	/* ========== EXTI4 唤醒后执行至此 ========== */

	/* ---------- 5. 恢复系统时钟 ---------- */
	SystemClock_Config();
	HAL_InitTick(TICK_INT_PRIORITY);
	MX_TIM2_Init();
	HAL_NVIC_SetPriority(TIM2_IRQn, 0, 0);
	HAL_NVIC_EnableIRQ(TIM2_IRQn);
	HAL_TIM_Base_Start_IT(&htim2);
	g_tick_ms = 0;

	/* ---------- 5.5 久坐提醒：用RTC补偿STOP1期间计时 ---------- */
	Sitting_OnExitStop();

	/* ---------- 6. 恢复 PA4 为 GPIO 输入上拉 ---------- */
	EXTI->IMR1 &= ~EXTI_IMR1_IM4;
	EXTI->FTSR1 &= ~EXTI_FTSR1_FT4;
	SYSCFG->EXTICR[1] &= ~SYSCFG_EXTICR2_EXTI4;
	GPIO_InitTypeDef gpio = {0};
	gpio.Pin = GPIO_PIN_4;
	gpio.Mode = GPIO_MODE_INPUT;
	gpio.Pull = GPIO_PULLUP;
	HAL_GPIO_Init(GPIOA, &gpio);
	EXTI->PR1 |= EXTI_PR1_PIF4;

	/* ---------- 7. 恢复 OLED ---------- */
	OLED_WriteCommand(0xAF);
	HAL_Delay(5);
	OLED_Update();
	HAL_Delay(2);

	/* ---------- 8. 等 K3 松手 + 排空按键 ---------- */
	uint32_t tout = 3000;
	while(HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_4) == 0)
		{ HAL_Delay(1); if(--tout == 0) break; }
	for(uint8_t kw = 0; kw < 30; kw++) HAL_Delay(1);
	Key_Num = 0;
}

/* ===========================================================================
 * 仅息屏（不阻塞 CPU），秒表和 LED 不受影响
 * =========================================================================== */
static void Enter_ScreenOff(void)
{
	OLED_WriteCommand(0xAE);
}

static void Exit_ScreenOff(void)
{
	OLED_WriteCommand(0xAF);
	OLED_Update();
}

/**
  * @brief  仅关屏模式下的唤醒收尾：清息屏标志、刷新活动时间，并等 K3 松手
  *         消抖、清空键值，防止唤醒动作误触发菜单。
  */

/* 息屏唤醒通用处理 */
static void WakeUp(void)
{
	auto_off_active = 0;
	LastActivityTick = g_tick_ms;
	uint32_t tout = 3000;
	while(HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_4) == 0)
		{ HAL_Delay(1); if(--tout == 0) break; }
	for(uint8_t kw = 0; kw < 30; kw++) HAL_Delay(1);
	Key_Num = 0;
}

/**
  * @brief  菜单任务周期调用：取走一次按键事件，并处理自动息屏、休眠与唤醒。
  * @retval 0 表示无有效按键，或本次刚从休眠/息屏唤醒（唤醒动作不上报）；
  *         1~4 为键号，定义见本文件头。
  */
uint8_t Key_GetNum(void)
{
	uint8_t Temp;

	/* ---- 自动息屏检测 ---- */
	if(!auto_off_active)
	{
		if(g_tick_ms - LastActivityTick > AUTO_OFF_MS)
		{
			auto_off_active = 1;
			if(CanEnterSTOP1())
			{
				/* 空闲 → 真 STOP1 休眠（阻塞） */
				Enter_STOP1_Sleep();
				auto_off_active = 0;
				LastActivityTick = g_tick_ms;
				return 0;
			}
			else
			{
				/* 秒表运行中或 LED 亮 → 只关屏，不阻塞 */
				Enter_ScreenOff();
				LastActivityTick = g_tick_ms;
				return 0;
			}
		}
	}

	/* ---- 息屏状态：检测 K3 唤醒（仅对关屏模式有效，STOP1 走 Enter_STOP1_Sleep 内部） ---- */
	if(auto_off_active)
	{
		if(HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_4) == 0)
		{
			for(volatile int d = 0; d < 1000; d++);
			if(HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_4) == 0)
			{
				Exit_ScreenOff();
				WakeUp();
				return 0;
			}
		}
		return 0;
	}

	/* ---- 正常按键读取 ---- */
	if(Key_Num)
	{
		Temp = Key_Num;
		Key_Num = 0;
		LastActivityTick = g_tick_ms;	// 有按键活动，刷新计时
		return Temp;
	}
	else
	{
		return 0;
	}
}

/* K3(PA4) 按下持续计数：Key3_Tick() 每 1ms 累加，超过 1000 约为按住 1s，用于长按判定。 */
int Press_Time;

/**
  * @brief  K3 按下时长扫描，需在 1ms 定时中断中调用：按下累加、松开清零。
  */
void Key3_Tick(void)
{
	if( HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_4) == 0)//按键按下
	{
		Press_Time++;
	}
	if( HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_4) == 1)//按键松开
	{
		Press_Time=0;
	}
}

/**
  * @brief  读取当前实时按键状态（电平，不带松手锁存）。
  * @retval 0=无键；1=K1(PB1)；2=K2(PA6)；3=K3(PA4) 短按；4=K3(PA4) 长按。
  * @note   多键同时按下时按 if 顺序优先返回编号小的键；长按阈值依赖 Press_Time。
  */
uint8_t Key_GetState(void)
{
	
	if ( HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_1) == 0)
	{
		return 1;
	}
	else if ( HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_6) == 0)
	{
		return 2;
	}
	else if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_4) == 0&&Press_Time>1000)
	{
		return 4;
	}
	
	else if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_4) == 0)
	{
		return 3;
	}
	
	else
	{
		return 0;
	}
	
}

/**
  * @brief  按键周期扫描与松手事件锁存，需在 1ms 定时中断中调用。
  * @note   Count 计满 20 约每 20ms 采样一次；当“上一次状态非 0、本次为 0”
  *         （松手沿）时把刚松开的键号写入 Key_Num，因此菜单读到的是一次完整
  *         单击/长按事件，而不是按住期间的连续电平。
  */
void Key_Tick(void)
{
	static uint8_t Count;
	static uint8_t CurrentState,PreState;
	Count++;
	if(Count>=20)
	{
		Count=0;
		PreState=CurrentState;
		CurrentState=Key_GetState();
		if(PreState!=0&&CurrentState==0)
		{
			Key_Num=PreState;
		}
	}
}
