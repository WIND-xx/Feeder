/**
 * @file hx711.c
 * @author LiuYang (new0youth@qq.com)
 * @brief
 * @version 1.0
 * @date 2023-06-02
 *
 * @copyright Copyright (c) 2023
 *
 */
#include "common.h"
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/uart.h"
#include "esp_log.h"
// 设置接收方接收的连续和相同字符的数目，它定义了一个UART模式
#define PATTERN_CHR_NUM (3)
#define BUF_SIZE        (1024)
static const char   *TAG = "UART_4G";
static QueueHandle_t uart1_queue;
static uint8_t       compare_private_temp[64] = {0};
static uint8_t       mqtt_para_flag = 0;
char                 mqtt_para_init[64] = {0};
ATResult_TypeDef     GM196_ATResult;

void send_4g(char *data)
{
    ESP_LOGI(TAG, "[UART Send]:%d,%s", strlen(data), data);
    uart_write_bytes(UART_NUM_1, (const char *)data, strlen(data));
}
/**
 * @brief 向4G模组发送或命令
 * @param command 需要发送的命令，需要携带\r\n
 * @param wait 发送单次指令的等待时间(单位每100ms)
 * @param retry 需要重发的次数
 * @param flag 需要判断的标志位
 */
void send_4g_cmd_check(char *command, uint8_t wait, uint8_t retry, ATResult_TypeDef check)
{
    uint16_t tryCnt = 0;
    GM196_ATResult &= ~check;
    while (tryCnt < retry && (GM196_ATResult & check) != check)
    {
        send_4g(command);
        tryCnt++;
        for (uint8_t x = 0; x < wait; x++)
        {
            vTaskDelay(1000 / portTICK_PERIOD_MS);
        }
    }
}

