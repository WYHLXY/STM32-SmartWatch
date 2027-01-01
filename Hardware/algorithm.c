/**
  ******************************************************************************
  * @file    algorithm.c
  * @brief   MAX30102 心率/血氧 Maxim 参考算法，以及峰值检测、排序等辅助函数。
  *
  * 输入一段 RED/IR 原始采样（FS=100Hz，BUFFER_SIZE=300 点≈3 秒），
  * 输出心率(BPM)、血氧(%)与有效标志；无效时数值为 -999、valid=0。
  * 信号链：去直流均值 → 4 点滑动平均 → 一阶差分 → 2 点平滑 →
  * 5 点 Hamming 匹配滤波 → 自适应阈值找峰 → 峰间隔计算心率 →
  * 映射回 IR 波形精修谷值 → 逐周期计算红光/红外 AC/DC 比值(R) →
  * 排序取中值 → 查 uch_spo2_table 经验表得到血氧。
  * 说明：本文件原有中文注释在源码中已损坏为 “?”，此处为重新补写，未改动任何代码。
  ******************************************************************************
  */
#include "algorithm.h"

/* 5 点 Hamming 滤波系数（实际使用前 5 项）；系数和 41+276+512+276+41=1146，故下方除以 1146 做归一化。 */
const uint16_t auw_hamm[31] = {41, 276, 512, 276, 41};

/* Ratio-of-ratios 到血氧百分比的 Maxim 经验查找表：索引为 R 值（约 2~183），内容为 SpO2(%)。 */
const uint8_t uch_spo2_table[184] = {
    95, 95, 95, 96, 96, 96, 97, 97, 97, 97, 97, 98, 98, 98, 98, 98, 99, 99, 99, 99, 
    99, 99, 99, 99, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 
    100, 100, 100, 100, 99, 99, 99, 99, 99, 99, 99, 99, 98, 98, 98, 98, 98, 98, 97, 97, 
    97, 97, 96, 96, 96, 96, 95, 95, 95, 94, 94, 94, 93, 93, 93, 92, 92, 92, 91, 91, 
    90, 90, 89, 89, 89, 88, 88, 87, 87, 86, 86, 85, 85, 84, 84, 83, 82, 82, 81, 81, 
    80, 80, 79, 78, 78, 77, 76, 76, 75, 74, 74, 73, 72, 72, 71, 70, 69, 69, 68, 67, 
    66, 66, 65, 64, 63, 62, 62, 61, 60, 59, 58, 57, 56, 56, 55, 54, 53, 52, 51, 50, 
    49, 48, 47, 46, 45, 44, 43, 42, 41, 40, 39, 38, 37, 36, 35, 34, 33, 31, 30, 29, 
    28, 27, 26, 25, 23, 22, 21, 20, 19, 17, 16, 15, 14, 12, 11, 10, 9, 7, 6, 5, 
    3, 2, 1
};

/* 算法工作缓冲区：an_dx 存差分/滤波后的脉搏波，an_x 存 IR 通道，an_y 存 RED 通道。 */
static int32_t an_dx[BUFFER_SIZE-MA4_SIZE];
static int32_t an_x[BUFFER_SIZE];
static int32_t an_y[BUFFER_SIZE];

/**
  * @brief  由一段 IR/RED 采样计算心率与血氧（核心入口）。
  * @param  pun_ir_buffer 红外采样数组；n_ir_buffer_length 采样长度
  * @param  pun_red_buffer 红光采样数组
  * @param  pn_spo2 输出血氧百分比；pch_spo2_valid 血氧有效标志
  * @param  pn_heart_rate 输出心率 BPM；pch_hr_valid 心率有效标志
  * @note   找不到足够峰/谷或 R 值越界时输出 -999 且对应 valid=0。
  */
