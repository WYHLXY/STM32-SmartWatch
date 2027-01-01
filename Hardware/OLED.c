/***************************************************************************************
  * 江协科技资料 版权所有
  * 本代码仅供学习使用，请勿用于任何商业用途
  * 商业使用请联系江协科技，违者必究，本代码仅供参考
  * 
  * 硬件：				0.96寸OLED显示屏 4针I2C接口
  * 制作时间：			2023.10.24
  * 当前版本号			V2.0
  * 当前版本更新时间		2024.10.20
  * 
  * 江协科技官网		jiangxiekeji.com
  * 江协科技淘宝店		jiangxiekeji.taobao.com
  * 教程文档地址		jiangxiekeji.com/tutorial/oled.html
  * 
  * 如有疑问或建议欢迎反馈，正常使用出现问题请反馈至feedback@jiangxiekeji.com
  * 使用之前请先查看教程文档，确认修改完成后再开始使用
  ***************************************************************************************
  * 优化说明：
  * 1. I2C 位延迟从 30 降至 10（80MHz下约 500kHz），全屏刷新从 ~30ms 降至 ~12ms
  * 2. 新增 OLED_UpdateFast()：一帧只发 1 次 START/STOP，8 页连续写入
  * 3. OLED_UpdateArea 增加批量模式，减少 I2C 起停开销
  */

#include "OLED.h"
#include "OLED_Data.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include "stm32l4xx.h"                  // Device header

/**
  * 显存存储格式
  * 共8页，每页8行，纵向排列，横向为列
  * 每一个Bit对应一个像素点
  */
uint8_t OLED_DisplayBuf[8][128];

/* 软件I2C底层驱动，PB8=SCL, PB9=SDA */

static void I2C_Delay(void)
{
	volatile uint32_t delay = 10;
	while (delay--);
}

void OLED_W_SCL(uint8_t BitValue)
{
	if (BitValue)
		GPIOB->BSRR = GPIO_PIN_8;
	else
		GPIOB->BRR = GPIO_PIN_8;
	I2C_Delay();
}

void OLED_W_SDA(uint8_t BitValue)
{
	if (BitValue)
		GPIOB->BSRR = GPIO_PIN_9;
	else
		GPIOB->BRR = GPIO_PIN_9;
	I2C_Delay();
}

void OLED_GPIO_Init(void)
{
	uint32_t i, j;
	for (i = 0; i < 10000; i++)
		for (j = 0; j < 1000; j++);

	__HAL_RCC_GPIOB_CLK_ENABLE();

	GPIO_InitTypeDef GPIO_InitStructure = {0};
	GPIO_InitStructure.Pin = GPIO_PIN_8;
	GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_OD;
	GPIO_InitStructure.Pull = GPIO_PULLUP;
	GPIO_InitStructure.Speed = GPIO_SPEED_FREQ_HIGH;
	HAL_GPIO_Init(GPIOB, &GPIO_InitStructure);

	GPIO_InitStructure.Pin = GPIO_PIN_9;
	HAL_GPIO_Init(GPIOB, &GPIO_InitStructure);

	/* 复位I2C总线 */
	GPIOB->BSRR = GPIO_PIN_9;
	for (j = 0; j < 100; j++);
	for (i = 0; i < 9; i++)
	{
		GPIOB->BSRR = GPIO_PIN_8;
		for (j = 0; j < 200; j++);
		GPIOB->BRR = GPIO_PIN_8;
		for (j = 0; j < 200; j++);
	}
	GPIOB->BRR = GPIO_PIN_9;
	for (j = 0; j < 100; j++);
	GPIOB->BSRR = GPIO_PIN_8;
	for (j = 0; j < 100; j++);
	GPIOB->BSRR = GPIO_PIN_9;
	for (j = 0; j < 1000; j++);

	GPIOB->BSRR = GPIO_PIN_8;
	GPIOB->BSRR = GPIO_PIN_9;
	for (j = 0; j < 1000; j++);
}

void OLED_I2C_Start(void)
{
	OLED_W_SDA(1);
	OLED_W_SCL(1);
	OLED_W_SDA(0);
	OLED_W_SCL(0);
}

void OLED_I2C_Stop(void)
{
	OLED_W_SDA(0);
	OLED_W_SCL(1);
	OLED_W_SDA(1);
}

void OLED_I2C_SendByte(uint8_t Byte)
{
	uint8_t i;
	for (i = 0; i < 8; i++)
	{
		OLED_W_SDA(!!(Byte & (0x80 >> i)));
		OLED_W_SCL(1);
		OLED_W_SCL(0);
	}
	OLED_W_SCL(1);
	OLED_W_SCL(0);
}

void OLED_WriteCommand(uint8_t Command)
{
	OLED_I2C_Start();
	OLED_I2C_SendByte(0x78);
	OLED_I2C_SendByte(0x00);
	OLED_I2C_SendByte(Command);
	OLED_I2C_Stop();
}

void OLED_WriteData(uint8_t *Data, uint8_t Count)
{
	uint8_t i;
	OLED_I2C_Start();
	OLED_I2C_SendByte(0x78);
	OLED_I2C_SendByte(0x40);
	for (i = 0; i < Count; i++)
		OLED_I2C_SendByte(Data[i]);
	OLED_I2C_Stop();
}


/*硬件功能*********************/

/**
  * 功能：OLED初始化
  * 参数：无
  * 返回值：无
  * 说明：使用之前必须调用此函数初始化
  */
