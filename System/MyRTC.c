/**
  ******************************************************************************
  * @file    MyRTC.c
  * @brief   RTC 日历驱动（纯寄存器版，不使用 HAL RTC 库）。
  *
  * LSE 32.768kHz 经 128×256 分频得到 1Hz，24 小时制，时间/日期均为 BCD 编码。
  * 全局数组 MyRTC_Time[] 顺序固定为 [年,月,日,时,分,秒]，年为四位完整年份。
  * BKP0R 为备份域保持寄存器，可用作“是否已写入初始时间”的掉电标记。
  ******************************************************************************
  */
#include "MyRTC.h"
#include "stm32l4xx.h"                  // Device header

/* 日期时间数组：[0]年 [1]月 [2]日 [3]时 [4]分 [5]秒；下列初值仅在调用 MyRTC_SetTime() 时写入 RTC。 */
int  MyRTC_Time[] = {2026, 12, 4, 19, 55, 00};  // 初始时间

/**
  * @brief  开启备份域与 LSE，配置 RTC 时钟源、1Hz 分频和 24 小时制；
  *         并在备份寄存器无初始化标记时写入一次初始时间。
  * @warning main.c 在调用本函数前执行了 RTC->BKP0R = 0，导致每次上电/复位后
  *          下面的标记判断恒成立、时间被重置为编译初值；若希望复位后靠 VBAT
  *          继续走时，应去掉 main.c 中那句 BKP0R=0（保留 DBP 使能即可）。
  *          此处按要求只加注释，不修改代码。
  */
void MyRTC_Init(void)
{
    /* 1. 开启时钟和备份域访问 */
    RCC->APB1ENR1 |= RCC_APB1ENR1_PWREN;
    PWR->CR1 |= PWR_CR1_DBP;  // 开启备份域写访问

    /* 2. 开启 LSE 32.768kHz */
    RCC->BDCR |= RCC_BDCR_LSEON;
    while(!(RCC->BDCR & RCC_BDCR_LSERDY));  // 等待 LSE 起振

    /* 3. 选择 RTC 时钟源，使能 RTC */
    RCC->BDCR &= ~RCC_BDCR_RTCSEL;
    RCC->BDCR |= RCC_BDCR_RTCSEL_0;  // LSE 作为时钟源
    RCC->BDCR |= RCC_BDCR_RTCEN;     // 使能 RTC

    /* 4. 进入 RTC 配置模式 */
    RTC->WPR = 0xCA;
    RTC->WPR = 0x53;  // 解锁 RTC 写保护
    RTC->ISR |= RTC_ISR_INIT;
    while(!(RTC->ISR & RTC_ISR_INITF));  // 等待进入初始化模式

    /* 5. 设置分频：32768 / (127+1) / (255+1) = 1Hz */
    RTC->PRER = (127 << 16) | 255;
    RTC->CR &= ~RTC_CR_FMT;  // 24小时制

    /* 6. 退出配置模式 */
    RTC->ISR &= ~RTC_ISR_INIT;
    RTC->WPR = 0xFF;  // 加写保护

    /* 7. 判断是否第一次上电（用备份寄存器） */
    /* BKP0R 不等于魔数 0xA5A5 表示备份域首次初始化；但注意 main.c 每次启动会先清 0 BKP0R。 */
    if (!(RTC->BKP0R == 0xA5A5))
    {
        MyRTC_SetTime();
        RTC->BKP0R = 0xA5A5;  // 写入标记
    }
}

/**
  * @brief  把 MyRTC_Time[] 拼装成 BCD 写入 RTC_TR / RTC_DR。
  * @note   写入前按固定钥匙序列 0xCA、0x53 解除写保护并进入 INIT 模式，
  *         写完退出 INIT 并重新写保护；年份存放“实际年份-2000”的两位 BCD。
  */
/**
 * @brief  设置 RTC 时间（纯寄存器版）
 */
void MyRTC_SetTime(void)
{
    uint32_t time_reg, date_reg;

    /* 解锁并进入配置模式 */
    RTC->WPR = 0xCA;
    RTC->WPR = 0x53;
    RTC->ISR |= RTC_ISR_INIT;
    while(!(RTC->ISR & RTC_ISR_INITF));

    /* 时间寄存器（BCD 格式） */
    /* 时、分、秒各自拆成十位与个位 BCD，按 TR 位段（时 20/16、分 12/8、秒 4/0）拼装。 */
    time_reg = ((MyRTC_Time[3] / 10) << 20) | ((MyRTC_Time[3] % 10) << 16) |
               ((MyRTC_Time[4] / 10) << 12) | ((MyRTC_Time[4] % 10) << 8) |
               ((MyRTC_Time[5] / 10) << 4)  |  (MyRTC_Time[5] % 10);

    /* 日期寄存器（BCD 格式） */
    /* 年先减 2000 取两位，再与月、日按 DR 位段拼装。 */
    date_reg = (((MyRTC_Time[0] - 2000) / 10) << 20) | (((MyRTC_Time[0] - 2000) % 10) << 16) |
               ((MyRTC_Time[1] / 10) << 12) | ((MyRTC_Time[1] % 10) << 8) |
               ((MyRTC_Time[2] / 10) << 4)  |  (MyRTC_Time[2] % 10);

    RTC->TR = time_reg;
    RTC->DR = date_reg;

    /* 退出配置模式并加锁 */
    RTC->ISR &= ~RTC_ISR_INIT;
    RTC->WPR = 0xFF;
}

/**
  * @brief  读取 RTC 时间/日期并把 BCD 转成十进制填入 MyRTC_Time[]。
  * @note   连读两次且 TR、DR 均未变化才采用，避免秒翻转瞬间读到新旧拼接值。
  */
/**
 * @brief  读取 RTC 时间（纯寄存器版）
 */
void MyRTC_ReadTime(void)
{
    uint32_t tr, dr;

    /* 读取两次确保一致（防止寄存器更新中途读取） */
    do
    {
        tr = RTC->TR;
        dr = RTC->DR;
    } while (tr != RTC->TR || dr != RTC->DR);

    /* 解析时间（BCD 转十进制） */
    MyRTC_Time[3] = ((tr >> 20) & 0x03) * 10 + ((tr >> 16) & 0x0F);  // 时
    MyRTC_Time[4] = ((tr >> 12) & 0x0F) * 10 + ((tr >> 8) & 0x0F);   // 分
    MyRTC_Time[5] = ((tr >> 4) & 0x0F) * 10 + (tr & 0x0F);           // 秒

    /* 解析日期 */
    MyRTC_Time[0] = (((dr >> 20) & 0x0F) * 10 + ((dr >> 16) & 0x0F)) + 2000;  // 年
    MyRTC_Time[1] = ((dr >> 12) & 0x01) * 10 + ((dr >> 8) & 0x0F);             // 月
    MyRTC_Time[2] = ((dr >> 4) & 0x03) * 10 + (dr & 0x0F);                      // 日
}
