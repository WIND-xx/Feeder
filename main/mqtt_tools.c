/**
 * @file mqtt_tools.c
 * @author LiuYang (new0youth@qq.com)
 * @brief
 * @version 1.0
 * @date 2023-03-13
 *
 * @copyright Copyright (c) 2023
 *
 */

/* Private includes ----------------------------------------------------------*/
#include "common.h"

/* Private typedef -----------------------------------------------------------*/
/* Private define ------------------------------------------------------------*/
/* Private macro -------------------------------------------------------------*/
uint8_t mqtt_connect_flag = 0; // 仅代表连接了MQTT，不区是否被认证，外部可见
uint8_t mqtt_private_flag = 0; // 4G连接到私有MQTT，外部可见
uint8_t mqtt_sub_flag = 0;     // MQTT是否正确设置订阅
uint8_t mqtt_pub_flag = 0;     // MQTT是否正确设置推送
/****************************MQTT通信变量**************************************/
static const char *TAG0 = "MQTT_PRIVATE";
uint32_t feed_mqtt_id = 0;
/* Private user code ---------------------------------------------------------*/
/*********************************************设备通信相关函数*********************************************/
void mqtt_publish(char *send_data)
{
    if (mqtt_private_flag)
    {
        send_4g(send_data);
    }
    else
    {
        ESP_LOGW(TAG0, "数据发送失败,MQTT未连接!!!\r\n");
    }
}
/**
 * @brief 定时发送传感器数据
 *
 * @param pvParameters
 */
void mqtt_send_task(void *pvParameters)
{
    uint16_t i = 0, claim_times = 0;
    while (true)
    {
        if (mqtt_connect_flag) //  &&apply_pass_flag  请求获取设备私有MQTT密钥
        {
            i = 0;
            if (mqtt_private_flag)
            {
                gpio_set_level(NETING_LED, 0); // 如果连上私有MQTT则长亮。
                aht20_data_t aht20_data;
                xQueueReceive(aht20_queue, &aht20_data, 0);
                cJSON *send_rpc_temp = cJSON_CreateObject();
                cJSON_AddNumberToObject(send_rpc_temp, "water_temp", water_temperature);
                cJSON_AddNumberToObject(send_rpc_temp, "inside_temp", aht20_data.temperature);
                cJSON_AddNumberToObject(send_rpc_temp, "inside_humi", aht20_data.humidity);
                cJSON_AddNumberToObject(send_rpc_temp, "weight_g", weight_data);
                char *send_data = cJSON_PrintUnformatted(send_rpc_temp);
                if (send_data != NULL) // 发送设备数据
                {
                    mqtt_publish(send_data); // 发布消息
                    free(send_data);
                    send_data = NULL;
                }
                else
                {
                    printf("send_data 构造错误\r\n");
                }
                cJSON_Delete(send_rpc_temp);
            }
            else // 如果未连接MQTT，则执行申领操作
            {
                claim_times++;
                send_4g("{\"method\":\"init\"}");
                ESP_LOGI(TAG0, "申领第%d次,请稍后!!!", claim_times);
                vTaskDelay(5000 / portTICK_PERIOD_MS); // 每五秒执行一次申领请求
                if (claim_times >= 5)                  // 5*5s = 25s 后执行重启
                {
                    ESP_LOGE(TAG0, "申领%d次失败,即将自动重启!!!", claim_times);
                    restart();
                }
            }
        }
        else // 判断联网状态，24*5 *5 = 600s后重启（10min）
        {
            i++;
            for (uint8_t x = 0; x < 6; x++) // 如果设备没有被申领或者未连接MQTT则每两秒闪烁三次
            {
                printf("mqtt_connect_flag = %d,\r\n", mqtt_connect_flag);
                gpio_set_level(NETING_LED, 0);
                vTaskDelay(250 / portTICK_PERIOD_MS);
                gpio_set_level(NETING_LED, 1);
                vTaskDelay(250 / portTICK_PERIOD_MS);
            }
            if (i == 24 * 5)
            {
                i = 0;
                printf("MQTT断开连接超过10分钟,触发重启!!!\r\n");
                restart();
            }
            // ESP_LOGE(TAG0,"MQTT连接断开,请检查网络服务!!!");
        }
        vTaskDelay(2000 / portTICK_PERIOD_MS);
    }
}
/**
 * @brief 应答云服务
 *
 * @param action method:init,app_feed,...
 * @param code 200 成功，400 失败
 */
