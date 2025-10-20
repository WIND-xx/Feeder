// components/at_4g/at_4g.c

#include "at_4g.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/task.h"
#include <string.h>

static const char *TAG = "AT_4G";

#define UART_PORT UART_NUM_1

// 全局 AT 结果状态（仅本模块可见）
static ATResult_TypeDef  s_at_result = 0;
static SemaphoreHandle_t s_at_mutex = NULL;

// ------------------ 内部辅助函数 ------------------

int at_4g_send_raw(const char *data)
{
    if (!data) return -1;
    ESP_LOGI(TAG, "[AT Send]: %d, %s", strlen(data), data);
    int ret = uart_write_bytes(UART_PORT, data, strlen(data));
    if (ret < 0)
    {
        ESP_LOGE(TAG, "UART send failed");
    }
    return ret;
}

// ------------------ 对外 API ------------------

void at_4g_init(void)
{
    if (s_at_mutex == NULL)
    {
        s_at_mutex = xSemaphoreCreateMutex();
        if (!s_at_mutex)
        {
            ESP_LOGE(TAG, "Failed to create AT mutex");
        }
        s_at_result = 0; // 初始化状态
    }
}

void at_4g_send_cmd_wait(const char *command, uint8_t wait_100ms, uint8_t retry, ATResult_TypeDef expected_flag)
{
    if (!s_at_mutex || !command)
    {
        ESP_LOGE(TAG, "AT module not initialized or invalid command");
        return;
    }

    // 清除期望标志
    at_4g_clear_result(expected_flag);

    for (uint8_t i = 0; i < retry; i++)
    {
        at_4g_send_raw(command);
        vTaskDelay(wait_100ms * 100 / portTICK_PERIOD_MS);

        if (at_4g_check_result(expected_flag))
        {
            break;
        }
    }
}

void at_4g_set_result(ATResult_TypeDef flag)
{
    if (s_at_mutex && xSemaphoreTake(s_at_mutex, pdMS_TO_TICKS(100)) == pdTRUE)
    {
        s_at_result |= flag;
        xSemaphoreGive(s_at_mutex);
    }
}

void at_4g_clear_result(ATResult_TypeDef flag)
{
    if (s_at_mutex && xSemaphoreTake(s_at_mutex, pdMS_TO_TICKS(100)) == pdTRUE)
    {
        s_at_result &= ~flag;
        xSemaphoreGive(s_at_mutex);
    }
}

bool at_4g_check_result(ATResult_TypeDef flag)
{
    bool result = false;
    if (s_at_mutex && xSemaphoreTake(s_at_mutex, pdMS_TO_TICKS(100)) == pdTRUE)
    {
        result = (s_at_result & flag) == flag;
        xSemaphoreGive(s_at_mutex);
    }
    return result;
}

SemaphoreHandle_t at_4g_get_mutex(void)
{
    return s_at_mutex;
}
