#include "Sitting.h"
#include "stm32l4xx.h"
#include "MPU6050.h"
#include "MPU6050_Reg.h"
#include "OLED.h"
#include "OLED_Data.h"
#include "Key.h"
#include "max30102.h"

/* ============================================================
 * 久坐提醒模块实现（纯软件轮询方案，无需MPU6050 INT引脚）
 *
 * 工作原理：
 *   1. 主循环定时调用 Sitting_Poll() 读取 MPU6050 加速度数据
 *   2. 通过「幅值偏差 + 相邻差值」双重判定大幅度活动
 *      - 幅值判定：合加速度偏离1g超过0.4g，判定静止/剧烈运动
 *      - 差值判定：相邻两次采样幅值差>0.3g，过滤打字等小幅抖动
 *   3. 连续N次检测到运动才确认活动，清零久坐计时器
 *   4. Sitting_Tick() 在 TIM2 1ms 中断内累加计时
 *   5. 达到设定时长(30/40分钟)后置 alert_flag，主循环弹出弹窗
 *
 * 量程换算：MPU6050 配置 ±16g，1g = 2048 LSB
 * ============================================================ */

/* ---------- 可调参数 ---------- */

/* 传感器采样间隔(ms)
 * 100ms：平衡响应速度与功耗，10次/秒 */
#define POLL_INTERVAL_MS     100

/* === 平方和判定法（与佩戴角度无关）===
 * 静止时 ax?+ay?+az? ≈ 2048? = 4194304，无论手表怎么倾斜
 * 0.77g? = 2500000，1.20g? = 6000000
 * 超出此范围 → 有大幅度运动 */
#define MAG_SQ_1G           4194304UL  /* 1g 平方和 = 2048? */
#define MAG_SQ_LOW          2500000UL  /* 约 0.77g?，低于此判定运动 */
#define MAG_SQ_HIGH         6000000UL  /* 约 1.20g?，高于此判定运动 */

/* 差值判定阈值：相邻两次平方和差值
 * 打字约 0.05g 变化 → 差值 ~430000，不触发
 * 走路约 0.3g 变化 → 差值 ~2900000，触发 */
#define DIFF_SQ_THRESHOLD   1500000UL

/* 连续运动检测计数阈值（防抖）
 * 连续3次=300ms稳定运动才生效 */
#define MOTION_DEBOUNCE      3

/* ---------- 内部状态变量 ---------- */

static volatile uint8_t  motion_flag     = 0;    /* 运动检测标志(软件置位) */
static volatile uint32_t sit_counter_ms  = 0;    /* 久坐计时器(毫秒) */
static volatile uint8_t  alert_flag      = 0;    /* 久坐提醒标志 */
static uint8_t           duration_min    = SITTING_DURATION_30_MIN;
static uint32_t          duration_ms     = 30UL * 60UL * 1000UL;
static uint8_t           sitting_inited  = 0;

/* STOP1 休眠时间补偿 */
static uint32_t          stop_enter_sec  = 0;    /* 进入STOP1时的RTC秒数 */
static uint8_t           stop_active     = 0;    /* STOP1 激活标志 */

/* 轮询缓存变量 */
static uint32_t          last_poll_tick  = 0;
static int32_t           prev_mag_sq     = 0;    /* 上一次加速度平方和 */
static uint8_t           motion_count    = 0;    /* 连续运动计数 */
static uint8_t           first_sample    = 1;    /* 首次采样标志 */

/* 外部全局变量 */
extern volatile uint32_t g_tick_ms;
extern uint8_t KeyNum;

/* ============================================================
 * 初始化函数
 * ============================================================ */
void Sitting_Init(void)
{
    /* 无需配置EXTI(未接INT引脚)
     * MPU6050硬件初始化已在MPU6050_Init完成，此处仅复位状态 */

    motion_flag    = 0;
    sit_counter_ms = 0;
    alert_flag     = 0;
    last_poll_tick = 0;
    prev_mag_sq    = 0;
    motion_count   = 0;
    first_sample   = 1;
    stop_active    = 0;
    sitting_inited = 1;
}

/* ============================================================
 * 后台计时回调，TIM2 1ms中断调用
 * ============================================================ */
void Sitting_Tick(void)
{
    if(!sitting_inited) return;

    /* 检测到运动 → 清空计时器、清除提醒 */
    if(motion_flag)
    {
        motion_flag    = 0;
        sit_counter_ms = 0;
        alert_flag     = 0;
        return;
    }

    /* 无运动且未触发提醒 → 计时自增 */
    if(alert_flag == 0)
    {
        sit_counter_ms++;
        if(sit_counter_ms >= duration_ms)
        {
            alert_flag = 1;
        }
    }
}

/* ============================================================
 * 主循环轮询函数：软件运动检测
 * 使用「平方和幅值 + 相邻差值」双重过滤
 * 平方和与佩戴角度无关，静止时恒接近1g?，可靠区分运动
 * ============================================================ */
