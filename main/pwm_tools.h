/**
 * @file pwm.h
 * @author LiuYang (new0youth@qq.com)
 * @brief
 * @version 1.0
 * @date 2023-03-10
 *
 * @copyright Copyright (c) 2023
 *
 */
#ifndef __PWM_H
#define __PWM_H
#include "common.h"
void close_dianji_1(void);
bool set_moto(uint32_t data);
int  get_moto(void);
void pwm_init(void);

#endif
