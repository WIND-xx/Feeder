/**
 * @file mqtt_tools.c
 * @author LiuYang (new0youth@qq.com)
 * @brief MQTT通信工具模块，负责设备与云端的MQTT消息交互
 * @version 1.1
 * @date 2023-03-13
 *
 * @copyright Copyright (c) 2023
 *
 */

/* Private includes ----------------------------------------------------------*/
#include "common.h"
#include <string.h>

/* Private typedef -----------------------------------------------------------*/
/* Private define ------------------------------------------------------------*/
// MQTT配置参数
#define MQTT_TASK_STACK_SIZE     4096
#define MQTT_TASK_PRIORITY       6
#define MQTT_CLAIM_INTERVAL_MS   5000   // 申领间隔时间(ms)
#define MQTT_MAX_CLAIM_ATTEMPTS  5      // 最大申领次数
#define MQTT_RESTART_DELAY_COUNT 24 * 5 // 重启延迟计数(每计数单位2秒)
#define MQTT_LED_BLINK_INTERVAL  250    // LED闪烁间隔(ms)
#define MQTT_LED_BLINK_TIMES     6      // 每次循环闪烁次数
#define MQTT_TOPIC_MAX_LEN       68     // 主题最大长度
#define MQTT_MSG_MAX_LEN         64     // 消息最大长度

/* Private macro -------------------------------------------------------------*/
// 外部可见的状态标志
uint8_t mqtt_connect_flag = 0; // MQTT连接状态(不区分认证状态)
uint8_t mqtt_private_flag = 0; // 4G连接到私有MQTT的状态
uint8_t mqtt_sub_flag = 0;     // MQTT订阅设置状态
uint8_t mqtt_pub_flag = 0;     // MQTT推送设置状态

/****************************MQTT通信变量**************************************/
static const char *TAG = "MQTT_PRIVATE";
uint32_t           feed_mqtt_id = 0; // 投食消息ID

/* Private function prototypes -----------------------------------------------*/
static void mqtt_handle_connected_state(void);
static void mqtt_handle_disconnected_state(void);

/* Private user code ---------------------------------------------------------*/
/*********************************************设备通信相关函数*********************************************/

/**
 * @brief MQTT消息发布函数
 * @param send_data 要发送的数据字符串，NULL将被忽略
 */
void mqtt_publish(char *send_data)
{
    if (!mqtt_private_flag)
    {
        ESP_LOGW(TAG, "数据发送失败: MQTT未连接");
        return;
    }

    if (send_data == NULL)
    {
        ESP_LOGE(TAG, "发送数据为空，取消发布");
        return;
    }

    send_4g(send_data);
}

/**
 * @brief 处理MQTT已连接状态的逻辑
 */
static void mqtt_handle_connected_state(void)
{
    static uint16_t claim_attempts = 0;

    if (mqtt_private_flag)
    {
        claim_attempts = 0;            // 重置申领计数器
        gpio_set_level(NETING_LED, 0); // 私有MQTT连接成功，LED长亮

        // 接收传感器数据
        aht20_data_t aht20_data;
        xQueueReceive(aht20_queue, &aht20_data, 0);

        // 构建JSON消息
        cJSON *send_rpc = cJSON_CreateObject();
        if (send_rpc == NULL)
        {
            ESP_LOGE(TAG, "创建JSON对象失败");
            return;
        }

        cJSON_AddNumberToObject(send_rpc, "water_temp", water_temperature);
        cJSON_AddNumberToObject(send_rpc, "inside_temp", aht20_data.temperature);
        cJSON_AddNumberToObject(send_rpc, "inside_humi", aht20_data.humidity);
        cJSON_AddNumberToObject(send_rpc, "weight_g", weight_data);

        char *send_data = cJSON_PrintUnformatted(send_rpc);
        if (send_data != NULL)
        {
            mqtt_publish(send_data);
            ESP_LOGI(TAG, "发送数据: %s", send_data);
            free(send_data);
        }
        else
        {
            ESP_LOGE(TAG, "JSON序列化失败");
        }

        cJSON_Delete(send_rpc); // 释放JSON对象
    }
    else
    {
        // 未连接私有MQTT，执行申领操作
        claim_attempts++;
        send_4g("{\"method\":\"init\"}");
        ESP_LOGI(TAG, "申领第%d次，请稍后...", claim_attempts);

        if (claim_attempts >= MQTT_MAX_CLAIM_ATTEMPTS)
        {
            ESP_LOGE(TAG, "申领%d次失败，即将自动重启", claim_attempts);
            restart();
        }
        vTaskDelay(MQTT_CLAIM_INTERVAL_MS / portTICK_PERIOD_MS);
    }
}