void Sitting_Poll(void)
{
    if(!sitting_inited) return;

    /* 采样间隔控制 */
    if(g_tick_ms - last_poll_tick < POLL_INTERVAL_MS) return;
    last_poll_tick = g_tick_ms;

    int16_t ax, ay, az, gx, gy, gz;
    MPU6050_GetData(&ax, &ay, &az, &gx, &gy, &gz);

    /* 计算加速度平方和 ax?+ay?+az?（int32_t 足够，最大约 50M） */
    int32_t mag_sq = (int32_t)ax * ax + (int32_t)ay * ay + (int32_t)az * az;

    /* 首次采样：仅保存基准值，不做判断 */
    if(first_sample)
    {
        prev_mag_sq  = mag_sq;
        first_sample = 0;
        return;
    }

    /* === 判断1：平方和幅值检测 ===
     * 静止时 mag_sq ≈ 4194304(1g?)，无论手表什么角度
     * 大幅运动时偏离此范围 */
    uint8_t mag_deviate = (mag_sq > MAG_SQ_HIGH) || (mag_sq < MAG_SQ_LOW);

    /* === 判断2：相邻差值检测 ===
     * 两次采样平方和差值，反映瞬时变化幅度
     * 打字高频小幅差值小，走路/甩手差值大 */
    int32_t diff = mag_sq - prev_mag_sq;
    if(diff < 0) diff = -diff;
    uint8_t big_change = (diff > DIFF_SQ_THRESHOLD);

    prev_mag_sq = mag_sq;

    /* 任意一条判定成立即判定存在活动 */
    if(mag_deviate || big_change)
    {
        motion_count++;
        if(motion_count >= MOTION_DEBOUNCE)
        {
            motion_flag   = 1;   /* 置标志，Sitting_Tick会清零计时 */
            motion_count  = 0;
        }
    }
    else
    {
        /* 渐进递减防抖：单次微小动作不清零，持续静止才回落计数 */
        if(motion_count > 0) motion_count--;
    }
}

/* ============================================================
 * STOP1 休眠时间补偿（RTC 在 STOP1 下持续运行）
 * ============================================================ */

/* 直接读 RTC_TR 寄存器算秒数，不用 MyRTC_ReadTime 的 do-while（避免唤醒后卡死） */
static uint32_t Sitting_GetRTCSeconds(void)
{
    uint32_t tr = RTC->TR;
    uint32_t h = ((tr >> 20) & 0x03) * 10U + ((tr >> 16) & 0x0FU);
    uint32_t m = ((tr >> 12) & 0x0FU) * 10U + ((tr >> 8) & 0x0FU);
    uint32_t s = ((tr >> 4) & 0x0FU) * 10U + (tr & 0x0FU);
    return h * 3600U + m * 60U + s;
}

/* 进入 STOP1 前调用：记录 RTC + MPU6050 休眠 */
void Sitting_OnEnterStop(void)
{
    if(!sitting_inited) return;
    stop_enter_sec = Sitting_GetRTCSeconds();
    stop_active = 1;

    /* MPU6050 进入睡眠模式，寄存器配置保留 */
    MPU6050_WriteReg(MPU6050_PWR_MGMT_1, 0x40);

    /* MAX30102 进入复位停机（采样+LED全停，~0.7μA），进HR界面时 init 会重新配置 */
    max30102_Bus_Write(REG_MODE_CONFIG, 0x80);
}

/* STOP1 唤醒后调用：RTC 补偿 + MPU6050 唤醒 */
void Sitting_OnExitStop(void)
{
    if(!sitting_inited || !stop_active) return;
    stop_active = 0;

    /* 唤醒 MPU6050（恢复原配置 0x01=时钟X轴陀螺） */
    MPU6050_WriteReg(MPU6050_PWR_MGMT_1, 0x01);
    HAL_Delay(20);  /* 等待 MPU6050 内部稳定 */

    uint32_t exit_sec = Sitting_GetRTCSeconds();

    /* 计算经过秒数（处理跨午夜） */
    uint32_t elapsed_sec;
    if(exit_sec >= stop_enter_sec)
        elapsed_sec = exit_sec - stop_enter_sec;
    else
        elapsed_sec = 86400U - stop_enter_sec + exit_sec;

    /* 补偿到计时器 */
    if(alert_flag == 0)
    {
        sit_counter_ms += elapsed_sec * 1000U;
        if(sit_counter_ms >= duration_ms)
            alert_flag = 1;
    }

    /* 重置采样状态，唤醒后立即重新采样 */
    last_poll_tick = 0;
    first_sample   = 1;
    motion_count   = 0;
}

/* ============================================================
 * 状态查询接口
 * ============================================================ */
SittingState_t Sitting_GetState(void)
{
    return alert_flag ? SITTING_STATE_ALERT : SITTING_STATE_TIMING;
}

uint32_t Sitting_GetElapsedSeconds(void)
{
    return sit_counter_ms / 1000;
}

uint8_t Sitting_GetDuration(void)
{
    return duration_min;
}