void parse_uart_data(char *data, uint8_t length)
{
    if (strstr(data, "+REST=\"1\"\r\nOK") != NULL)
    {
        ESP_LOGI(TAG, "4G模组已重启,正在初始化......");
    }

#if MODE_4G == 0
    if (strstr(data, "MQTT_CONNECT:mqtt.jxwserver.work:1883") != NULL)
    {
        mqtt_connect_flag = 1;
        ESP_LOGI(TAG, "4G模组已连接MQTT!");
    }
#elif MODE_4G == 1
    if (strstr(data, "+MQTTCON:\"mqtt.jxwserver.work:1883\"") != NULL)
    {
        mqtt_connect_flag = 1;
        ESP_LOGI(TAG, "4G模组已连接MQTT!");
    }
#endif

    if (strstr(data, "+MQTT=\"F") != NULL) // 必须以+MQTT="F开头
    {
        mqtt_para_flag++;
        if (strstr(data, (char *)compare_private_temp) != NULL && (strlen((char *)compare_private_temp) >= 5) &&
            (mqtt_connect_flag == 1))
        {
            mqtt_private_flag = 1; // 只有当MQTT连接，且连接参数存在clientid和userid(设备名和用户名相同)
            ESP_LOGI(TAG, "4G模组连接的为私有MQTT!!!");
        }
        else if (strstr(data, mqtt_para_init) != NULL) // 连接参数为Feed-4G-xx,说明并未配网
        {
            GM196_ATResult |= AT_MQTT_INT;
            mqtt_para_flag++;
        }
        else // 待测试
        {
            mqtt_para_flag++;
        }
    }

    if (strstr(data, "+MQPUB=\"1\",\"2\",\"4\",\"jxw/v1/d0/FD_") != NULL)
    {
        ESP_LOGI(TAG, "4G-MQTT推送参数正确!!!");
        mqtt_pub_flag = 1;
    }
    if (strstr(data, "+MQSUB=\"1\",\"2\",\"4\",\"jxw/v1/d0/FD_") != NULL)
    {
        ESP_LOGI(TAG, "4G-MQTT订阅参数正确!!!");
        mqtt_sub_flag = 1;
    }

    if (strstr(data, "MQTT:DISCONNECT") != NULL)
    {
        mqtt_connect_flag = 0;
        ESP_LOGW(TAG, "4G-MQTT离线!!!!");
    }

    if (strstr(data, "+FACTORYSET=\"1\"") != NULL)
    {
        GM196_ATResult |= AT_FACT_SET;
    }

    if (strstr(data, "+DTUTASK=\"0\",\"20\"") != NULL)
    {
        GM196_ATResult |= AT_DTU_TASK;
    }

    if (strstr(data, "+MQTTIP=\"mqtt.jxwserver.work\",\"1883\"") != NULL)
    {
        GM196_ATResult |= AT_MQIP_INT;
    }
}
static void uart_event_task(void *pvParameters)
{
    uart_event_t event;
    size_t       buffered_size;
    uint8_t     *dtmp = (uint8_t *)malloc(BUF_SIZE);
    for (;;)
    {
        // Waiting for UART event.
        if (xQueueReceive(uart1_queue, (void *)&event, portMAX_DELAY))
        {
            bzero(dtmp, BUF_SIZE);
            // ESP_LOGI(TAG, "uart[%d] event:", UART_NUM_1);
            switch (event.type)
            {
                // Event of UART receving data
                /*We'd better handler data event fast, there would be much more data events than
                other types of events. If we take too much time on data event, the queue might
                be full.*/
                case UART_DATA:
                    uart_read_bytes(UART_NUM_1, dtmp, event.size, portMAX_DELAY);
                    ESP_LOGI(TAG, "[UART Recv]:%d,%s", event.size, dtmp);
                    if (strstr((char *)dtmp, "\"method\"") != NULL)
                    {
                        parse_data((char *)dtmp, event.size);
                    }
                    else
                    {
                        parse_uart_data((char *)dtmp, event.size);
                    }
                    break;
                // Event of HW FIFO overflow detected
                case UART_FIFO_OVF:
                    ESP_LOGI(TAG, "hw fifo overflow");
                    // If fifo overflow happened, you should consider adding flow control for your application.
                    // The ISR has already reset the rx FIFO,
                    // As an example, we directly flush the rx buffer here in order to read more data.
                    uart_flush_input(UART_NUM_1);
                    xQueueReset(uart1_queue);
                    break;
                // Event of UART ring buffer full
                case UART_BUFFER_FULL:
                    ESP_LOGI(TAG, "ring buffer full");
                    // If buffer full happened, you should consider encreasing your buffer size
                    // As an example, we directly flush the rx buffer here in order to read more data.
                    uart_flush_input(UART_NUM_1);
                    xQueueReset(uart1_queue);
                    break;
                // Event of UART RX break detected
                case UART_BREAK:
                    ESP_LOGI(TAG, "uart rx break");
                    break;
                // Event of UART parity check error
                case UART_PARITY_ERR:
                    ESP_LOGI(TAG, "uart parity error");
                    break;
                // Event of UART frame error
                case UART_FRAME_ERR:
                    ESP_LOGI(TAG, "uart frame error");
                    break;
                // UART_PATTERN_DET
                case UART_PATTERN_DET:
                    uart_get_buffered_data_len(UART_NUM_1, &buffered_size);
                    int pos = uart_pattern_pop_pos(UART_NUM_1);
                    ESP_LOGI(TAG, "[UART PATTERN DETECTED] pos: %d, buffered size: %d", pos, buffered_size);
                    if (pos == -1)
                    {
                        // There used to be a UART_PATTERN_DET event, but the pattern position queue is full so that it
                        // can not record the position. We should set a larger queue size. As an example, we directly
                        // flush the rx buffer here.
                        uart_flush_input(UART_NUM_1);
                    }
                    else
                    {
                        uart_read_bytes(UART_NUM_1, dtmp, pos, 100 / portTICK_PERIOD_MS);
                        uint8_t pat[PATTERN_CHR_NUM + 1];
                        memset(pat, 0, sizeof(pat));
                        uart_read_bytes(UART_NUM_1, pat, PATTERN_CHR_NUM, 100 / portTICK_PERIOD_MS);
                        ESP_LOGI(TAG, "read data: %s", dtmp);
                        ESP_LOGI(TAG, "read pat : %s", pat);
                    }
                    break;
                // Others
                default:
                    ESP_LOGI(TAG, "uart event type: %d", event.type);
                    break;
            }
        }
    }
    free(dtmp);
    dtmp = NULL;
    vTaskDelete(NULL);
}

