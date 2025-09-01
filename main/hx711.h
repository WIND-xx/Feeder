/**
 * @file hx711.h
 * @author LiuYang (new0youth@qq.com)
 * @brief
 * @version 1.0
 * @date 2023-06-02
 *
 * @copyright Copyright (c) 2023
 *
 */
#ifndef __HX711_
#define __HX711_
#include "common.h"
typedef enum HX711_GAIN
{
    eGAIN_128 = 1,
    eGAIN_32 = 2,
    eGAIN_64 = 3
} hx711_gain;
#define HIGH           1
#define LOW            0
#define CLOCK_DELAY_US 20
extern int32_t weight_data; // 单位克
// 返回值为读取的AD原始值。
unsigned long hx711_read(void);       // 读取一次hx711值
uint32_t      filter_read(int times); // 中值滤波 丢掉前两个和最后两个数据。times
void          change_hx711_std(void); // 去皮、归零
void          calibration_hx711(int data);
// 初始化HX711 增益:128或64通道A;通道B的增益系数只有32
void weight_init(void);

#endif