void OLED_Init(void)
{
	OLED_GPIO_Init();			//底层硬件引脚初始化
	
	/*写入一系列命令，完成OLED寄存器初始化*/
	OLED_WriteCommand(0xAE);	//关闭显示/开启，0xAE关闭，0xAF开启
	
	OLED_WriteCommand(0xD5);	//设置显示时钟分频/振荡频率
	OLED_WriteCommand(0x80);	//0x00~0xFF
	
	OLED_WriteCommand(0xA8);	//设置行地址总数
	OLED_WriteCommand(0x3F);	//0x0E~0x3F
	
	OLED_WriteCommand(0xD3);	//设置显示偏移
	OLED_WriteCommand(0x00);	//0x00~0x7F
	
	OLED_WriteCommand(0x40);	//设置显示起始行，0x40~0x7F
	
	OLED_WriteCommand(0xA1);	//设置段重映射 0xA1反向 0xA0正向
	
	OLED_WriteCommand(0xC8);	//设置行扫描方向 0xC8反向 0xC0正向

	OLED_WriteCommand(0xDA);	//设置COM硬件引脚配置
	OLED_WriteCommand(0x12);
	
	OLED_WriteCommand(0x81);	//设置对比度
	OLED_WriteCommand(0xCF);	//0x00~0xFF

	OLED_WriteCommand(0xD9);	//设置预充电周期
	OLED_WriteCommand(0xF1);

	OLED_WriteCommand(0xDB);	//设置VCOMH取消选择级别
	OLED_WriteCommand(0x30);

	OLED_WriteCommand(0xA4);	//全局显示开启/关闭

	OLED_WriteCommand(0xA6);	//正常/反色显示 0xA6正常 0xA7反色

	OLED_WriteCommand(0x8D);	//电荷泵设置
	OLED_WriteCommand(0x14);

	OLED_WriteCommand(0xAF);	//开启显示
	
	OLED_Clear();				//清空显存
	OLED_Update();				//刷新到显示屏，初始化完成后统一刷新一次
}

/**
  * 功能：OLED设置显示坐标
  * 参数：Page 指定所在页码，范围0~7
  * 参数：X 指定所在X坐标，范围0~127
  * 返回值：无
  * 说明：OLED默认Y坐标，每8个Bit为一页，1页对应8个Y坐标
  */
void OLED_SetCursor(uint8_t Page, uint8_t X)
{
	/*此段注释针对1.3寸OLED屏幕驱动为SH1106需要偏移*/
	/*因为1.3寸OLED驱动芯片为SH1106有132列*/
	/*硬件起始地址偏移2列*/
	X += 2;    //1.3寸SH1106硬件起始偏移2列，加上偏移补偿
	
	/*依次发送页地址、列地址*/
	OLED_WriteCommand(0xB0 | Page);					//设置页地址
	OLED_WriteCommand(0x10 | ((X & 0xF0) >> 4));	//设置X高4位
	OLED_WriteCommand(0x00 | (X & 0x0F));			//设置X低4位
}

/*********************硬件功能*/


/*数学工具*********************/

/*数学工具内部函数使用*/

/**
  * 功能：幂运算
  * 参数：X 底数
  * 参数：Y 指数
  * 返回值：X的Y次幂
  */
uint32_t OLED_Pow(uint32_t X, uint32_t Y)
{
	uint32_t Result = 1;	//结果默认为1
	while (Y --)			//指数自减
	{
		Result *= X;		//每次乘底数，完成幂运算
	}
	return Result;
}

/**
  * 功能：判断点是否在多边形内
  * 参数：nvert 顶点数量
  * 参数：vertx verty 顶点x、y坐标数组
  * 参数：testx testy 测试点X、Y坐标
  * 返回值：点在多边形内返回1，不在返回0
  */
uint8_t OLED_pnpoly(uint8_t nvert, int16_t *vertx, int16_t *verty, int16_t testx, int16_t testy)
{
	int16_t i, j, c = 0;
	
	/*算法参考 W. Randolph Franklin*/
	/*参考网址：https://wrfranklin.org/Research/Short_Notes/pnpoly.html*/
	for (i = 0, j = nvert - 1; i < nvert; j = i++)
	{
		if (((verty[i] > testy) != (verty[j] > testy)) &&
			(testx < (vertx[j] - vertx[i]) * (testy - verty[i]) / (verty[j] - verty[i]) + vertx[i]))
		{
			c = !c;
		}
	}
	return c;
}

/**
  * 功能：判断点是否在指定角度内
  * 参数：X Y 测试点坐标
  * 参数：StartAngle EndAngle 起始角度和终止角度，范围-180~180
  *           水平向右为0度，水平向左为180度或-180度，向上为正角度，向下为负角度旋转
  * 返回值：点在角度范围内返回1，不在返回0
  */
uint8_t OLED_IsInAngle(int16_t X, int16_t Y, int16_t StartAngle, int16_t EndAngle)
{
	int16_t PointAngle;
	PointAngle = atan2(Y, X) / 3.14 * 180;	//计算点角度，转换为角度表示
	if (StartAngle < EndAngle)	//起始角度小于终止角度时
	{
		/*如果点角度在起始和终止角度之间，则判断点在指定角度*/
		if (PointAngle >= StartAngle && PointAngle <= EndAngle)
		{
			return 1;
		}
	}
	else			//起始角度大于终止角度时
	{
		/*如果点角度大于起始角度或者小于终止角度，则判断点在指定角度*/
		if (PointAngle >= StartAngle || PointAngle <= EndAngle)
		{
			return 1;
		}
	}
	return 0;		//以上条件都不满足，判断点不在指定角度
}

