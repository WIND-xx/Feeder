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

int at_4g_send_raw(const char *data, size_t length)
{
    if (!data) return -1;
    
    // 输出原始数据
    // ESP_LOG_BUFFER_HEX_LEVEL(TAG, data, length, ESP_LOG_INFO);
    ESP_LOGI(TAG, "[AT Send]: %d, %s", length, data);
    
    int ret = uart_write_bytes(UART_PORT, data, length);
    if (ret < 0)
    {
        ESP_LOGE(TAG, "UART send failed");
    }
    return ret;
}

int at_4g_send_formatted(const char *format, ...)
{
    if (!format) return -1;
    
    va_list args;
    va_start(args, format);
    
    // 计算格式化后字符串的长度
    int len = vsnprintf(NULL, 0, format, args);
    va_end(args);
    
    if (len <= 0) return -1;
    
    // 分配缓冲区
    char *buffer = malloc(len + 1);
    if (!buffer) return -1;
    
    // 格式化字符串
    va_start(args, format);
    vsnprintf(buffer, len + 1, format, args);
    va_end(args);
    
    // 输出格式化后的数据
    ESP_LOGI(TAG, "[AT Send]: %d, %s", len, buffer);
    
    // 发送数据
    int ret = uart_write_bytes(UART_PORT, buffer, len);
    if (ret < 0)
    {
        ESP_LOGE(TAG, "UART send failed");
    }
    
    free(buffer);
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
        at_4g_send_raw(command, strlen(command));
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
