/*
 * SPDX-FileCopyrightText: 2010-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */

#include <stdio.h>
#include <inttypes.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_system.h"
#include "monitor_task.h"
#include "aht20_task.h"
#include "ds18b20_task.h"

// 示例：定义全局变量（根据实际类型调整，如int、bool、结构体等）
uint8_t moto_status = 0;     // 初始值根据需求设置
SemaphoreHandle_t i2c_mutex; // i2c_mutex通常是FreeRTOS互斥锁，需后续初始化

void app_main(void)
{
    ina226_task_init();
    aht20_init();
    ds18b20_init();
    for (;;)
    {
        printf("hello world\n");
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