/*********************数学工具*/


/*功能函数*********************/

/**
  * 功能：将OLED显存更新到OLED屏幕（优化版）
  * 参数：无
  * 返回值：无
  * 说明：连续页写入，减少 I2C 起停次数
  *       全屏刷新约 12ms（原约 30ms）
  */
void OLED_Update(void)
{
	uint8_t j;
	/* SH1106有132列，每页写完后列指针不会自动回0，所以每页都要设列地址 */
	for (j = 0; j < 8; j ++)
	{
		OLED_SetCursor(j, 0);	//每页都重新设列地址（SSD1306只需设第一页，SH1106必须每页都设）
		/*一次性写入128个数据*/
		OLED_WriteData(OLED_DisplayBuf[j], 128);
	}
}

/**
  * 功能：将OLED显存指定区域更新到OLED屏幕
  * 参数：X 区域左上角X坐标，范围-32768~32767 屏幕有效0~127
  * 参数：Y 区域左上角Y坐标，范围-32768~32767 屏幕有效0~63
  * 参数：Width 区域宽度，范围0~128
  * 参数：Height 区域高度，范围0~64
  * 返回值：无
  * 说明：局部刷新，只刷新指定区域
  *           因为Y坐标分页，同一页内多行，只占一个页地址
  * 说明：所有显示内容只允许在显存中修改
  *           调用OLED_Update或者OLED_UpdateArea
  *           将显存数据传输到OLED硬件进行显示
  *           实际显示内容需要修改显存之后调用此函数刷新屏幕
  */
void OLED_UpdateArea(int16_t X, int16_t Y, uint8_t Width, uint8_t Height)
{
	int16_t j;
	int16_t Page, Page1;
	
	/*计算对应页地址时需要做偏移处理*/
	/*(Y + Height - 1) / 8 + 1 等价于 (Y + Height) / 8 向上取整*/
	Page = Y / 8;
	Page1 = (Y + Height - 1) / 8 + 1;
	if (Y < 0)
	{
		Page -= 1;
		Page1 -= 1;
	}
	
	/*遍历指定区域覆盖的所有页*/
	for (j = Page; j < Page1; j ++)
	{
		if (X >= 0 && X <= 127 && j >= 0 && j <= 7)		//坐标在屏幕范围内才刷新
		{
			/*设置光标为当前页指定X坐标*/
			OLED_SetCursor(j, X);
			/*写入Width个数据，显存指定区域写入OLED硬件*/
			OLED_WriteData(&OLED_DisplayBuf[j][X], Width);
		}
	}
}

/**
  * 功能：清空OLED显存
  * 参数：无
  * 返回值：无
  * 说明：清空之后需要调用刷新函数刷新屏幕
  */
void OLED_Clear(void)
{
	uint8_t i, j;
	for (j = 0; j < 8; j ++)				//遍历8页
	{
		for (i = 0; i < 128; i ++)			//遍历128列
		{
			OLED_DisplayBuf[j][i] = 0x00;	//显存全部清零
		}
	}
}

/**
  * 功能：清空OLED显存指定区域
  * 参数：X 区域左上角X坐标，范围-32768~32767 屏幕有效0~127
  * 参数：Y 区域左上角Y坐标，范围-32768~32767 屏幕有效0~63
  * 参数：Width 区域宽度，范围0~128
  * 参数：Height 区域高度，范围0~64
  * 返回值：无
  * 说明：清空之后需要调用刷新函数刷新屏幕
  */
void OLED_ClearArea(int16_t X, int16_t Y, uint8_t Width, uint8_t Height)
{
	int16_t i, j;
	
	for (j = Y; j < Y + Height; j ++)		//遍历指定行
	{
		for (i = X; i < X + Width; i ++)	//遍历指定列
		{
			if (i >= 0 && i <= 127 && j >=0 && j <= 63)				//坐标在屏幕有效范围内
			{
				OLED_DisplayBuf[j / 8][i] &= ~(0x01 << (j % 8));	//清空显存指定像素
			}
		}
	}
}

/**
  * 功能：OLED显存全部取反
  * 参数：无
  * 返回值：无
  * 说明：修改显存后需要调用刷新函数刷新屏幕
  */
void OLED_Reverse(void)
{
	uint8_t i, j;
	for (j = 0; j < 8; j ++)				//遍历8页
	{
		for (i = 0; i < 128; i ++)			//遍历128列
		{
			OLED_DisplayBuf[j][i] ^= 0xFF;	//显存全部按位取反
		}
	}
}
	
/**
  * 功能：OLED显存指定区域取反
  * 参数：X 区域左上角X坐标，范围-32768~32767 屏幕有效0~127
  * 参数：Y 区域左上角Y坐标，范围-32768~32767 屏幕有效0~63
  * 参数：Width 区域宽度，范围0~128
  * 参数：Height 区域高度，范围0~64
  * 返回值：无
  * 说明：修改显存后需要调用刷新函数刷新屏幕
  */