static void init_4g_task(void *pvParameters)
{
    sprintf((char *)compare_private_temp, "+MQTT=\"%s\",\"%s\",", config_net_info.devicename,
            config_net_info.devicename);
    ESP_LOGI(TAG, "检测MQTT参数是否以下开头:%s", compare_private_temp);
    sprintf((char *)mqtt_para_init, "+MQTT=\"Feed-4G-%ld\",\"\",\"\"", esp_random());

    printf("-------重启4G模块!!!-------\r\n");
    send_4g("AT+REST\r\n");                     // 确保初始化
    vTaskDelay(23 * 1000 / portTICK_PERIOD_MS); // 等待一下MQTT连接

    send_4g("AT+MQTT?\r\n"); // 查询MQTT参数
    vTaskDelay(1000 / portTICK_PERIOD_MS);

    if (mqtt_para_flag == 2) // MQTT配置了共有连接参数，未配置私有参数。
    {
        if (strlen(config_net_info.devicepass) >= 6) // 判断是否存在mqtt密钥
        {
            char temp[80] = {0};
            sprintf(temp, "AT+MQTT=\"%s\",\"%s\",\"%s\"", config_net_info.devicename, config_net_info.devicename,
                    config_net_info.devicepass);
            send_4g(temp);
        }
        else
        {
            ESP_LOGE(TAG, "设备未找到MQTT连接密钥,请重新配网!!!");
        }
    }

    send_4g("AT+MQSUB?\r\n"); // 查询MQTT订阅参数
    vTaskDelay(1000 / portTICK_PERIOD_MS);

    send_4g("AT+MQPUB?\r\n"); // 查询MQTT推送参数
    vTaskDelay(1000 / portTICK_PERIOD_MS);

    if (!mqtt_sub_flag)
    {
        ESP_LOGW(TAG, "4G模组订阅主题错误!现在重新配置订阅主题～");
        sub_topic();
    }
    if (!mqtt_pub_flag)
    {
        ESP_LOGW(TAG, "4G模组推送主题错误!现在重新配置推送主题～");
        pub_topic();
    }
    vTaskDelete(NULL);
}
void init_uart(void)
{
    // 设置串口日志等级
    esp_log_level_set(TAG, ESP_LOG_INFO);
    // 配置串口参数 115200，8数据位，无奇偶校验，1停止位，无硬件控制流
    uart_config_t uart_config = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_APB,
    };
    // 安装串口驱动，获取队列
    uart_driver_install(UART_NUM_1, BUF_SIZE * 2, BUF_SIZE * 2, 20, &uart1_queue, 0);
    uart_param_config(UART_NUM_1, &uart_config);

    // 设置串口引脚 (tx rx rts cts)
    uart_set_pin(UART_NUM_1, GPIO_NUM_26, GPIO_NUM_25, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    // Set uart pattern detect function.
    uart_enable_pattern_det_baud_intr(UART_NUM_1, '+', PATTERN_CHR_NUM, 9, 0, 0);
    // Reset the pattern queue length to record at most 20 pattern positions.
    uart_pattern_queue_reset(UART_NUM_1, 20);

    // 创建串口中断事件函数
    xTaskCreate(uart_event_task, "uart_event_task", 2048, NULL, 12, NULL);
    // 创建4G初始化及检测函数 开启一个独立线程来配置MQTT，不影响其他初始化操作
    xTaskCreate(init_4g_task, "4G init task", 2048, NULL, 12, NULL);
}
