/**
 * @file mqtt_tools.c
 * @author LiuYang (new0youth@qq.com)
 * @brief MQTT通信工具模块实现
 * @version 1.2
 * @date 2025-10-20
 *
 * @copyright Copyright (c) 2025
 */

#include "mqtt_tools.h"
#include "cJSON.h"
#include "common.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* ------------------ 配置宏 ------------------ */

#define MQTT_TASK_STACK_SIZE     (4096)
#define MQTT_TASK_PRIORITY       (6)
#define MQTT_CLAIM_INTERVAL_MS   (5000)
#define MQTT_MAX_CLAIM_ATTEMPTS  (5)
#define MQTT_RESTART_DELAY_COUNT (24 * 5) // 24 * 5 * 2s = 4分钟
#define MQTT_LED_BLINK_INTERVAL  (250)
#define MQTT_LED_BLINK_TIMES     (6)
#define MQTT_TOPIC_MAX_LEN       (80)  // 留足余量
#define MQTT_MSG_MAX_LEN         (128) // JSON 可能较长

/* ------------------ 全局变量 ------------------ */

// 外部可见状态标志
uint8_t mqtt_connect_flag = 0;
uint8_t mqtt_private_flag = 0;
uint8_t mqtt_sub_flag = 0;
uint8_t mqtt_pub_flag = 0;

uint32_t feed_mqtt_id = 0;

static const char *TAG = "MQTT_PRIVATE";

/* ------------------ 前向声明 ------------------ */

static void mqtt_init_task(void *pvParameters);
static void mqtt_send_task(void *pvParameters);
static void mqtt_disconnect_task(void *pvParameters);

/* ------------------ 工具函数 ------------------ */

void mqtt_publish(const char *send_data)
{
    if (!mqtt_private_flag)
    {
        ESP_LOGW(TAG, "MQTT未连接私有服务器，消息丢弃");
        return;
    }
    if (send_data == NULL)
    {
        ESP_LOGE(TAG, "尝试发布空消息");
        return;
    }
    send_4g((char *)send_data); // send_4g 接受 char*，此处强转（因接口历史原因）
}

void replay_cloud(const char *action, uint16_t code, long msg_id)
{
    if (!action)
    {
        ESP_LOGE(TAG, "replay_cloud: action is NULL");
        return;
    }

    char temp[MQTT_MSG_MAX_LEN];
    int  len =
        snprintf(temp, sizeof(temp), "{\"method\":\"%s\",\"status\":%d,\"msg_id\":%ld}\r\n", action, code, msg_id);
    if (len < 0 || len >= (int)sizeof(temp))
    {
        ESP_LOGE(TAG, "replay_cloud: message too long");
        return;
    }
    mqtt_publish(temp);
}

void app_feed_timeout(uint16_t speed)
{
    char temp[MQTT_MSG_MAX_LEN];
    int  len;
    if (speed != 0)
    {
        len = snprintf(temp, sizeof(temp), "{\"method\":\"app_feed\",\"speed\":%d}\r\n", speed);
    }
    else
    {
        len = snprintf(temp, sizeof(temp), "{\"method\":\"app_feed\",\"speed\":%d,\"msg_id\":%" PRIu32 "}\r\n", speed,
                       feed_mqtt_id);
    }
    if (len > 0 && len < (int)sizeof(temp))
    {
        mqtt_publish(temp);
    }
    else
    {
        ESP_LOGE(TAG, "app_feed_timeout: message build failed");
    }
}

void replay_keyfeed(uint16_t speed)
{
    char temp[MQTT_MSG_MAX_LEN];
    int  len;
    if (speed != 0)
    {
        len = snprintf(temp, sizeof(temp), "{\"method\":\"key_feed\",\"speed\":%d}\r\n", speed);
    }
    else
    {
        len = snprintf(temp, sizeof(temp), "{\"method\":\"key_feed\",\"speed\":%d,\"msg_id\":%" PRIu32 "}\r\n", speed,
                       feed_mqtt_id);
    }
    if (len > 0 && len < (int)sizeof(temp))
    {
        mqtt_publish(temp);
    }
    else
    {
        ESP_LOGE(TAG, "replay_keyfeed: message build failed");
    }
}