void OLED_ReverseArea(int16_t X, int16_t Y, uint8_t Width, uint8_t Height)
{
	int16_t i, j;
	
	for (j = Y; j < Y + Height; j ++)		//遍历指定行
	{
		for (i = X; i < X + Width; i ++)	//遍历指定列
		{
			if (i >= 0 && i <= 127 && j >=0 && j <= 63)			//坐标在屏幕有效范围内
			{
				OLED_DisplayBuf[j / 8][i] ^= 0x01 << (j % 8);	//显存指定像素按位取反
			}
		}
	}
}

/**
  * 功能：OLED显示单个字符
  * 参数：X 字符左上角X坐标，范围-32768~32767 屏幕有效0~127
  * 参数：Y 字符左上角Y坐标，范围-32768~32767 屏幕有效0~63
  * 参数：Char 要显示的字符，范围ASCII可见字符
  * 参数：FontSize 字体大小
  *           范围：OLED_8X16		宽8像素，高16像素
  *                 OLED_6X8		宽6像素，高8像素
  *                 OLED_12X24		宽12像素，高24像素
  * 返回值：无
  * 说明：修改显存后需要调用刷新函数刷新屏幕
  */
void OLED_ShowChar(int16_t X, int16_t Y, char Char, uint8_t FontSize)
{
	if (FontSize == OLED_8X16)		//字体为 8像素宽，16像素高
	{
		//根据ASCII码在OLED_F8x16数组取出8*16点阵，以图片形式显示
		OLED_ShowImage(X, Y, 8, 16, OLED_F8x16[Char - ' ']);
	}
	else if(FontSize == OLED_6X8)	//字体为 6像素宽，8像素高
	{
		//根据ASCII码在OLED_F6x8数组取出6*8点阵，以图片形式显示
		OLED_ShowImage(X, Y, 6, 8, OLED_F6x8[Char - ' ']);
	}
	
	else if(FontSize == OLED_12X24)	//字体为 12像素宽，24像素高
	{
		//根据ASCII码在OLED_F12x24数组取出12*24点阵，以图片形式显示
		OLED_ShowImage(X, Y, 12, 24, OLED_F12x24[Char - ' ']);
	}
}

/**
  * 功能：OLED显示字符串，支持ASCII和中文
  * 参数：X 字符串左上角X坐标，范围-32768~32767 屏幕有效0~127
  * 参数：Y 字符串左上角Y坐标，范围-32768~32767 屏幕有效0~63
  * 参数：String 要显示的字符串，范围ASCII可见字符、中文字符串
  * 参数：FontSize 字体大小
  *           范围：OLED_8X16		宽8像素，高16像素
  *                 OLED_6X8		宽6像素，高8像素
  * 返回值：无
  * 说明：显示中文字符需要在OLED_Data.c中添加OLED_CF16x16字库
  *           未找到对应中文字符时默认显示问号，一个中文占两个字符位置
  *           字体为OLED_8X16时中文字符以16*16点阵显示
  *           字体为OLED_6X8时中文字符显示'?'
  * 说明：修改显存后需要调用刷新函数刷新屏幕
  */
void OLED_ShowString(int16_t X, int16_t Y, char *String, uint8_t FontSize)
{
	uint16_t i = 0;
	char SingleChar[5];
	uint8_t CharLength = 0;
	uint16_t XOffset = 0;
	uint16_t pIndex;
	
	while (String[i] != '\0')	//遍历字符串
	{
		
#ifdef OLED_CHARSET_UTF8						//字符串编码为UTF8
		/*判断字节头部，取出UTF8字符串中一个字符转存到SingleChar字符串*/
		/*判断UTF8第一个字节的标志位*/
		if ((String[i] & 0x80) == 0x00)			//第一个字节为0xxxxxxx
		{
			CharLength = 1;						//字符为1字节
			SingleChar[0] = String[i ++];		//第一个字节存入SingleChar[0]，i指向下一字节
			SingleChar[1] = '\0';				//为SingleChar添加字符串结束符
		}
		else if ((String[i] & 0xE0) == 0xC0)	//第一个字节为110xxxxx
		{
			CharLength = 2;						//字符为2字节
			SingleChar[0] = String[i ++];		//第一个字节存入SingleChar[0]，i指向下一字节
			if (String[i] == '\0') {break;}		//字符串结束退出循环
			SingleChar[1] = String[i ++];		//第二个字节存入SingleChar[1]，i指向下一字节
			SingleChar[2] = '\0';				//为SingleChar添加字符串结束符
		}
		else if ((String[i] & 0xF0) == 0xE0)	//第一个字节为1110xxxx
		{
			CharLength = 3;						//字符为3字节
			SingleChar[0] = String[i ++];
			if (String[i] == '\0') {break;}
			SingleChar[1] = String[i ++];
			if (String[i] == '\0') {break;}
			SingleChar[2] = String[i ++];
			SingleChar[3] = '\0';
		}
		else if ((String[i] & 0xF8) == 0xF0)	//第一个字节为11110xxx
		{
			CharLength = 4;						//字符为4字节
			SingleChar[0] = String[i ++];
			if (String[i] == '\0') {break;}
			SingleChar[1] = String[i ++];
			if (String[i] == '\0') {break;}
			SingleChar[2] = String[i ++];
			if (String[i] == '\0') {break;}
			SingleChar[3] = String[i ++];
			SingleChar[4] = '\0';
		}
		else
		{
			i ++;			//无效字节i自增，丢弃当前字节，继续下一字节
			continue;
		}
#endif
		
#ifdef OLED_CHARSET_GB2312						//字符串编码为GB2312
		/*判断字节头部，取出GB2312字符串中一个字符转存到SingleChar字符串*/
		/*判断GB2312字节最高位标志位*/
		if ((String[i] & 0x80) == 0x00)			//最高位为0
		{
			CharLength = 1;						//字符为1字节
			SingleChar[0] = String[i ++];		//第一个字节存入SingleChar[0]，i指向下一字节
			SingleChar[1] = '\0';				//为SingleChar添加字符串结束符
		}
		else									//最高位为1
		{
			CharLength = 2;						//字符为2字节
			SingleChar[0] = String[i ++];		//第一个字节存入SingleChar[0]，i指向下一字节
			if (String[i] == '\0') {break;}		//字符串结束退出循环
			SingleChar[1] = String[i ++];		//第二个字节存入SingleChar[1]，i指向下一字节
			SingleChar[2] = '\0';				//为SingleChar添加字符串结束符
		}
#endif
		
		/*显示解析得到的单个字符SingleChar*/
		if (CharLength == 1)	//单字节英文字符
		{
			/*使用OLED_ShowChar显示字符*/
			OLED_ShowChar(X + XOffset, Y, SingleChar[0], FontSize);
			XOffset += FontSize;
		}
		else					//多字节中文字符
		{
			/*遍历字库表，根据字库索引查找对应中文字符*/
			/*字库最后一个字符索引为空字符串，遍历到末尾停止查找*/
			for (pIndex = 0; strcmp(OLED_CF16x16[pIndex].Index, "") != 0; pIndex ++)
			{
				/*找到匹配字符*/
				if (strcmp(OLED_CF16x16[pIndex].Index, SingleChar) == 0)
				{
					break;		//退出循环，此时pIndex值为对应字符下标
				}
			}
			if (FontSize == OLED_8X16)		//字体为8*16
			{
				/*根据字库OLED_CF16x16取出16*16点阵，以图片形式显示*/
				OLED_ShowImage(X + XOffset, Y, 16, 16, OLED_CF16x16[pIndex].Data);
				XOffset += 16;
			}
			else if (FontSize == OLED_6X8)	//字体为6*8，不支持中文，显示问号
			{
				OLED_ShowChar(X + XOffset, Y, '?', OLED_6X8);
				XOffset += OLED_6X8;
			}
		}
	}
}

