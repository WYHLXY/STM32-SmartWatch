/**
  ******************************************************************************
  * @file    Pedometer.c
  * @brief   计步算法：三轴合加速度 → 滑动平均 → 峰谷检测 + 时间间隔防抖。
  *
  * 调用方式：menu.c 的 Pedometer_Background() 每 20ms 调用一次 Pedometer_Update()
  * （约 50Hz）；是否构成一步的时间间隔用 GetTickMs() 毫秒时间戳判定，与采样率弱相关。
  * 量程换算：MPU6050.c 实际配置为 ±16g、2048 LSB/g，故系数 16/32768 = 1/2048 g/LSB。
  ******************************************************************************
  */
#include "Pedometer.h"
#include "MPU6050.h"
#include "math.h"

/* 避免FPU中断冲突，用宏替代fabsf */
#define ABSF(x) (((x) >= 0.0f) ? (x) : (-(x)))

/**
 * @brief  加速度计缩放因子
 *         将16位有符号ADC值转换为g值（重力加速度单位）
 *         16.0f为MPU6050的满量程范围（±8g时灵敏度为4096 LSB/g）
 *         32768为16位有符号数的最大值
 */
/* 1 LSB 对应的 g 数；与 ±16g 配置匹配。其上方 Doxygen 注释中的 ±8g/4096 是旧量程描述，未改动原文。 */
#define ACCEL_SCALE_FACTOR    (16.0f / 32768.0f)

/**
 * @brief  采样频率（赫兹）
 *         计步器的工作频率，每秒采样100次
 */
#define SAMPLE_FREQ_HZ        100.0f

/**
 * @brief  最小步间隔（毫秒）
 *         防止误检测，两次有效步伐之间的最小时间间隔
 */
#define MIN_STEP_INTERVAL_MS  300

/**
 * @brief  峰值检测阈值（g）
 *         加速度幅值的峰值必须超过此值才可能是步伐。
 *         静止时幅值恒为 1.0g（重力），故阈值设在 1.05g 以上，
 *         排除静止噪声，仅保留行走时的额外动态加速度。
 */
#define PEAK_THRESHOLD_G      	1.08f

/**
 * @brief  峰谷差值阈值（g）
 *         峰值与前一谷值之差必须大于此值才计为一步。
 *         正常行走差值为 0.3～1.0g。
 */
#define PEAK_VALLEY_DIFF_G      0.25f

/** @brief  滤波后的加速度幅值 */
static float acc_mag_filtered = 0.0f;

/** @brief  上一次采样的加速度幅值（用于检测上升/下降沿） */
static float prev_acc_mag = 0.0f;

/** @brief  上一次检测到步伐的时间戳（毫秒） */
static uint32_t last_step_time_ms = 0;

/** @brief  当前累计步数 */
static uint32_t step_count = 0;

/** @brief  新步伐标志位，用于通知外部有新步伐产生 */
static bool new_step_flag = false;

/** @brief  移动平均滤波器窗口大小 */
#define FILTER_WINDOW  				3//原来是6

/** @brief  滤波器缓冲区，用于存储历史采样值 */
static float filter_buf[FILTER_WINDOW] = {0};

/** @brief  滤波器缓冲区索引，循环使用 */
static uint8_t filter_idx = 0;

extern uint32_t GetTickMs(void);

/* 长度 FILTER_WINDOW(=3) 的循环窗口滑动平均，用于平滑合加速度、抑制高频噪声。 */
static float MovingAverage(float input)
{
	filter_buf[filter_idx] = input;
	filter_idx = (filter_idx + 1) % FILTER_WINDOW;
	
	float sum = 0;
	for (int i = 0; i < FILTER_WINDOW; i++)
		sum += filter_buf[i];
	
	return sum / FILTER_WINDOW;
}

/**
  * @brief  清零步数、时间戳、滤波窗口与状态量（MPU6050 本身由 MPU6050_Init 初始化）。
  */
void Pedometer_Init(void)
{
	/* 硬件I2C1自动处理总线恢复，无需软件干预 */
	
	step_count = 0;
	new_step_flag = false;
	last_step_time_ms = 0;
	acc_mag_filtered = 0;
	prev_acc_mag = 0;
	
	for (int i = 0; i < FILTER_WINDOW; i++)
		filter_buf[i] = 0;
	filter_idx = 0;
}

/**
  * @brief  采样一次并更新计步状态机，建议按 50Hz 周期调用。
  * @note   处理链：读六轴 → 换算 g → 求合加速度幅值 mag；
  *         先做量程有效性检查(0.1~5g)与相邻尖峰检查(跳变>0.8g 视为 I2C 干扰丢弃)，
  *         再做滑动平均；随后用上升/下降沿记录谷值与峰值，同时满足
  *         峰值>1.08g、谷值>0.5g、峰谷差>0.25g、距上一步≥300ms 才计一步，
  *         并置位 new_step_flag 供界面查询。
  */
void Pedometer_Update(void)
{
	int16_t ax, ay, az, gx, gy, gz;
	MPU6050_GetData(&ax, &ay, &az, &gx, &gy, &gz);
	
	float fx = ax * ACCEL_SCALE_FACTOR;
	float fy = ay * ACCEL_SCALE_FACTOR;
	float fz = az * ACCEL_SCALE_FACTOR;
	
	float mag = sqrtf(fx*fx + fy*fy + fz*fz);
	
	/* 数据有效性检查：静止时加速度幅值约1g（重力加速度）
	   若幅值严重偏离正常范围，说明I2C读取出错，直接丢弃本次采样 */
	if (mag < 0.1f || mag > 5.0f)
		return;
	
	/* 尖峰过滤：相邻两次原始读数跳变超过0.8g则视为I2C尖峰干扰，丢弃
	   正常走路相邻采样(<1ms间隔)加速度变化远小于0.1g，只有I2C出错才会突变 */
	static float prev_raw_mag = 0;
	if (prev_raw_mag > 0.1f && ABSF(mag - prev_raw_mag) > 0.8f)
	{
		prev_raw_mag = mag;
		return;
	}
	prev_raw_mag = mag;
	
	acc_mag_filtered = MovingAverage(mag);
	
	static bool rising = false;
	static float valley_mag = 0.0f;
	
	if (acc_mag_filtered > prev_acc_mag)
	{
		if (!rising)
		{
			valley_mag = prev_acc_mag;
		}
		rising = true;
	}
	else if (rising && (acc_mag_filtered < prev_acc_mag))
	{
		float peak_mag = prev_acc_mag;
		if (peak_mag > PEAK_THRESHOLD_G && valley_mag > 0.5f && (peak_mag - valley_mag) > PEAK_VALLEY_DIFF_G)
		{
			uint32_t now_ms = GetTickMs();
			if ((now_ms - last_step_time_ms) >= MIN_STEP_INTERVAL_MS)
			{
				step_count++;
				last_step_time_ms = now_ms;
				new_step_flag = true;
			}
		}
		rising = false;
	}
	
	prev_acc_mag = acc_mag_filtered;
}

/* 返回当前累计步数。 */
uint32_t Pedometer_GetStepCount(void)
{
	return step_count;
}

/* 步数清零（如重新开始计步）。 */
void Pedometer_Reset(void)
{
	step_count = 0;
}

/* 步数手动减 1（下限 0），用于修正误计的一步。 */
void Pedometer_Decrease(void)
{
	if(step_count > 0)
		step_count--;
}

/* 读取并清除“产生新一步”标志：返回 true 表示自上次查询后检测到步伐。 */
bool Pedometer_HasNewStep(void)
{
	bool flag = new_step_flag;
	new_step_flag = false;
	return flag;
}
