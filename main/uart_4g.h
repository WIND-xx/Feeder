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

typedef enum
{
    AT_OK = 1,
    AT_FACT_SET = 1 << 1,
    AT_DTU_TASK = 1 << 2,
    AT_MQTT_INT = 1 << 3,
    AT_MQIP_INT = 1 << 4,
} ATResult_TypeDef;
extern ATResult_TypeDef GM196_ATResult;

extern char mqtt_para_init[64];

int  send_4g(char *data);
void send_4g_cmd_check(char *command, uint8_t wait, uint8_t retry, ATResult_TypeDef check);
void printf_4g(const char *format, ...);
void init_uart(void);

#endif