/**
 * @brief 处理MQTT断开连接状态的逻辑
 */
static void mqtt_handle_disconnected_state(void)
{
    static uint16_t disconnect_count = 0;

    // LED闪烁指示未连接状态
    for (uint8_t i = 0; i < MQTT_LED_BLINK_TIMES; i++)
    {
        gpio_set_level(NETING_LED, 0);
        vTaskDelay(MQTT_LED_BLINK_INTERVAL / portTICK_PERIOD_MS);
        gpio_set_level(NETING_LED, 1);
        vTaskDelay(MQTT_LED_BLINK_INTERVAL / portTICK_PERIOD_MS);
    }

    // 超过指定时间未连接则重启
    if (++disconnect_count >= MQTT_RESTART_DELAY_COUNT)
    {
        disconnect_count = 0;
        ESP_LOGE(TAG, "MQTT断开连接超过10分钟，触发重启");
        restart();
    }
}

/**
 * @brief 定时发送传感器数据的任务
 * @param pvParameters 任务参数(未使用)
 */
void mqtt_send_task(void *pvParameters)
{
    vTaskDelay(5000 / portTICK_PERIOD_MS); // 等待传感器初始化完成
    ESP_LOGI(TAG, "MQTT发送数据任务启动");
    while (true)
    {
        ESP_LOGW(TAG, "mqtt_connect_flag = %d", mqtt_connect_flag);
        if (mqtt_connect_flag)
        {
            mqtt_handle_connected_state();
        }
        else
        {
            char at_cmd[80] = {0};
            sniprintf(at_cmd, sizeof(at_cmd), "AT+MQTTCONN=0,\"mqtt.jxwserver.work\",1883,\"Feed-4G-%02d\",\"\",\"\"",
                      rand() % 100);
            send_4g(at_cmd);
            mqtt_handle_disconnected_state();
        }
        vTaskDelay(2000 / portTICK_PERIOD_MS);
    }
}

/**
 * @brief 应答云服务请求
 * @param action 对应的方法名
 * @param code 状态码(200:成功, 400:失败)
 * @param msg_id 消息ID
 */
void replay_cloud(char *action, uint16_t code, long msg_id)
{
    if (action == NULL)
    {
        ESP_LOGE(TAG, "应答动作名为空");
        return;
    }

    char temp[MQTT_MSG_MAX_LEN] = {0};
    // 使用snprintf防止缓冲区溢出
    int ret = snprintf(temp, sizeof(temp), "{\"method\":\"%s\",\"status\":%d,\"msg_id\":%ld}", action, code, msg_id);

    if (ret < 0 || ret >= sizeof(temp))
    {
        ESP_LOGE(TAG, "应答消息构建失败，可能超出缓冲区大小");
        return;
    }

    mqtt_publish(temp);
}

/**
 * @brief 投食超时应答
 * @param code 投食速度(0:关闭投食, 非0:开始投食)
 */
void app_feed_timeout(uint16_t code)
{
    char temp[MQTT_MSG_MAX_LEN] = {0};
    int  ret;

    if (code != 0)
    {
        // 开始投食
        ret = snprintf(temp, sizeof(temp), "{\"method\":\"app_feed\",\"speed\":%d}", code);
    }
    else
    {
        // 关闭投食
        ret = snprintf(temp, sizeof(temp), "{\"method\":\"app_feed\",\"speed\":%d,\"msg_id\":%ld}", code, feed_mqtt_id);
    }

    if (ret < 0 || ret >= sizeof(temp))
    {
        ESP_LOGE(TAG, "投食超时应答消息构建失败");
        return;
    }

    mqtt_publish(temp);
}

/**
 * @brief 按键投食应答
 * @param code 投食速度(0:关闭投食, 非0:开始投食)
 */
