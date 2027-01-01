/**
  ******************************************************************************
  * @file    max30102.c
  * @brief   MAX30102 脉搏/血氧(PPG)传感器驱动。硬件 I2C2，8 位写地址 0xAE
  *          （即 7 位地址 0x57）；INT 接 PB12，本工程采用轮询方式读 FIFO，
  *          不依赖外部中断。FIFO 中 RED、IR 各 3 字节，为 18 位有效采样。
  *          底层发送/接收均带 3 次重试与 50ms 超时，模块未接时不会卡死任务。
  ******************************************************************************
  */
#include "max30102.h"
#include "i2c.h"
#include "gpio.h"

static uint8_t i2c_timeout = 50;   /* I2C 超时时间 50ms */

/* 内部函数：先向器件写入 1 字节寄存器地址，设置后续读操作的寄存器指针；成功返回 1。 */
/* 内部：设置寄存器指针 */
static uint8_t i2c_set_reg(uint8_t reg)
{
    uint8_t retry = 3;
    while(retry--)
    {
        if(HAL_I2C_Master_Transmit(&hi2c2, MAX30102_ADDR, &reg, 1, i2c_timeout) == HAL_OK)
            return 1;
        HAL_Delay(2);
    }
    return 0;
}

/**
  * @brief  写一个寄存器（寄存器地址 + 数据共 2 字节）。
  * @retval 1=成功，0=重试 3 次仍失败。
  */
/* 写寄存器 */
uint8_t max30102_Bus_Write(uint8_t Register_Address, uint8_t Word_Data)
{
    uint8_t buf[2] = {Register_Address, Word_Data};
    uint8_t retry = 3;
    while(retry--)
    {
        if(HAL_I2C_Master_Transmit(&hi2c2, MAX30102_ADDR, buf, 2, i2c_timeout) == HAL_OK)
            return 1;
        HAL_Delay(2);
    }
    return 0;
}

/**
  * @brief  读一个寄存器：先写寄存器指针，再读 1 字节。
  * @retval 读到的数据；通信失败返回 0（0 也可能是合法寄存器值，故关键场合用 ID 校验）。
  */
/* 读寄存器 */
uint8_t max30102_Bus_Read(uint8_t Register_Address)
{
    uint8_t data = 0;
    uint8_t retry = 3;
    while(retry--)
    {
        if(!i2c_set_reg(Register_Address)) continue;
        if(HAL_I2C_Master_Receive(&hi2c2, MAX30102_ADDR, &data, 1, i2c_timeout) == HAL_OK)
            return data;
        HAL_Delay(2);
    }
    return 0;
}

/**
  * @brief  从指定寄存器（通常为 FIFO_DATA=0x07）连续读 6 字节。
  * @param  Data 至少 6 字节缓冲区；成功时被填充。
  * @retval 1=成功，0=失败。
  */
/* 读 FIFO 6 字节 */
uint8_t max30102_FIFO_ReadBytes(uint8_t Register_Address, uint8_t* Data)
{
    uint8_t retry = 3;
    while(retry--)
    {
        if(!i2c_set_reg(Register_Address)) { HAL_Delay(2); continue; }
        if(HAL_I2C_Master_Receive(&hi2c2, MAX30102_ADDR, Data, 6, i2c_timeout) == HAL_OK)
            return 1;
        HAL_Delay(2);
    }
    return 0;
}

/* 直接读取 INT 引脚电平（PB12，低有效）；轮询方案下一般未使用。 */
/* 读 INT 引脚 */
uint8_t max30102_Read_INT(void)
{
    return HAL_GPIO_ReadPin(MAX30102_INT_PORT, MAX30102_INT_PIN);
}

/* 清空 FIFO：写回写指针、溢出计数器、读指针为 0，丢弃残留样本。 */
/* 清空 FIFO */
void max30102_flush_fifo(void)
{
    max30102_Bus_Write(REG_FIFO_WR_PTR, 0x00);
    max30102_Bus_Write(REG_OVF_COUNTER, 0x00);
    max30102_Bus_Write(REG_FIFO_RD_PTR, 0x00);
}

/**
  * @brief  初始化 INT 引脚、复位器件、校验 PART_ID(0xFF 应为 0x15)，并配置
  *         中断、FIFO、SpO2 模式、采样参数与 LED 电流。
  * @retval 1=初始化成功；0=ID 不符（接线/地址/器件异常）。
  */