void replay_cloud(char *action, uint16_t code, long msg_id)
{
    char temp[64] = {0};
    sprintf(temp, "{\"method\":\"%s\",\"status\":%d,\"msg_id\":%ld}", action, code, msg_id);
    mqtt_publish(temp);
}

/**
 * @brief
 *
 * @param action
 * @param code
 * @param msg_id
 */
void app_feed_timeout(uint16_t code)
{
    char temp[64] = {0};
    if (code)
    { // 开始投食：{"method":"app_feed","speed":3}
        sprintf(temp, "{\"method\":\"app_feed\",\"speed\":%d}", code);
    }
    else
    { // 关闭投食：{"method":"app_feed","speed":0,"msg_id":3344}
        sprintf(temp, "{\"method\":\"app_feed\",\"speed\":%d,\"msg_id\":%ld}", code, feed_mqtt_id);
    }
    mqtt_publish(temp);
}

/**
 * @brief
 *
 * @param action
 * @param code
 * @param msg_id
 */
void replay_keyfeed(uint16_t code)
{
    char temp[64] = {0};
    if (code)
    { // 开始投食：{"method":"key_feed","speed":3}
        sprintf(temp, "{\"method\":\"key_feed\",\"speed\":%d}", code);
    }
    else
    { // 关闭投食：{"method":"key_feed","speed":0,"msg_id":3344}
        sprintf(temp, "{\"method\":\"key_feed\",\"speed\":%d,\"msg_id\":%ld}", code, feed_mqtt_id);
    }
    mqtt_publish(temp);
}
/**
 * @brief 订阅主题
 *
 */
void sub_topic(void)
{
    char sub_data_topic[68] = {0}; // 订阅数据
    sprintf(sub_data_topic, "AT+MQSUB=\"1\",\"2\",\"4\",\"jxw/v1/d0/%s/data_down\"\r\n", config_net_info.devicename);
    send_4g(sub_data_topic); // 订阅主题；
    vTaskDelay(200 / portTICK_PERIOD_MS);
}
/**
 * @brief 设置推送主题
 *
 */
void pub_topic(void)
{
    char pub_data_topic[68] = {0}; // 发布数据
    sprintf(pub_data_topic, "AT+MQPUB=\"1\",\"2\",\"4\",\"jxw/v1/d0/%s/data_up\"\r\n", config_net_info.devicename);
    send_4g(pub_data_topic); // 推送主题；
    vTaskDelay(200 / portTICK_PERIOD_MS);
}
/**
 * @brief 处理远程控制的投食,解析常规MQTT数据
 * @param data 接受到的数据
 * @param data_len 数据长度
 */