void Sitting_SetDuration(uint8_t minutes)
{
    if(minutes == SITTING_DURATION_40_MIN)
    {
        duration_min = SITTING_DURATION_40_MIN;
        duration_ms  = 40UL * 60UL * 1000UL;
    }
    else
    {
        duration_min = SITTING_DURATION_30_MIN;
        duration_ms  = 30UL * 60UL * 1000UL;
    }
    sit_counter_ms = 0;
    alert_flag     = 0;
}

void Sitting_ClearAlert(void)
{
    alert_flag     = 0;
    sit_counter_ms = 0;
}

/* ============================================================
 * OLED久坐提醒弹窗界面
 * ============================================================ */
int Sitting_ShowAlertPopup(void)
{
    OLED_Clear();

    /* 居中显示久坐图标32x32 */
    OLED_ShowImage(48, 0, 32, 32, Sitting);

    /* 英文提示文字，规避汉字字库乱码 */
    OLED_ShowString(30, 36, "SEDENTARY REMIND", OLED_8X16);
    OLED_ShowString(22, 52, "PLEASE MOVE AROUND", OLED_8X16);

    OLED_Update();

    /* 等待用户活动或按键退出 */
    while(1)
    {
        /* 轮询运动检测，自动退出弹窗 */
        Sitting_Poll();
        if(motion_flag)
        {
            motion_flag    = 0;
            sit_counter_ms = 0;
            alert_flag     = 0;
            OLED_Clear();
            OLED_Update();
            return 0;
        }

        /* K3按键手动退出 */
        uint8_t key = Key_GetNum();
        if(key == 3)
        {
            sit_counter_ms = 0;
            alert_flag     = 0;
            OLED_Clear();
            OLED_Update();
            return 0;
        }

        HAL_Delay(10);
    }
}

/* ============================================================
 * 久坐提醒设置查看页面（菜单入口）
 * ============================================================ */
static uint8_t sitting_menu_flag = 1;

int Sedentary(void)
{
    OLED_Clear();
    OLED_Update();

    while(1)
    {
        KeyNum = Key_GetNum();
        uint8_t sitting_menu_temp = 0;

        if(KeyNum == 1)
        {
            sitting_menu_flag--;
            if(sitting_menu_flag <= 0) sitting_menu_flag = 3;
        }
        else if(KeyNum == 2)
        {
            sitting_menu_flag++;
            if(sitting_menu_flag >= 4) sitting_menu_flag = 1;
        }
        else if(KeyNum == 3)
        {
            sitting_menu_temp = sitting_menu_flag;
        }

        if(sitting_menu_temp == 1)
        {
            OLED_Clear();
            OLED_Update();
            return 0;
        }
        else if(sitting_menu_temp == 2)
        {
            Sitting_SetDuration(SITTING_DURATION_30_MIN);
        }
        else if(sitting_menu_temp == 3)
        {
            Sitting_SetDuration(SITTING_DURATION_40_MIN);
        }

        /* --- 绘制界面 --- */
        OLED_Clear();
        OLED_ShowImage(0, 0, 16, 16, Return);
        OLED_ShowString(20, 0, "SEDENTARY SET", OLED_8X16);

        if(sitting_menu_flag == 1)
        {
            /* 状态查看界面 */
            OLED_ShowImage(48, 18, 32, 32, Sitting);

            uint32_t elapsed_sec = Sitting_GetElapsedSeconds();
            uint16_t show_min = elapsed_sec / 60;
            uint16_t show_sec = elapsed_sec % 60;

            if(Sitting_GetState() == SITTING_STATE_ALERT)
            {
                OLED_ShowString(40, 52, "ALERT NOW!", OLED_6X8);
            }
            else
            {
                OLED_Printf(32, 52, OLED_6X8, "%02d:%02d/%dmin",
                            show_min, show_sec, Sitting_GetDuration());
            }
            OLED_ReverseArea(0, 0, 16, 16);
        }
        else if(sitting_menu_flag == 2 || sitting_menu_flag == 3)
        {
            /* 时长选择界面 */
            OLED_ShowString(24, 20, "SET TIME LIMIT", OLED_8X16);
            OLED_ShowString(16, 40, "30 MIN", OLED_8X16);
            OLED_ShowString(80, 40, "40 MIN", OLED_8X16);

            if(sitting_menu_flag == 2)
                OLED_ReverseArea(16, 40, 48, 16);
            else
                OLED_ReverseArea(80, 40, 48, 16);

            if(Sitting_GetDuration() == SITTING_DURATION_30_MIN)
                OLED_ShowString(16, 56, "*", OLED_6X8);
            else
                OLED_ShowString(80, 56, "*", OLED_6X8);
        }

        OLED_Update();

        /* 轮询运动检测 */
        Sitting_Poll();

        /* 触发提醒则弹出弹窗 */
        if(Sitting_GetState() == SITTING_STATE_ALERT)
        {
            Sitting_ShowAlertPopup();
        }

        HAL_Delay(20);
    }
}
