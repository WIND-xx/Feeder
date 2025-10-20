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
#ifndef __UART_4G_H
#define __UART_4G_H
#include "common.h"

extern char mqtt_para_init[64];

int  send_4g(char *data);
void printf_4g(const char *format, ...);
void init_uart(void);

#endif