/* 初始化 */
uint8_t max30102_init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    __HAL_RCC_GPIOB_CLK_ENABLE();
    GPIO_InitStruct.Pin = MAX30102_INT_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(MAX30102_INT_PORT, &GPIO_InitStruct);

    max30102_reset();
    HAL_Delay(10);

    uint8_t device_id = max30102_Bus_Read(0xFF);
    if(device_id != 0x15) {
        return 0;
    }

    /* 只使能 PPG_RDY 中断（每个样本就绪即触发），关闭 FIFO_A_FULL */
    /* 仅使能 PPG_RDY（bit6）样本就绪中断，关闭 FIFO_A_FULL；轮询读取时该配置影响不大。 */
    max30102_Bus_Write(REG_INTR_ENABLE_1, 0x40);
    max30102_Bus_Write(REG_INTR_ENABLE_2, 0x00);

    max30102_Bus_Write(REG_FIFO_WR_PTR, 0x00);
    max30102_Bus_Write(REG_OVF_COUNTER, 0x00);
    max30102_Bus_Write(REG_FIFO_RD_PTR, 0x00);

    /* FIFO 配置：SMP_AVE=1(无平均), FIFO_A_FULL=0, ROLLOVER_EN=0 */
    /* FIFO 配置=0x00：不做样本平均、禁止地址回绕(ROLLOVER_EN=0)、几乎满阈值取默认。 */
    max30102_Bus_Write(REG_FIFO_CONFIG, 0x00);

    /* SpO2 模式，100 Hz, 411 us pulse width, ADC range 32768 nA */
    /* 模式控制=0x03：SpO2 模式，同时采集 RED(红光) 与 IR(红外) 两路。 */
    max30102_Bus_Write(REG_MODE_CONFIG, 0x03);
    /* SpO2 参数=0xA7：ADC 量程档 4096nA、采样率 100Hz、脉宽 411μs 对应 18 位分辨率。 */
    max30102_Bus_Write(REG_SPO2_CONFIG, 0xA7);

    /* LED 电流加大到 0x7F (25.4 mA)，信号更强更稳定 */
    /* LED 电流：0x7F=127，按约 0.2mA/LSB 约 25.4mA；RED/IR/导引电流一致加大以增强信号。 */
    max30102_Bus_Write(REG_LED1_PA, 0x7F);
    max30102_Bus_Write(REG_LED2_PA, 0x7F);
    max30102_Bus_Write(REG_PILOT_PA, 0x7F);

    HAL_Delay(50);
    max30102_flush_fifo();   /* 清掉初始化期间的杂数据 */
    return 1;
}

/* 软复位：向 MODE_CONFIG 写 RESET 位(0x40)，复位后需等待约 10ms。 */
void max30102_reset(void)
{
    max30102_Bus_Write(REG_MODE_CONFIG, 0x40);
}

/* 兼容官方例程命名的写寄存器封装，内部转调 max30102_Bus_Write。 */
void maxim_max30102_write_reg(uint8_t uch_addr, uint8_t uch_data)
{
    max30102_Bus_Write(uch_addr, uch_data);
}

/* 兼容官方例程命名的读寄存器封装，结果经指针 puch_data 返回。 */
void maxim_max30102_read_reg(uint8_t uch_addr, uint8_t *puch_data)
{
    *puch_data = max30102_Bus_Read(uch_addr);
}

/**
  * @brief  轮询读取一个 FIFO 样本（RED + IR），不使用 INT 引脚。
  * @param  pun_red_led 红光通道 18 位原始值输出
  * @param  pun_ir_led  红外通道 18 位原始值输出（心率/血氧算法使用）
  * @retval 1=成功；0=通信失败且两输出被置 0。
  */
/* 读取一个 FIFO 样本（RED + IR），不依赖 INT 引脚，直接轮询 */
uint8_t maxim_max30102_read_fifo(uint32_t *pun_red_led, uint32_t *pun_ir_led)
{
    uint32_t un_temp;
    uint8_t ach_i2c_data[6];
    uint8_t retry = 3;

    while(retry--)
    {
        if(!i2c_set_reg(REG_FIFO_DATA)) { HAL_Delay(2); continue; }
        if(HAL_I2C_Master_Receive(&hi2c2, MAX30102_ADDR, ach_i2c_data, 6, i2c_timeout) == HAL_OK)
            goto parse_data;
        HAL_Delay(2);
    }

    *pun_red_led = 0;
    *pun_ir_led  = 0;
    return 0;

parse_data:
    un_temp = (uint32_t)ach_i2c_data[0] << 16;
    *pun_red_led = un_temp;
    un_temp = (uint32_t)ach_i2c_data[1] << 8;
    *pun_red_led += un_temp;
    *pun_red_led += ach_i2c_data[2];

    un_temp = (uint32_t)ach_i2c_data[3] << 16;
    *pun_ir_led = un_temp;
    un_temp = (uint32_t)ach_i2c_data[4] << 8;
    *pun_ir_led += un_temp;
    *pun_ir_led += ach_i2c_data[5];

    *pun_red_led &= 0x03FFFF;
    *pun_ir_led  &= 0x03FFFF;

    return 1;
}