void replay_keyfeed(uint16_t code)
{
    char temp[MQTT_MSG_MAX_LEN] = {0};
    int  ret;

    if (code != 0)
    {
        // 开始按键投食
        ret = snprintf(temp, sizeof(temp), "{\"method\":\"key_feed\",\"speed\":%d}", code);
    }
    else
    {
        // 关闭按键投食
        ret = snprintf(temp, sizeof(temp), "{\"method\":\"key_feed\",\"speed\":%d,\"msg_id\":%ld}", code, feed_mqtt_id);
    }

    if (ret < 0 || ret >= sizeof(temp))
    {
        ESP_LOGE(TAG, "按键投食应答消息构建失败");
        return;
    }

    mqtt_publish(temp);
}

/**
 * @brief 订阅MQTT主题
 */
void sub_topic(void)
{
    char sub_data_topic[MQTT_TOPIC_MAX_LEN] = {0};

    int ret = snprintf(sub_data_topic, sizeof(sub_data_topic),
                       "AT+MQSUB=\"1\",\"2\",\"4\",\"jxw/v1/d0/%s/data_down\"\r\n", config_net_info.devicename);

    if (ret < 0 || ret >= sizeof(sub_data_topic))
    {
        ESP_LOGE(TAG, "订阅主题构建失败");
        return;
    }

    send_4g(sub_data_topic);
    vTaskDelay(200 / portTICK_PERIOD_MS);
}

/**
 * @brief 设置MQTT推送主题
 */
void pub_topic(void)
{
    char pub_data_topic[MQTT_TOPIC_MAX_LEN] = {0};

    int ret = snprintf(pub_data_topic, sizeof(pub_data_topic),
                       "AT+MQPUB=\"1\",\"2\",\"4\",\"jxw/v1/d0/%s/data_up\"\r\n", config_net_info.devicename);

    if (ret < 0 || ret >= sizeof(pub_data_topic))
    {
        ESP_LOGE(TAG, "推送主题构建失败");
        return;
    }

    send_4g(pub_data_topic);
    vTaskDelay(200 / portTICK_PERIOD_MS);
}

/**
 * @brief 解析MQTT接收的数据，处理远程控制命令
 * @param data 接收到的数据
 * @param data_len 数据长度
 * @return 1:解析成功, 0:解析失败
 */