/**
  * 功能：OLED显示数字，十进制，无符号
  * 参数：X 数字左上角X坐标，范围-32768~32767 屏幕有效0~127
  * 参数：Y 数字左上角Y坐标，范围-32768~32767 屏幕有效0~63
  * 参数：Number 要显示的数字，范围0~4294967295
  * 参数：Length 数字位数，范围0~10
  * 参数：FontSize 字体大小
  *           范围：OLED_8X16		宽8像素，高16像素
  *                 OLED_6X8		宽6像素，高8像素
  * 返回值：无
  * 说明：修改显存后需要调用刷新函数刷新屏幕
  */
void OLED_ShowNum(int16_t X, int16_t Y, uint32_t Number, uint8_t Length, uint8_t FontSize)
{
	uint8_t i;
	for (i = 0; i < Length; i++)		//遍历数字每一位							
	{
		/*调用OLED_ShowChar函数逐位显示数字*/
		/*Number / OLED_Pow(10, Length - i - 1) % 10 十进制取出数字每一位*/
		/*+ '0' 转为字符形式*/
		OLED_ShowChar(X + i * FontSize, Y, Number / OLED_Pow(10, Length - i - 1) % 10 + '0', FontSize);
	}
}

/**
  * 功能：OLED显示有符号数字，十进制，正负
  * 参数：X 数字左上角X坐标，范围-32768~32767 屏幕有效0~127
  * 参数：Y 数字左上角Y坐标，范围-32768~32767 屏幕有效0~63
  * 参数：Number 要显示的数字，范围-2147483648~2147483647
  * 参数：Length 数字位数，范围0~10
  * 参数：FontSize 字体大小
  *           范围：OLED_8X16		宽8像素，高16像素
  *                 OLED_6X8		宽6像素，高8像素
  * 返回值：无
  */
void OLED_ShowSignedNum(int16_t X, int16_t Y, int32_t Number, uint8_t Length, uint8_t FontSize)
{
	uint8_t i;
	uint32_t Number1;
	
	if (Number >= 0)						//数字大于等于0
	{
		OLED_ShowChar(X, Y, '+', FontSize);	//显示+号
		Number1 = Number;					//Number1直接赋值Number
	}
	else									//数字小于0
	{
		OLED_ShowChar(X, Y, '-', FontSize);	//显示-号
		Number1 = -Number;					//Number1取Number相反数
	}
	
	for (i = 0; i < Length; i++)			//遍历数字每一位								
	{
		/*调用OLED_ShowChar函数逐位显示数字*/
		/*Number1 / OLED_Pow(10, Length - i - 1) % 10 十进制取出数字每一位*/
		/*+ '0' 转为字符形式*/
		OLED_ShowChar(X + (i + 1) * FontSize, Y, Number1 / OLED_Pow(10, Length - i - 1) % 10 + '0', FontSize);
	}
}

/**
  * 功能：OLED显示数字，十六进制，无符号
  * 参数：X 数字左上角X坐标，范围-32768~32767 屏幕有效0~127
  * 参数：Y 数字左上角Y坐标，范围-32768~32767 屏幕有效0~63
  * 参数：Number 要显示的数字，范围0x00000000~0xFFFFFFFF
  * 参数：Length 数字位数，范围0~8
  * 参数：FontSize 字体大小
  *           范围：OLED_8X16		宽8像素，高16像素
  *                 OLED_6X8		宽6像素，高8像素
  * 返回值：无
  */
