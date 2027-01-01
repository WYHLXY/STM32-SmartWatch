/*
 * 文件名：Debug.c
 * 描述：USART2 调试串口实现
 *       格式串走 vsnprintf，和 OLED_Printf 用的是同一套库函数，
 *       不额外引入 printf 重定向，也不用改 fputc
 */

#include "Debug.h"
#include "usart.h"
#include "stdio.h"
#include "string.h"
#include "stdarg.h"


#if DBG_ENABLE

#define DBG_BUF_SIZE    128

//printf("当前的内存是[%d]\r\n",xPortGetFreeHeapSize());

void Debug_Printf(const char *fmt, ...)
{
    char    buf[DBG_BUF_SIZE];
    va_list ap;
    uint16_t len;

	
	
    if (fmt == NULL) return;

    va_start(ap, fmt);
    vsnprintf(buf, DBG_BUF_SIZE, fmt, ap);
    va_end(ap);

    len = (uint16_t)strlen(buf);
    if (len > 0)
    {
        HAL_UART_Transmit(&huart2, (const uint8_t *)buf, len, DBG_TX_TIMEOUT);
    }
}

#endif