int parse_data(char *data, int data_len)
{
    if (data == NULL || data_len <= 0)
    {
        ESP_LOGE(TAG, "无效的输入数据");
        return 0;
    }

    cJSON *root = cJSON_Parse(data);
    if (root == NULL)
    {
        const char *error_ptr = cJSON_GetErrorPtr();
        if (error_ptr != NULL)
        {
            ESP_LOGE(TAG, "JSON解析错误: %s", error_ptr);
        }
        return 0;
    }

    // 获取消息ID
    uint32_t msg_id = 0;
    cJSON   *msg_id_item = cJSON_GetObjectItem(root, "msg_id");
    if (msg_id_item != NULL && cJSON_IsNumber(msg_id_item))
    {
        msg_id = msg_id_item->valueint;
    }

    // 解析方法字段
    cJSON *method_item = cJSON_GetObjectItem(root, "method");
    if (method_item != NULL && cJSON_IsString(method_item) && method_item->valuestring != NULL)
    {
        const char *method = method_item->valuestring;

        // 处理初始化方法
        if (strstr(method, "init") != NULL)
        {
            cJSON *password_item = cJSON_GetObjectItem(root, "password");
            if (password_item != NULL && cJSON_IsString(password_item) && password_item->valuestring != NULL)
            {
                memset(config_net_info.devicepass, 0, sizeof(config_net_info.devicepass));
                ESP_LOGI(TAG, "收到初始化密码: %s", password_item->valuestring);
                strncpy(config_net_info.devicepass, password_item->valuestring, sizeof(config_net_info.devicepass) - 1);
                replay_cloud("init", 200, msg_id);
            }
            else
            {
                replay_cloud("init", 400, msg_id);
            }
            ESP_LOGI(TAG, "网络配置写入nvs,准备重启");
            net_to_nvs();
            restart();
        }
        // 处理APP投食命令
        else if (strstr(method, "app_feed") != NULL)
        {
            feed_mqtt_id = msg_id;
            cJSON *speed_item = cJSON_GetObjectItem(root, "speed");

            if (speed_item != NULL && cJSON_IsNumber(speed_item))
            {
                int speed = speed_item->valueint;
                ESP_LOGI(TAG, "收到APP投食命令, 速度: %d", speed);

                if (speed != 0)
                {
                    moto_mode = APP_MODE;
                    if (set_moto(speed))
                    {
                        feed_time = 0;
                        replay_cloud("app_feed", 200, msg_id);
                    }
                    else
                    {
                        replay_cloud("app_feed", 400, msg_id);
                    }
                }
                else
                {
                    moto_mode = NOT_MODE;
                    if (set_moto(speed))
                    {
                        replay_cloud("app_feed", 200, msg_id);
                    }
                    else
                    {
                        replay_cloud("app_feed", 400, msg_id);
                    }
                }
            }
            else
            {
                replay_cloud("app_feed", 400, msg_id);
                ESP_LOGE(TAG, "app_feed命令格式错误");
            }
        }
        // 处理按键投食命令
        else if (strstr(method, "key_feed") != NULL)
        {
            feed_mqtt_id = msg_id;
            ESP_LOGI(TAG, "收到按键投食命令, msg_id: %ld", msg_id);
        }
        // 处理重量清零命令
        else if (strstr(method, "weight_zero") != NULL)
        {
            change_hx711_std();
            replay_cloud("weight_zero", 200, msg_id);
            ESP_LOGI(TAG, "执行重量清零操作");
        }
        // 处理重量校准命令
        else if (strstr(method, "weight_calib") != NULL)
        {
            cJSON *calib_item = cJSON_GetObjectItem(root, "calibration");
            if (calib_item != NULL && cJSON_IsNumber(calib_item) && calib_item->valueint != 0)
            {
                int calib_value = calib_item->valueint;
                ESP_LOGI(TAG, "收到重量校准命令, 校准值: %d", calib_value);
                calibration_hx711(calib_value);
                replay_cloud("weight_calib", 200, msg_id);
            }
            else
            {
                replay_cloud("weight_calib", 400, msg_id);
                ESP_LOGE(TAG, "weight_calib命令格式错误");
            }
        }
        // 处理最大投食时间设置命令
        else if (strstr(method, "max_feed") != NULL)
        {
            cJSON *duration_item = cJSON_GetObjectItem(root, "duration");
            if (duration_item != NULL && cJSON_IsNumber(duration_item) && duration_item->valueint != 0)
            {
                int duration = duration_item->valueint;
                ESP_LOGI(TAG, "收到最大投食时间命令, 持续时间: %d", duration);
                feedmax_to_nvs(duration);
                feed_max = duration;
                replay_cloud("max_feed", 200, msg_id);
            }
            else
            {
                replay_cloud("max_feed", 400, msg_id);
                ESP_LOGE(TAG, "max_feed命令格式错误");
            }
        }
        // 处理恢复出厂设置命令
        else if (strstr(method, "factory_reset") != NULL)
        {
            replay_cloud("factory_reset", 200, msg_id);
            ESP_LOGI(TAG, "执行恢复出厂设置");
            factory_reset();
            restart();
        }
        // 处理OTA升级命令
        else if (strstr(method, "ota") != NULL)
        {
            cJSON *url_item = cJSON_GetObjectItem(root, "url");
            if (url_item != NULL && cJSON_IsString(url_item) && url_item->valuestring != NULL)
            {
                memset(ota_url, 0, sizeof(ota_url));
                ESP_LOGI(TAG, "收到OTA命令, URL: %s", url_item->valuestring);
                strncpy(ota_url, url_item->valuestring, sizeof(ota_url) - 1);
                replay_cloud("ota", 200, msg_id);
                esp32_ota();
            }
            else
            {
                replay_cloud("ota", 400, msg_id);
                ESP_LOGE(TAG, "ota命令格式错误, URL不存在");
            }
        }
    }

    cJSON_Delete(root); // 释放JSON对象，防止内存泄漏
    return 1;
}

/**
 * @brief MQTT事件和连接初始化
 */
void mqtt_init(void)
{
    // 创建MQTT发送任务，用于处理传感器数据发送和网络状态检测
    BaseType_t ret = xTaskCreate(mqtt_send_task, "mqtt_client", MQTT_TASK_STACK_SIZE, NULL, MQTT_TASK_PRIORITY, NULL);

    if (ret != pdPASS)
    {
        ESP_LOGE(TAG, "MQTT任务创建失败");
    }
}