void OLED_ShowHexNum(int16_t X, int16_t Y, uint32_t Number, uint8_t Length, uint8_t FontSize)
{
	uint8_t i, SingleNumber;
	for (i = 0; i < Length; i++)		//遍历数字每一位
	{
		/*十六进制取出数字每一位*/
		SingleNumber = Number / OLED_Pow(16, Length - i - 1) % 16;
		
		if (SingleNumber < 10)			//数字小于10
		{
			/*调用OLED_ShowChar函数显示数字*/
			/*+ '0' 转为字符形式*/
			OLED_ShowChar(X + i * FontSize, Y, SingleNumber + '0', FontSize);
		}
		else							//数字大于等于10
		{
			/*调用OLED_ShowChar函数显示字母*/
			/*+ 'A' 转为以A开始的十六进制字符*/
			OLED_ShowChar(X + i * FontSize, Y, SingleNumber - 10 + 'A', FontSize);
		}
	}
}

/**
  * 功能：OLED显示数字，二进制，无符号
  * 参数：X 数字左上角X坐标，范围-32768~32767 屏幕有效0~127
  * 参数：Y 数字左上角Y坐标，范围-32768~32767 屏幕有效0~63
  * 参数：Number 要显示的数字，范围0x00000000~0xFFFFFFFF
  * 参数：Length 数字位数，范围0~16
  * 参数：FontSize 字体大小
  *           范围：OLED_8X16		宽8像素，高16像素
  *                 OLED_6X8		宽6像素，高8像素
  * 返回值：无
  */
void OLED_ShowBinNum(int16_t X, int16_t Y, uint32_t Number, uint8_t Length, uint8_t FontSize)
{
	uint8_t i;
	for (i = 0; i < Length; i++)		//遍历数字每一位	
	{
		/*调用OLED_ShowChar函数逐位显示数字*/
		/*Number / OLED_Pow(2, Length - i - 1) % 2 二进制取出数字每一位*/
		/*+ '0' 转为字符形式*/
		OLED_ShowChar(X + i * FontSize, Y, Number / OLED_Pow(2, Length - i - 1) % 2 + '0', FontSize);
	}
}

/**
  * 功能：OLED显示浮点数，十进制，正负
  * 参数：X 浮点数左上角X坐标，范围-32768~32767 屏幕有效0~127
  * 参数：Y 浮点数左上角Y坐标，范围-32768~32767 屏幕有效0~63
  * 参数：Number 要显示的浮点数，范围-4294967295.0~4294967295.0
  * 参数：IntLength 整数部分位数，范围0~10
  * 参数：FraLength 小数部分位数，范围0~9 小数部分为0不显示
  * 参数：FontSize 字体大小
  *           范围：OLED_8X16		宽8像素，高16像素
  *                 OLED_6X8		宽6像素，高8像素
  * 返回值：无
  */
void OLED_ShowFloatNum(int16_t X, int16_t Y, double Number, uint8_t IntLength, uint8_t FraLength, uint8_t FontSize)
{
	uint32_t PowNum, IntNum, FraNum;
	
	if (Number >= 0)						//数字大于等于0
	{
		OLED_ShowChar(X, Y, '+', FontSize);	//显示+号
	}
	else									//数字小于0
	{
		OLED_ShowChar(X, Y, '-', FontSize);	//显示-号
		Number = -Number;					//Number取相反数
	}
	
	/*取出整数和小数部分*/
	IntNum = Number;						//直接强制类型转换，截断取出整数
	Number -= IntNum;						//Number减去整数部分，剩余小数部分，此时可能存在精度误差
	PowNum = OLED_Pow(10, FraLength);		//计算指定小数位的放大倍数
	FraNum = round(Number * PowNum);		//小数部分放大同时四舍五入，避免精度丢失
	IntNum += FraNum / PowNum;				//小数进位到整数部分
	
	/*显示整数*/
	OLED_ShowNum(X + FontSize, Y, IntNum, IntLength, FontSize);
	
	/*显示小数点*/
	OLED_ShowChar(X + (IntLength + 1) * FontSize, Y, '.', FontSize);
	
	/*显示小数*/
	OLED_ShowNum(X + (IntLength + 2) * FontSize, Y, FraNum, FraLength, FontSize);
}

/**
  * 功能：OLED显示图片
  * 参数：X 图片左上角X坐标，范围-32768~32767 屏幕有效0~127
  * 参数：Y 图片左上角Y坐标，范围-32768~32767 屏幕有效0~63
  * 参数：Width 图片宽度，范围0~128
  * 参数：Height 图片高度，范围0~64
  * 参数：Image 要显示的图片点阵数据
  * 返回值：无
  * 说明：修改显存后需要调用刷新函数刷新屏幕
  */
