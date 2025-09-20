/**
 * @file watchdog.h
 * @author LiuYang (new0youth@qq.com)
 * @brief
 * @version 1.0
 * @date 2023-06-08
 *
 * @copyright Copyright (c) 2023
 *
 */
#ifndef __WATCHDOG_H
#define __WATCHDOG_H
#include "stdint.h"
extern uint16_t feed_max; // 限定最长投食时间
void            watchdog_monitor(void);
void            key_init(void);
#endif