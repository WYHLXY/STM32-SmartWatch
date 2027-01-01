/**
  ******************************************************************************
  * @file    algorithm.h
  * @brief   MAX30102 心率血氧算法与峰值/排序辅助函数声明，及采样率、缓冲尺寸宏。
  ******************************************************************************
  */
#ifndef ALGORITHM_H_
#define ALGORITHM_H_
#include "stm32l4xx_hal.h"

#define true 1
#define false 0
/* FS=采样率100Hz；BUFFER_SIZE=FS*3 即约3秒/300点；MA4_SIZE=4 为四点滑动平均；HAMMING_SIZE=5 为滤波系数长度。 */
#define FS 100
#define BUFFER_SIZE  (FS* 3) 
#define HR_FIFO_SIZE 7
#define MA4_SIZE  4
#define HAMMING_SIZE  5
#define min(x,y) ((x) < (y) ? (x) : (y))

/* 心率/血氧核心计算：输入 IR/RED 缓冲，输出 SpO2、心率及各自有效标志（无效值 -999）。 */
void maxim_heart_rate_and_oxygen_saturation(uint32_t *pun_ir_buffer, int32_t n_ir_buffer_length, 
                                             uint32_t *pun_red_buffer, int32_t *pn_spo2, int8_t *pch_spo2_valid, 
                                             int32_t *pn_heart_rate, int8_t *pch_hr_valid);
/* 峰值检测：阈值 + 最小峰间距 + 最大峰数限制。 */
void maxim_find_peaks(int32_t *pn_locs, int32_t *pn_npks, int32_t *pn_x, int32_t n_size, 
                      int32_t n_min_height, int32_t n_min_distance, int32_t n_max_num);
void maxim_peaks_above_min_height(int32_t *pn_locs, int32_t *pn_npks, int32_t *pn_x, 
                                  int32_t n_size, int32_t n_min_height);
void maxim_remove_close_peaks(int32_t *pn_locs, int32_t *pn_npks, int32_t *pn_x, int32_t n_min_distance);
void maxim_sort_ascend(int32_t *pn_x, int32_t n_size);
void maxim_sort_indices_descend(int32_t *pn_x, int32_t *pn_indx, int32_t n_size);
#endif