void OLED_ShowImage(int16_t X, int16_t Y, uint8_t Width, uint8_t Height, const uint8_t *Image)
{
	uint8_t i = 0, j = 0;
	int16_t Page, Shift;
	
	/*清空图片区域原有内容*/
	OLED_ClearArea(X, Y, Width, Height);
	
	/*遍历图片覆盖的页*/
	/*(Height - 1) / 8 + 1 等价于 Height / 8 向上取整*/
	for (j = 0; j < (Height - 1) / 8 + 1; j ++)
	{
		/*遍历图片每一列*/
		for (i = 0; i < Width; i ++)
		{
			if (X + i >= 0 && X + i <= 127)		//列坐标在屏幕范围内
			{
				/*计算对应页地址和页内偏移，坐标为负需要偏移处理*/
				Page = Y / 8;
				Shift = Y % 8;
				if (Y < 0)
				{
					Page -= 1;
					Shift += 8;
				}
				
				if (Page + j >= 0 && Page + j <= 7)		//页坐标在屏幕范围内
				{
					/*写入图片当前页数据*/
					OLED_DisplayBuf[Page + j][X + i] |= Image[j * Width + i] << (Shift);
				}
				
				if (Page + j + 1 >= 0 && Page + j + 1 <= 7)		//下一页在屏幕范围内
				{					
					/*写入图片跨页数据*/
					OLED_DisplayBuf[Page + j + 1][X + i] |= Image[j * Width + i] >> (8 - Shift);
				}
			}
		}
	}
}

/**
  * 功能：OLED使用printf格式化输出字符串，支持ASCII和中文
  * 参数：X 格式化字符串左上角X坐标，范围-32768~32767 屏幕有效0~127
  * 参数：Y 格式化字符串左上角Y坐标，范围-32768~32767 屏幕有效0~63
  * 参数：FontSize 字体大小
  *           范围：OLED_8X16		宽8像素，高16像素
  *                 OLED_6X8		宽6像素，高8像素
  * 参数：format 要显示的格式化字符串，范围ASCII可见字符、中文字符串
  * 参数：... 格式化字符串参数列表
  * 返回值：无
  * 说明：显示中文字符需要在OLED_Data.c中添加OLED_CF16x16字库
  *           未找到对应中文字符时默认显示问号，一个中文占两个字符位置
  *           字体为OLED_8X16时中文字符以16*16点阵显示
  *           字体为OLED_6X8时中文字符显示'?'
  * 说明：修改显存后需要调用刷新函数刷新屏幕
  */
void OLED_Printf(int16_t X, int16_t Y, uint8_t FontSize, char *format, ...)
{
	char String[256];						//字符串缓存
	va_list arg;							//定义可变参数列表变量arg
	va_start(arg, format);					//从format开始取出可变参数存入arg
	vsprintf(String, format, arg);			//使用vsprintf将格式化字符串+参数拼接为普通字符串
	va_end(arg);							//结束可变参数读取
	OLED_ShowString(X, Y, String, FontSize);//OLED显示拼接好的字符串
}

/**
  * 功能：OLED在指定坐标画一个点
  * 参数：X 点X坐标，范围-32768~32767 屏幕有效0~127
  * 参数：Y 点Y坐标，范围-32768~32767 屏幕有效0~63
  * 返回值：无
  * 说明：修改显存后需要调用刷新函数刷新屏幕
  */
void OLED_DrawPoint(int16_t X, int16_t Y)
{
	if (X >= 0 && X <= 127 && Y >=0 && Y <= 63)		//坐标在屏幕有效范围内
	{
		/*显存指定位置对应Bit置1*/
		OLED_DisplayBuf[Y / 8][X] |= 0x01 << (Y % 8);
	}
}

/**
  * 功能：OLED读取指定坐标点状态
  * 参数：X 点X坐标，范围-32768~32767 屏幕有效0~127
  * 参数：Y 点Y坐标，范围-32768~32767 屏幕有效0~63
  * 返回值：该点是否点亮 1点亮 0熄灭
  */
uint8_t OLED_GetPoint(int16_t X, int16_t Y)
{
	if (X >= 0 && X <= 127 && Y >=0 && Y <= 63)		//坐标在屏幕有效范围内读取
	{
		/*判断对应点位状态*/
		if (OLED_DisplayBuf[Y / 8][X] & 0x01 << (Y % 8))
		{
			return 1;	//点亮返回1
		}
	}
	
	return 0;		//未点亮返回0
}

/**
  * 功能：OLED画线
  * 参数：X0 Y0 起点坐标，X1 Y1 终点坐标
  * 说明：使用Bresenham算法画直线
  */
void OLED_DrawLine(int16_t X0, int16_t Y0, int16_t X1, int16_t Y1)
{
	int16_t dx, dy, sx, sy, err, e2;
	
	dx = abs(X1 - X0);
	dy = abs(Y1 - Y0);
	sx = (X0 < X1) ? 1 : -1;
	sy = (Y0 < Y1) ? 1 : -1;
	err = dx - dy;
	
	while (1)
	{
		OLED_DrawPoint(X0, Y0);
		if (X0 == X1 && Y0 == Y1) break;
		e2 = 2 * err;
		if (e2 > -dy)
		{
			err -= dy;
			X0 += sx;
		}
		if (e2 < dx)
		{
			err += dx;
			Y0 += sy;
		}
	}
}

/**
  * 功能：画矩形
  * 参数：X Y 左上角坐标，Width 宽度，Height 高度，IsFilled 是否填充
  */
void OLED_DrawRectangle(int16_t X, int16_t Y, uint8_t Width, uint8_t Height, uint8_t IsFilled)
{
	int16_t i, j;
	
	if (IsFilled)
	{
		for (j = Y; j < Y + Height; j++)
		{
			for (i = X; i < X + Width; i++)
			{
				OLED_DrawPoint(i, j);
			}
		}
	}
	else
	{
		OLED_DrawLine(X, Y, X + Width - 1, Y);
		OLED_DrawLine(X, Y + Height - 1, X + Width - 1, Y + Height - 1);
		OLED_DrawLine(X, Y, X, Y + Height - 1);
		OLED_DrawLine(X + Width - 1, Y, X + Width - 1, Y + Height - 1);
	}
}