void maxim_heart_rate_and_oxygen_saturation(uint32_t *pun_ir_buffer, int32_t n_ir_buffer_length, 
                                             uint32_t *pun_red_buffer, int32_t *pn_spo2, int8_t *pch_spo2_valid, 
                                             int32_t *pn_heart_rate, int8_t *pch_hr_valid)
{
    uint32_t un_ir_mean, un_only_once;
    int32_t k, n_i_ratio_count;
    int32_t i, s, m, n_exact_ir_valley_locs_count, n_middle_idx;
    int32_t n_th1, n_npks, n_c_min;
    int32_t an_ir_valley_locs[15];
    int32_t an_exact_ir_valley_locs[15];
    int32_t an_dx_peak_locs[15];
    int32_t n_peak_interval_sum;
    
    int32_t n_y_ac, n_x_ac;
    int32_t n_spo2_calc;
    int32_t n_y_dc_max, n_x_dc_max;
    int32_t n_y_dc_max_idx, n_x_dc_max_idx;
    int32_t an_ratio[5], n_ratio_average;
    int32_t n_nume, n_denom;
    
    // ???DC????
    un_ir_mean = 0;
    for(k = 0; k < n_ir_buffer_length; k++)
        un_ir_mean += pun_ir_buffer[k];
    un_ir_mean = un_ir_mean / n_ir_buffer_length;
    
    for(k = 0; k < n_ir_buffer_length; k++)
        an_x[k] = pun_ir_buffer[k] - un_ir_mean;
    
    // 4????????
    for(k = 0; k < BUFFER_SIZE - MA4_SIZE; k++) {
        n_denom = an_x[k] + an_x[k+1] + an_x[k+2] + an_x[k+3];
        an_x[k] = n_denom / 4;
    }
    
    // ??
    for(k = 0; k < BUFFER_SIZE - MA4_SIZE - 1; k++)
        an_dx[k] = an_x[k+1] - an_x[k];
    
    // 2?????
    for(k = 0; k < BUFFER_SIZE - MA4_SIZE - 2; k++) {
        an_dx[k] = (an_dx[k] + an_dx[k+1]) / 2;
    }
    
    // ?????????
    for(i = 0; i < BUFFER_SIZE - HAMMING_SIZE - MA4_SIZE - 2; i++) {
        s = 0;
        for(k = i; k < i + HAMMING_SIZE; k++) {
            s -= an_dx[k] * auw_hamm[k - i];
        }
        an_dx[i] = s / 1146;
    }
    
    // ?????????
    n_th1 = 0;
    for(k = 0; k < BUFFER_SIZE - HAMMING_SIZE; k++) {
        n_th1 += ((an_dx[k] > 0) ? an_dx[k] : (0 - an_dx[k]));
    }
    n_th1 = n_th1 / (BUFFER_SIZE - HAMMING_SIZE);
    
    // ??????
    maxim_find_peaks(an_dx_peak_locs, &n_npks, an_dx, 
                     BUFFER_SIZE - HAMMING_SIZE, n_th1, 8, 5);
    
    // ????????
    n_peak_interval_sum = 0;
    if(n_npks >= 2) {
        for(k = 1; k < n_npks; k++)
            n_peak_interval_sum += (an_dx_peak_locs[k] - an_dx_peak_locs[k-1]);
        
        n_peak_interval_sum = n_peak_interval_sum / (n_npks - 1);
        /* FS=100Hz：平均峰间隔为 N 个样本，对应 N/100 秒，BPM=60*100/N=6000/N。 */
        *pn_heart_rate = (int32_t)(6000 / n_peak_interval_sum);
        *pch_hr_valid = 1;
    } else {
        *pn_heart_rate = -999;
        *pch_hr_valid = 0;
    }
    
    for(k = 0; k < n_npks; k++)
        /* 差分峰位置补偿 Hamming 滤波引入的约 HAMMING_SIZE/2 延迟，映射回原始 IR 波形作为谷值初值。 */
        an_ir_valley_locs[k] = an_dx_peak_locs[k] + HAMMING_SIZE / 2;
    
    // ???????
    for(k = 0; k < n_ir_buffer_length; k++) {
        an_x[k] = pun_ir_buffer[k];
        an_y[k] = pun_red_buffer[k];
    }
    
    n_exact_ir_valley_locs_count = 0;
    for(k = 0; k < n_npks; k++) {
        un_only_once = 1;
        m = an_ir_valley_locs[k];
        n_c_min = 16777216;
        
        if(m + 5 < BUFFER_SIZE - HAMMING_SIZE && m - 5 > 0) {
            for(i = m - 5; i < m + 5; i++) {
                if(an_x[i] < n_c_min) {
                    un_only_once = 0;
                    n_c_min = an_x[i];
                    an_exact_ir_valley_locs[k] = i;
                }
            }
            if(un_only_once == 0)
                n_exact_ir_valley_locs_count++;
        }
    }
    
    if(n_exact_ir_valley_locs_count < 2) {
        *pn_spo2 = -999;
        *pch_spo2_valid = 0;
        return;
    }
    
    // 4?????
    for(k = 0; k < BUFFER_SIZE - MA4_SIZE; k++) {
        an_x[k] = (an_x[k] + an_x[k+1] + an_x[k+2] + an_x[k+3]) / 4;
        an_y[k] = (an_y[k] + an_y[k+1] + an_y[k+2] + an_y[k+3]) / 4;
    }
    
    n_ratio_average = 0;
    n_i_ratio_count = 0;
    for(k = 0; k < 5; k++) an_ratio[k] = 0;
    
    for(k = 0; k < n_exact_ir_valley_locs_count; k++) {
        if(an_exact_ir_valley_locs[k] > BUFFER_SIZE) {
            *pn_spo2 = -999;
            *pch_spo2_valid = 0;
            return;
        }
    }
    
    // ????AC/DC???
    for(k = 0; k < n_exact_ir_valley_locs_count - 1; k++) {
        n_y_dc_max = -16777216;
        n_x_dc_max = -16777216;
        
        if(an_exact_ir_valley_locs[k+1] - an_exact_ir_valley_locs[k] > 10) {
            for(i = an_exact_ir_valley_locs[k]; i < an_exact_ir_valley_locs[k+1]; i++) {
                if(an_x[i] > n_x_dc_max) { n_x_dc_max = an_x[i]; n_x_dc_max_idx = i; }
                if(an_y[i] > n_y_dc_max) { n_y_dc_max = an_y[i]; n_y_dc_max_idx = i; }
            }
            
            n_y_ac = (an_y[an_exact_ir_valley_locs[k+1]] - an_y[an_exact_ir_valley_locs[k]]) 
                     * (n_y_dc_max_idx - an_exact_ir_valley_locs[k]);
            n_y_ac = an_y[an_exact_ir_valley_locs[k]] + n_y_ac / (an_exact_ir_valley_locs[k+1] - an_exact_ir_valley_locs[k]);
            n_y_ac = an_y[n_y_dc_max_idx] - n_y_ac;
            
            n_x_ac = (an_x[an_exact_ir_valley_locs[k+1]] - an_x[an_exact_ir_valley_locs[k]]) 
                     * (n_x_dc_max_idx - an_exact_ir_valley_locs[k]);
            n_x_ac = an_x[an_exact_ir_valley_locs[k]] + n_x_ac / (an_exact_ir_valley_locs[k+1] - an_exact_ir_valley_locs[k]);
            n_x_ac = an_x[n_x_dc_max_idx] - n_x_ac;
            
            /* Ratio-of-ratios：(RED交流/RED直流)/(IR交流/IR直流) 的定点实现，>>7 为缩放；n_y=RED、n_x=IR。 */
            n_nume = (n_y_ac * n_x_dc_max) >> 7;
            n_denom = (n_x_ac * n_y_dc_max) >> 7;
            
            if(n_denom > 0 && n_i_ratio_count < 5 && n_nume != 0) {
                an_ratio[n_i_ratio_count] = (n_nume * 20) / n_denom;
                n_i_ratio_count++;
            }
        }
    }
    
    // ???λ??
    maxim_sort_ascend(an_ratio, n_i_ratio_count);
    n_middle_idx = n_i_ratio_count / 2;
    
    if(n_middle_idx > 1)
        n_ratio_average = (an_ratio[n_middle_idx-1] + an_ratio[n_middle_idx]) / 2;
    else
        n_ratio_average = an_ratio[n_middle_idx];
    
    // ????????
    if(n_ratio_average > 2 && n_ratio_average < 184) {
        /* 各脉搏周期 R 值排序取中值后作为查表索引（有效范围约 2~183），得到 SpO2。 */
        n_spo2_calc = uch_spo2_table[n_ratio_average];
        *pn_spo2 = n_spo2_calc;
        *pch_spo2_valid = 1;
    } else {
        *pn_spo2 = -999;
        *pch_spo2_valid = 0;
    }
}

