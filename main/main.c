/**
 * @file main.c
 * @author ChenGaoxin (3180200199@qq.com)
 * @brief
 * @version 0.1
 * @date 2025-10-20
 *
 * @copyright Copyright (c) 2025
 *
 */
#include "common.h"
#include "driver/gpio.h"
#include "esp32_sys_nvs.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/projdefs.h"
#include "freertos/task.h"
#include "mqtt_tools.h"
#include "uart_4g.h"

static const char *TAG = "main_app";

// 全局状态变量
system_state_t    sys_current_state = STATE_INITIALIZATION;
SemaphoreHandle_t g_state_switch_sem = NULL;

uint8_t           moto_status = LEISURE;
uint8_t           moto_mode = NOT_MODE;
SemaphoreHandle_t i2c_mutex = NULL;

/**
 * @brief 系统主状态机
 */
void app_main(void)
{
    // 创建状态切换信号量（初始为0，需由其他任务 give）
    g_state_switch_sem = xSemaphoreCreateBinary();
    if (!g_state_switch_sem)
    {
        ESP_LOGE(TAG, "Failed to create state switch semaphore");
        restart();
    }

    ESP_LOGI(TAG, "System starting...");

    for (;;)
    {
        switch (sys_current_state)
        {
            case STATE_INITIALIZATION: {
                ESP_LOGI(TAG, "=== STATE: INITIALIZATION ===");
                esp32_board_init(); // NVS, 设备名生成
                watchdog_monitor(); // 看门狗 & 投食限制
                nvs_to_net();       // 从 NVS 加载网络配置
                pwm_init();
                key_init();
                ina226_task_init();
                init_uart();
                vTaskDelay(pdMS_TO_TICKS(3000)); // 等待 4G 模块启动完成
                // 根据是否已配网决定下一步
                if (strlen(config_net_info.devicepass) >= 6)
                {
                    ESP_LOGI(TAG, "Private MQTT credentials found, skip BLE");
                    sys_current_state = STATE_4G_CONNECT_PRIVATE;
                }
                else
                {
                    ESP_LOGI(TAG, "No private credentials, connect public MQTT first");
                    sys_current_state = STATE_4G_CONNECT_PUBLIC;
                }
                break;
            }

            case STATE_4G_CONNECT_PUBLIC: {
                ESP_LOGI(TAG, "=== STATE: CONNECT PUBLIC MQTT ===");
                connect_pub_mqtt(); // 连接公共 MQTT 服务器
                vTaskDelay(pdMS_TO_TICKS(1000));
                printf_4g("AT+MQTT?\r\n");
                // 等待连接成功（带超时）
                uint32_t timeout = 0;
                while (!mqtt_connect_flag && timeout < 30)
                { // 最多等待 30 秒
                    vTaskDelay(pdMS_TO_TICKS(1000));
                    timeout++;
                }

                if (mqtt_connect_flag)
                {
                    ESP_LOGI(TAG, "Public MQTT connected successfully");
                    sys_current_state = STATE_BLE_PROVISIONING;
                }
                else
                {
                    ESP_LOGE(TAG, "Public MQTT connection timeout, retrying...");
                    vTaskDelay(pdMS_TO_TICKS(2000));
                    // 不跳出循环，继续重试（状态不变）
                }
                break;
            }

            case STATE_BLE_PROVISIONING: {
                ESP_LOGI(TAG, "=== STATE: BLE PROVISIONING ===");
                esp32_ble_init(); // 启动蓝牙配网服务

                // 等待配网完成（BLE 回调中会 give 信号量）
                if (xSemaphoreTake(g_state_switch_sem, pdMS_TO_TICKS(120000)) == pdTRUE)
                {
                    ESP_LOGI(TAG, "BLE provisioning completed");
                    sys_current_state = STATE_4G_CONNECT_PRIVATE;
                }
                else
                {
                    ESP_LOGW(TAG, "BLE provisioning timeout, restarting");
                    sys_current_state = STATE_ERROR_RECOVERY;
                }
                break;
            }

            case STATE_4G_CONNECT_PRIVATE: {
                ESP_LOGI(TAG, "=== STATE: CONNECT PRIVATE MQTT ===");
                mqtt_connect_private();

                // 等待私有 MQTT 连接成功（超时 60 秒）
                if (xSemaphoreTake(g_state_switch_sem, pdMS_TO_TICKS(60000)) == pdTRUE)
                {
                    ESP_LOGI(TAG, "Private MQTT connected");
                    sys_current_state = STATE_NORMAL_OPERATION;
                }
                else
                {
                    ESP_LOGE(TAG, "Private MQTT connection timeout");
                    sys_current_state = STATE_ERROR_RECOVERY;
                }
                break;
            }

            case STATE_NORMAL_OPERATION: {
                ESP_LOGI(TAG, "=== STATE: NORMAL OPERATION ===");
                ds18b20_init();
                aht20_init();
                hx711_init();
                mqtt_start_data_tasks();
                // 等待异常事件（如断连超时、OTA、恢复出厂等会触发状态切换）
                if (xSemaphoreTake(g_state_switch_sem, portMAX_DELAY) == pdTRUE)
                {
                    ESP_LOGI(TAG, "Received state switch request");
                    // 下一状态由其他任务设置（如 mqtt_disconnect_task 触发 restart）
                    // 或由 parse_data 中 factory_reset 触发
                }
                break;
            }

            case STATE_ERROR_RECOVERY: {
                ESP_LOGE(TAG, "=== STATE: ERROR RECOVERY ===");
                ESP_LOGE(TAG, "System entering recovery mode, restarting in 5s...");
                vTaskDelay(pdMS_TO_TICKS(5000));
                sys_current_state = STATE_INITIALIZATION;
                restart();
                break;
            }

            default:
                ESP_LOGE(TAG, "Unknown state: %d, restarting", (int)sys_current_state);
                restart();
                break;
        }

        // 避免状态机过于频繁轮询（除阻塞状态外）
        if (sys_current_state != STATE_NORMAL_OPERATION && sys_current_state != STATE_BLE_PROVISIONING &&
            sys_current_state != STATE_4G_CONNECT_PRIVATE)
        {
            vTaskDelay(pdMS_TO_TICKS(500));
        }
    }
}