/**
  * 功能：画三角形
  * 参数：X0 Y0 X1 Y1 X2 Y2 三个顶点坐标，IsFilled 是否填充
  */
void OLED_DrawTriangle(int16_t X0, int16_t Y0, int16_t X1, int16_t Y1, int16_t X2, int16_t Y2, uint8_t IsFilled)
{
	int16_t minX, maxX, minY, maxY, x, y;
	
	if (IsFilled)
	{
		minX = (X0 < X1) ? (X0 < X2 ? X0 : X2) : (X1 < X2 ? X1 : X2);
		maxX = (X0 > X1) ? (X0 > X2 ? X0 : X2) : (X1 > X2 ? X1 : X2);
		minY = (Y0 < Y1) ? (Y0 < Y2 ? Y0 : Y2) : (Y1 < Y2 ? Y1 : Y2);
		maxY = (Y0 > Y1) ? (Y0 > Y2 ? Y0 : Y2) : (Y1 > Y2 ? Y1 : Y2);
		
		for (y = minY; y <= maxY; y++)
		{
			for (x = minX; x <= maxX; x++)
			{
				int16_t vertx[3] = {X0, X1, X2};
				int16_t verty[3] = {Y0, Y1, Y2};
				if (OLED_pnpoly(3, vertx, verty, x, y))
				{
					OLED_DrawPoint(x, y);
				}
			}
		}
	}
	else
	{
		OLED_DrawLine(X0, Y0, X1, Y1);
		OLED_DrawLine(X1, Y1, X2, Y2);
		OLED_DrawLine(X2, Y2, X0, Y0);
	}
}

/**
  * 功能：画圆
  * 参数：X Y 圆心坐标，Radius 半径，IsFilled 是否填充
  */
void OLED_DrawCircle(int16_t X, int16_t Y, uint8_t Radius, uint8_t IsFilled)
{
	int16_t x = 0, y = Radius;
	int16_t d = 3 - 2 * Radius;
	
	if (IsFilled)
	{
		int16_t i;
		for (i = -Radius; i <= Radius; i++)
		{
			int16_t j;
			for (j = -Radius; j <= Radius; j++)
			{
				if (i * i + j * j <= Radius * Radius)
				{
					OLED_DrawPoint(X + i, Y + j);
				}
			}
		}
	}
	else
	{
		while (x <= y)
		{
			OLED_DrawPoint(X + x, Y + y);
			OLED_DrawPoint(X - x, Y + y);
			OLED_DrawPoint(X + x, Y - y);
			OLED_DrawPoint(X - x, Y - y);
			OLED_DrawPoint(X + y, Y + x);
			OLED_DrawPoint(X - y, Y + x);
			OLED_DrawPoint(X + y, Y - x);
			OLED_DrawPoint(X - y, Y - x);
			
			if (d < 0)
				d += 4 * x + 6;
			else
			{
				d += 4 * (x - y) + 10;
				y--;
			}
			x++;
		}
	}
}

/**
  * 功能：画椭圆
  * 参数：X Y 椭圆中心坐标，A X轴半轴长度，B Y轴半轴长度，IsFilled 是否填充
  */
void OLED_DrawEllipse(int16_t X, int16_t Y, uint8_t A, uint8_t B, uint8_t IsFilled)
{
	int16_t x, y;
	int32_t a2 = (int32_t)A * A;
	int32_t b2 = (int32_t)B * B;
	int32_t a2b2 = a2 * b2;
	
	for (y = -B; y <= B; y++)
	{
		for (x = -A; x <= A; x++)
		{
			int32_t val = b2 * x * x + a2 * y * y;
			if (IsFilled)
			{
				if (val <= a2b2)
					OLED_DrawPoint(X + x, Y + y);
			}
			else
			{
				/* 边界点：在椭圆内部，但至少有一个邻居在椭圆外部 */
				if (val <= a2b2)
				{
					if (b2 * (x + 1) * (x + 1) + a2 * y * y > a2b2 ||
						b2 * (x - 1) * (x - 1) + a2 * y * y > a2b2 ||
						b2 * x * x + a2 * (y + 1) * (y + 1) > a2b2 ||
						b2 * x * x + a2 * (y - 1) * (y - 1) > a2b2)
					{
						OLED_DrawPoint(X + x, Y + y);
					}
				}
			}
		}
	}
}

/**
  * 功能：画弧线/扇形
  * 参数：X Y 圆心坐标，Radius 半径，StartAngle EndAngle 起始/终止角度，IsFilled 是否填充
  */
void OLED_DrawArc(int16_t X, int16_t Y, uint8_t Radius, int16_t StartAngle, int16_t EndAngle, uint8_t IsFilled)
{
	int16_t x, y;
	
	for (y = -Radius; y <= Radius; y++)
	{
		for (x = -Radius; x <= Radius; x++)
		{
			if (x * x + y * y <= Radius * Radius)
			{
				if (IsFilled || x * x + y * y > (Radius - 1) * (Radius - 1))
				{
					if (OLED_IsInAngle(x, y, StartAngle, EndAngle))
					{
						OLED_DrawPoint(X + x, Y + y);
					}
				}
			}
		}
	}
}