void sub_topic(void)
{
    char cmd[MQTT_TOPIC_MAX_LEN];
    int  len = snprintf(cmd, sizeof(cmd), "AT+MQSUB=\"1\",\"1\",\"4\",\"jxw/v1/d0/%s/data_down\"\r\n",
                        config_net_info.devicename);
    if (len > 0 && len < (int)sizeof(cmd))
    {
        send_4g(cmd);
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    else
    {
        ESP_LOGE(TAG, "sub_topic: command too long");
    }
}

void pub_topic(void)
{
    char cmd[MQTT_TOPIC_MAX_LEN];
    int  len = snprintf(cmd, sizeof(cmd), "AT+MQPUB=\"1\",\"1\",\"4\",\"jxw/v1/d0/%s/data_up\"\r\n",
                        config_net_info.devicename);
    if (len > 0 && len < (int)sizeof(cmd))
    {
        send_4g(cmd);
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    else
    {
        ESP_LOGE(TAG, "pub_topic: command too long");
    }
}

/* ------------------ JSON 解析 ------------------ */
int parse_data(const char *data, int data_len)
{
    if (!data || data_len <= 0)
    {
        ESP_LOGE(TAG, "parse_data: 输入参数无效");
        return 0;
    }

    cJSON *root = cJSON_ParseWithLength(data, data_len);
    if (!root)
    {
        ESP_LOGE(TAG, "JSON解析失败: %s", cJSON_GetErrorPtr());
        return 0;
    }

    uint32_t msg_id = 0;
    cJSON   *msg_id_item = cJSON_GetObjectItem(root, "msg_id");
    if (msg_id_item && cJSON_IsNumber(msg_id_item))
    {
        msg_id = (uint32_t)msg_id_item->valueint;
    }

    cJSON *method_item = cJSON_GetObjectItem(root, "method");
    if (!method_item || !cJSON_IsString(method_item) || !method_item->valuestring)
    {
        ESP_LOGE(TAG, "parse_data: 缺少或无效的method参数");
        cJSON_Delete(root);
        return 0;
    }

    const char *method = method_item->valuestring;
    int ret = 0;

    if (strcmp(method, "init") == 0)
    {
        cJSON *pwd = cJSON_GetObjectItem(root, "password");
        if (pwd && cJSON_IsString(pwd) && pwd->valuestring)
        {
            strncpy(config_net_info.devicepass, pwd->valuestring, sizeof(config_net_info.devicepass) - 1);
            config_net_info.devicepass[sizeof(config_net_info.devicepass) - 1] = '\0';
            replay_cloud("init", 200, msg_id);
            net_to_nvs();
            restart();
            ret = 1;
        }
        else
        {
            ESP_LOGE(TAG, "parse_data: init命令缺少或无效的password参数");
            replay_cloud("init", 400, msg_id);
        }
    }
    else if (strcmp(method, "app_feed") == 0)
    {
        feed_mqtt_id = msg_id;
        cJSON *speed_item = cJSON_GetObjectItem(root, "speed");
        if (!speed_item)
        {
            ESP_LOGW(TAG, "app_feed命令缺少speed参数");
            replay_cloud("app_feed", 400, msg_id);
        }
        else
        {
            int speed = -1;
            // 兼容数字类型和字符串类型
            if (cJSON_IsNumber(speed_item))
            {
                speed = speed_item->valueint;
            }
            else if (cJSON_IsString(speed_item) && speed_item->valuestring)
            {
                speed = atoi(speed_item->valuestring);
            }

            // 验证速度参数有效性（0-3）
            if (speed < 0 || speed > 3)
            {
                ESP_LOGW(TAG, "speed值无效: %d, 有效范围0-3", speed);
                replay_cloud("app_feed", 400, msg_id);
            }
            else
            {
                if (speed != 0)
                {
                    moto_mode = APP_MODE;
                    if (set_moto(speed))
                    {
                        feed_time = 0;
                        ESP_LOGI(TAG, "APP远程喂食启动，速度: %d，消息ID: %ld", speed, msg_id);
                        replay_cloud("app_feed", 200, msg_id);
                        ret = 1;
                    }
                    else
                    {
                        ESP_LOGE(TAG, "启动APP远程喂食失败，速度: %d", speed);
                        replay_cloud("app_feed", 400, msg_id);
                    }
                }
                else
                {
                    moto_mode = NOT_MODE;
                    if (set_moto(0))
                    {
                        ESP_LOGI(TAG, "APP远程喂食停止，消息ID: %ld", msg_id);
                        replay_cloud("app_feed", 200, msg_id);
                        ret = 1;
                    }
                    else
                    {
                        ESP_LOGE(TAG, "停止APP远程喂食失败");
                        replay_cloud("app_feed", 400, msg_id);
                    }
                }
            }
        }
    }
    else if (strcmp(method, "key_feed") == 0)
    {
        feed_mqtt_id = msg_id;
        ESP_LOGI(TAG, "收到按键喂食命令，消息ID: %ld", msg_id);
        ret = 1;
    }
    else if (strcmp(method, "weight_zero") == 0)
    {
        change_hx711_std();
        replay_cloud("weight_zero", 200, msg_id);
        ESP_LOGI(TAG, "重量校准归零完成，消息ID: %ld", msg_id);
        ret = 1;
    }
    else if (strcmp(method, "weight_calib") == 0)
    {
        cJSON *calib = cJSON_GetObjectItem(root, "calibration");
        if (calib && cJSON_IsNumber(calib) && calib->valueint != 0)
        {
            calibration_hx711(calib->valueint);
            replay_cloud("weight_calib", 200, msg_id);
            ESP_LOGI(TAG, "重量系数校准完成，系数: %d，消息ID: %ld", calib->valueint, msg_id);
            ret = 1;
        }
        else
        {
            ESP_LOGW(TAG, "weight_calib命令缺少或无效的calibration参数");
            replay_cloud("weight_calib", 400, msg_id);
        }
    }
    else if (strcmp(method, "max_feed") == 0)
    {
        cJSON *dur = cJSON_GetObjectItem(root, "duration");
        if (dur && cJSON_IsNumber(dur) && dur->valueint != 0)
        {
            feedmax_to_nvs(dur->valueint);
            feed_max = dur->valueint;
            replay_cloud("max_feed", 200, msg_id);
            ESP_LOGI(TAG, "最大喂食时长设置完成，时长: %d秒，消息ID: %ld", dur->valueint, msg_id);
            ret = 1;
        }
        else
        {
            ESP_LOGW(TAG, "max_feed命令缺少或无效的duration参数");
            replay_cloud("max_feed", 400, msg_id);
        }
    }
    else if (strcmp(method, "factory_reset") == 0)
    {
        replay_cloud("factory_reset", 200, msg_id);
        ESP_LOGI(TAG, "执行恢复出厂设置，消息ID: %ld", msg_id);
        factory_reset();
        restart();
        ret = 1;
    }
    else if (strcmp(method, "ota") == 0)
    {
        cJSON *url = cJSON_GetObjectItem(root, "url");
        if (url && cJSON_IsString(url) && url->valuestring)
        {
            strncpy(ota_url, url->valuestring, sizeof(ota_url) - 1);
            ota_url[sizeof(ota_url) - 1] = '\0';
            replay_cloud("ota", 200, msg_id);
            ESP_LOGI(TAG, "开始OTA升级，URL: %s，消息ID: %ld", url->valuestring, msg_id);
            esp32_ota();
            ret = 1;
        }
        else
        {
            ESP_LOGW(TAG, "ota命令缺少或无效的url参数");
            replay_cloud("ota", 400, msg_id);
        }
    }
    else
    {
        ESP_LOGW(TAG, "parse_data: 不支持的命令方法: %s", method);
        replay_cloud(method, 400, msg_id);
    }

    cJSON_Delete(root);
    return ret;
}
/* ------------------ 任务实现 ------------------ */

static void mqtt_send_task(void *pvParameters)
{
    vTaskDelay(pdMS_TO_TICKS(5000)); // 等待传感器初始化
    ESP_LOGI(TAG, "MQTT sensor data task started");

    for (;;)
    {
        aht20_data_t aht20_data;
        if (xQueueReceive(aht20_queue, &aht20_data, 0) == pdTRUE)
        {
            cJSON *root = cJSON_CreateObject();
            if (!root)
            {
                ESP_LOGE(TAG, "Failed to create JSON object");
                vTaskDelay(pdMS_TO_TICKS(1000));
                continue;
            }

            cJSON_AddNumberToObject(root, "water_temp", water_temperature);
            cJSON_AddStringToObject(root, "inside_temp", aht20_data.temperature);
            cJSON_AddStringToObject(root, "inside_humi", aht20_data.humidity);
            cJSON_AddNumberToObject(root, "weight_g", weight_data);

            char *json_str = cJSON_PrintUnformatted(root);
            cJSON_Delete(root);

            if (json_str)
            {
                size_t len = strlen(json_str);
                if (len + 3 < MQTT_MSG_MAX_LEN)
                { // +3 for "\r\n\0"
                    char *msg = malloc(len + 3);
                    if (msg)
                    {
                        strcpy(msg, json_str);
                        strcat(msg, "\r\n");
                        mqtt_publish(msg);
                        free(msg);
                    }
                    free(json_str);
                }
                else
                {
                    ESP_LOGE(TAG, "Sensor data too long");
                    free(json_str);
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}

static void mqtt_disconnect_task(void *pvParameters)
{
    uint16_t disconnect_count = 0;
    for (;;)
    {
        if (!mqtt_connect_flag)
        {
            disconnect_count++;
            // LED 闪烁提示
            for (uint8_t i = 0; i < MQTT_LED_BLINK_TIMES; i++)
            {
                gpio_set_level(NETING_LED, 0);
                vTaskDelay(pdMS_TO_TICKS(MQTT_LED_BLINK_INTERVAL));
                gpio_set_level(NETING_LED, 1);
                vTaskDelay(pdMS_TO_TICKS(MQTT_LED_BLINK_INTERVAL));
            }

            if (disconnect_count >= MQTT_RESTART_DELAY_COUNT)
            {
                ESP_LOGE(TAG, "MQTT disconnected too long, restarting...");
                restart();
            }
        }
        else
        {
            disconnect_count = 0;
        }
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}

static void mqtt_init_task(void *pvParameters)
{
    uint16_t claim_attempts = 0;
    TickType_t last_mqtt_check = 0;
    const TickType_t mqtt_check_interval = pdMS_TO_TICKS(3000);
    
    for (;;)
    {
        // 检查是否已连接私有MQTT
        if (mqtt_private_flag)
        {
            ESP_LOGI(TAG, "MQTT私有服务器连接成功");
            gpio_set_level(NETING_LED, 0); // 常亮表示连接成功
            sys_current_state = STATE_NORMAL_OPERATION;
            xSemaphoreGive(g_state_switch_sem);
            vTaskDelete(NULL);
        }

        // 检查是否需要重试间隔
        if (xTaskGetTickCount() - last_mqtt_check < mqtt_check_interval)
        {
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }
        last_mqtt_check = xTaskGetTickCount();

        // 判断是否具备连接条件
        if (strlen(config_net_info.devicepass) >= 6)
        {
            // 尝试连接私有 MQTT
            ESP_LOGI(TAG, "尝试连接私有MQTT服务器...");
            printf_4g("AT+MQTT=\"%s\",\"%s\",\"%s\"\r\n", 
                     config_net_info.devicename, 
                     config_net_info.devicename,
                     config_net_info.devicepass);
            vTaskDelay(pdMS_TO_TICKS(500));
            send_4g("AT+MQTT?\r\n");
            vTaskDelay(pdMS_TO_TICKS(500));
        }
        else
        {
            // 申领设备
            if (claim_attempts == 0)
            {
                ESP_LOGI(TAG, "设备未配置，开始申领流程...");
            }
            
            claim_attempts++;
            ESP_LOGI(TAG, "发送设备申领请求 (第 %u/%u 次)", 
                    claim_attempts, MQTT_MAX_CLAIM_ATTEMPTS);
            
            send_4g("{\"method\":\"init\"}\r\n");
            
            // 检查是否超过最大尝试次数
            if (claim_attempts >= MQTT_MAX_CLAIM_ATTEMPTS)
            {
                ESP_LOGE(TAG, "设备申领失败 %d 次，系统重启中...", claim_attempts);
                restart();
            }
            
            vTaskDelay(pdMS_TO_TICKS(MQTT_CLAIM_INTERVAL_MS));
        }
    }
}

/* ------------------ 初始化入口 ------------------ */

// 仅创建连接初始化任务（用于连接私有 MQTT）
void mqtt_connect_private(void)
{
    xTaskCreate(mqtt_init_task, "mqtt_init", MQTT_TASK_STACK_SIZE, NULL, 10, NULL);
}

// 仅创建数据发送和断连检测任务（需确保传感器已初始化！）
void mqtt_start_data_tasks(void)
{
    xTaskCreate(mqtt_send_task, "mqtt_send", MQTT_TASK_STACK_SIZE, NULL, 10, NULL);
    xTaskCreate(mqtt_disconnect_task, "mqtt_disconn", MQTT_TASK_STACK_SIZE, NULL, 10, NULL);
}