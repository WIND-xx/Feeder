/**
 * @file sg90.h
 * @author LiuYang (new0youth@qq.com)
 * @brief
 * @version 1.0
 * @date 2024-05-27
 *
 * @copyright Copyright (c) 2023
 *
 */
#ifndef __SG90_H
#define __SG90_H
#include "stdbool.h"
#include "stdint.h"
extern uint8_t sg90_plan_close;
void           sg90_init(void);
bool           sg90_angle(uint8_t angle);

#endif
