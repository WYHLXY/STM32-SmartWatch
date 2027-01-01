/**
  ******************************************************************************
  * @file    OLED_Data.h
  * @brief   OLED 字库与位图数据声明：ASCII 字库、GB2312 汉字库及菜单/游戏/状态图标。
  *          位图取模格式见 OLED_Data.c 文件头，新增图片须保持一致。
  ******************************************************************************
  */
#ifndef __OLED_DATA_H
#define __OLED_DATA_H

#include <stdint.h>
#include "OLED.h"

/*字符集定义（与 OLED.h 保持一致）*/
#ifndef OLED_CHARSET_GB2312
#define OLED_CHARSET_GB2312
#endif

/*汉字字模数据声明 - 类型 OLED_ChineseFont_t 来自 OLED.h */
extern const OLED_ChineseFont_t OLED_CF16x16[];

/*ASCII字模数据声明*/
extern const uint8_t OLED_F8x16[][16];
extern const uint8_t OLED_F6x8[][6];
extern const uint8_t OLED_F12x24[][36];

/*图像数据声明*/
extern const uint8_t Diode[];
extern const uint8_t Return[];
extern const uint8_t Frame[];
extern const uint8_t Menu_Graph[][128];
extern const uint8_t Ground[];
extern const uint8_t Barrier[][48];
extern const uint8_t Cloud[];
extern const uint8_t Dino[][48];
extern const uint8_t Eyebrow[][32];
extern const uint8_t Mouth[];
extern const uint8_t Battery[];//...
extern const uint8_t Sitting[];
extern const uint8_t Cat[];
/*按照上面的格式，在这个位置加入新的图像数据声明*/
//...

#endif


/*****************江协科技|版权所有****************/
/*****************jiangxiekeji.com*****************/