int parse_data(char *data, int data_len)
{
    /*{"username":"feeder2","password":"123456",
    "code":"eyJhbGIUzUxMiJ9.eyJwY","method":"init"}*/
    cJSON *root = cJSON_Parse((char *)data);
    cJSON *child = NULL;
    cJSON *grandchild = NULL;
    uint32_t id_temp = 0;

    if (root == NULL)
    {
        return 0;
    }

    child = cJSON_GetObjectItem(root, "msg_id");
    if (child != NULL)
    {
        id_temp = child->valueint;
    }
    else
    {
        id_temp = 0;
    }

    child = cJSON_GetObjectItem(root, "method");
    if (child != NULL)
    {
        if (strstr("init", child->valuestring) != NULL)
        {
            // {"method":"init","password":"ho14xj4s57of8"}
            grandchild = cJSON_GetObjectItem(root, "password");
            if (grandchild != NULL)
            {
                memset(config_net_info.devicepass, 0, sizeof(config_net_info.devicepass));
                printf("password = %s\r\n", grandchild->valuestring);
                memcpy(config_net_info.devicepass, grandchild->valuestring, strlen(grandchild->valuestring));
                replay_cloud("init", 200, id_temp);
            }
            else
            {
                replay_cloud("init", 400, id_temp);
            }
            net_to_nvs();
            restart();
        }

        if (strstr("app_feed", child->valuestring) != NULL)
        { //{"method":"app_feed","speed":2,"weight":2000,"msg_id":2323}
            feed_mqtt_id = id_temp;
            cJSON *grandchild1 = cJSON_GetObjectItem(root, "speed");
            if ((grandchild1 != NULL) && (grandchild1->valueint != 0))
            {
                printf("投食速度 = %d  \r\n", grandchild1->valueint);
                moto_mode = APP_MODE;
                if (set_moto(grandchild1->valueint))
                {
                    feed_time = 0;
                    replay_cloud("app_feed", 200, id_temp);
                }
                else
                {
                    replay_cloud("app_feed", 400, id_temp);
                }
            }
            else if ((grandchild1 != NULL) && (grandchild1->valueint == 0))
            {
                printf("投食速度 = %d  \r\n", grandchild1->valueint);
                moto_mode = NOT_MODE;
                if (set_moto(grandchild1->valueint))
                {
                    replay_cloud("app_feed", 200, id_temp);
                }
                else
                {
                    replay_cloud("app_feed", 400, id_temp);
                }
            }
            else
            {
                replay_cloud("app_feed", 400, id_temp);
                printf("app_feed error !!!\r\n");
            }
        }

        if (strstr("key_feed", child->valuestring) != NULL)
        {
            // 开始按键返回内容：{"method":"key_feed","speed":3,"msg_id":3344}
            feed_mqtt_id = id_temp;
        }

        if (strstr("weight_zero", child->valuestring) != NULL)
        { //{"method":"weight_zero","msg_id":3073} 去皮
            change_hx711_std();
            replay_cloud("weight_zero", 200, id_temp);
        }

        if (strstr("weight_calib", child->valuestring) != NULL)
        { //{"method":"weight_calib","calibration":1000,"msg_id":3075}  校准
            cJSON *grandchild1 = cJSON_GetObjectItem(root, "calibration");
            if ((grandchild1 != NULL) && (grandchild1->valueint != 0))
            {
                printf("下发的校准值 = %d  \r\n", grandchild1->valueint);
                calibration_hx711(grandchild1->valueint);
                replay_cloud("weight_calib", 200, id_temp);
            }
            else
            {
                replay_cloud("weight_calib", 400, id_temp);
            }
        }

        if (strstr("max_feed", child->valuestring) != NULL)
        { //{"method":"max_feed","duration":1000,"msg_id":3030} 持续时间
            cJSON *grandchild1 = cJSON_GetObjectItem(root, "duration");
            if ((grandchild1 != NULL) && (grandchild1->valueint != 0))
            {
                printf("下发的最长投食时间 = %d  \r\n", grandchild1->valueint);
                feedmax_to_nvs(grandchild1->valueint);
                feed_max = grandchild1->valueint;
                replay_cloud("max_feed", 200, id_temp);
            }
            else
            {
                replay_cloud("max_feed", 400, id_temp);
            }
        }

        if (strstr("factory_reset", child->valuestring) != NULL)
        { //{"method":"factory_reset","msg_id":3073} 恢复出厂设置
            replay_cloud("factory_reset", 200, id_temp);
            factory_reset(); // 清除数据
            restart();       // 重启
        }

        if (strstr("ota", child->valuestring) != NULL)
        {
            // {"method":"ota","url":"http://10.0.1.34:8080/Feeder.bin","msg_id":2323}
            grandchild = cJSON_GetObjectItem(root, "url");
            if (grandchild != NULL)
            {
                memset(ota_url, 0, sizeof(ota_url));
                printf("OTA URL = %s\r\n", grandchild->valuestring);
                memcpy(ota_url, grandchild->valuestring, strlen(grandchild->valuestring));
                replay_cloud("ota", 200, id_temp);
                esp32_ota();
            }
        }
    }
    return 1;
}
/**
 *
 * @brief MQTT事件和连接初始化
 *
 */
void mqtt_init(void)
{
    // mqtt.jxwserver.work:1883
    xTaskCreate(mqtt_send_task, "mqtt_client", 4096, NULL, 6, NULL); // 先创建MQTT线程，可检测网络连接情况
}