/**
  * @brief  峰值检测总入口：先找高于阈值的峰，再按最小峰间距去重，最后限制最多 n_max_num 个。
  * @param  pn_locs 输出峰位置数组；pn_npks 输入容量/输出峰个数；pn_x 输入波形
  * @param  n_size 波形长度；n_min_height 最小峰高；n_min_distance 最小峰间距(样本)；n_max_num 最多保留峰数
  */
// ????????????????
void maxim_find_peaks(int32_t *pn_locs, int32_t *pn_npks, int32_t *pn_x, int32_t n_size, 
                      int32_t n_min_height, int32_t n_min_distance, int32_t n_max_num)
{
    maxim_peaks_above_min_height(pn_locs, pn_npks, pn_x, n_size, n_min_height);
    maxim_remove_close_peaks(pn_locs, pn_npks, pn_x, n_min_distance);
    *pn_npks = min(*pn_npks, n_max_num);
}

/* 扫描波形，记录高于 n_min_height 且为局部极大（含平顶）的峰位置。 */
void maxim_peaks_above_min_height(int32_t *pn_locs, int32_t *pn_npks, int32_t *pn_x, 
                                  int32_t n_size, int32_t n_min_height)
{
    int32_t i = 1, n_width;
    *pn_npks = 0;
    
    while(i < n_size-1) {
        if(pn_x[i] > n_min_height && pn_x[i] > pn_x[i-1]) {
            n_width = 1;
            while(i + n_width < n_size && pn_x[i] == pn_x[i+n_width])
                n_width++;
            if(pn_x[i] > pn_x[i+n_width]) {
                pn_locs[*pn_npks] = i;
                (*pn_npks)++;
                i += n_width;
            }
        }
        i++;
    }
}

/* 按峰高降序保留强峰：若两峰间距小于 n_min_distance，则丢弃较弱者；最后按位置升序输出。 */
void maxim_remove_close_peaks(int32_t *pn_locs, int32_t *pn_npks, int32_t *pn_x, int32_t n_min_distance)
{
    int32_t i, j, n_old_npks, n_dist;
    int32_t an_indx[15];
    
    maxim_sort_indices_descend(pn_x, an_indx, *pn_npks);
    
    for(i = 0; i < *pn_npks; i++) {
        for(j = i+1; j < *pn_npks; j++) {
            n_dist = pn_locs[an_indx[i]] - pn_locs[an_indx[j]];
            n_dist = (n_dist > 0) ? n_dist : (0 - n_dist);
            if(n_dist < n_min_distance) {
                pn_locs[an_indx[j]] = -1;
            }
        }
    }
    
    n_old_npks = *pn_npks;
    *pn_npks = 0;
    for(i = 0; i < n_old_npks; i++) {
        if(pn_locs[i] != -1) {
            pn_locs[*pn_npks] = pn_locs[i];
            (*pn_npks)++;
        }
    }
    
    maxim_sort_ascend(pn_locs, *pn_npks);
}

/* 插入排序：将数组按数值升序排列（用于 R 值/峰位置排序）。 */
void maxim_sort_ascend(int32_t *pn_x, int32_t n_size)
{
    int32_t i, j, n_temp;
    for(i = 1; i < n_size; i++) {
        n_temp = pn_x[i];
        j = i;
        while(j > 0 && n_temp < pn_x[j-1]) {
            pn_x[j] = pn_x[j-1];
            j--;
        }
        pn_x[j] = n_temp;
    }
}

/* 插入排序：不移动原数组，而是把下标按 pn_x 数值降序排列到 pn_indx（峰高排序用）。 */
void maxim_sort_indices_descend(int32_t *pn_x, int32_t *pn_indx, int32_t n_size)
{
    int32_t i, j, n_temp;
    for(i = 0; i < n_size; i++)
        pn_indx[i] = i;
    
    for(i = 1; i < n_size; i++) {
        n_temp = pn_indx[i];
        j = i;
        while(j > 0 && pn_x[n_temp] > pn_x[pn_indx[j-1]]) {
            pn_indx[j] = pn_indx[j-1];
            j--;
        }
        pn_indx[j] = n_temp;
    }
}
