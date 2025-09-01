/**
 * @file esp32_sys_nvs.c
 * @author LiuYang (email@live.com)
 * @brief
 * @version 0.1
 * @date 2022-02-17
 *
 * @attention
 * EV Technology co.,Ltd.
 * ALL right reserved!
 *
 */

/* Private includes ----------------------------------------------------------*/
#include "common.h"
/* Private typedef -----------------------------------------------------------*/
/* Private define ------------------------------------------------------------*/
static const char *TAG = "NVS";
/* Private macro -------------------------------------------------------------*/
net_info config_net_info;
void clean_struct(void);
/* Private function prototypes -----------------------------------------------*/
/* Private user code ---------------------------------------------------------*/
void esp32_board_init(void)
{
    uint8_t mac[6] = {0};
    ESP_LOGI(TAG, "[APP] Startup..");
    ESP_LOGI(TAG, "[APP] Free memory: %d bytes", esp_get_free_heap_size());
    ESP_LOGI(TAG, "[APP] IDF version: %s", esp_get_idf_version());

    ESP_ERROR_CHECK(esp_netif_init());                // 初始化TCP/IP网络接口(在整个工程中只能调用一次)
    ESP_ERROR_CHECK(esp_event_loop_create_default()); // 创建一个在后台循环运行的默认事件
    vTaskDelay(500 / portTICK_PERIOD_MS);
    esp_err_t ret = nvs_flash_init(); // 初始化NVS
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    sprintf(config_net_info.devicename, "FD_%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    printf("\nDeviceName:%s\n\n", config_net_info.devicename);
}
/**
 * @brief 复位ESP32
 *
 */
void restart(void)
{
    for (uint8_t i = 0; i < 10; i++)
    {
        gpio_set_level(RUNING_LED, 0);
        vTaskDelay(100 / portTICK_PERIOD_MS);
        gpio_set_level(RUNING_LED, 1);
        vTaskDelay(100 / portTICK_PERIOD_MS);
    }
    printf("Restarting now.\n");
    fflush(stdout);
    esp_restart();
}
/**
 * @brief 恢复出厂设置(清除NVS分区)
 *
 */
void factory_reset(void)
{
    char temp[64] = {0};
    clean_struct();                                            // 清空设备所有信息结构体
    ESP_ERROR_CHECK(nvs_flash_erase());                        // 提前清空全部NVS分区,防止先断开MQTT异常出错而重启
    send_4g_cmd_check("AT+FACTORYSET\r\n", 3, 3, AT_FACT_SET); // 4g模块恢复出厂设置

    send_4g_cmd_check("AT+DTUTASK=\"0\",\"20\"\r\n", 1, 3, AT_DTU_TASK);

    sprintf((char *)temp, "AT+MQTT=\"Feed-4G-%ld\",\"\",\"\"\r\n", esp_random() % 90 + 10);
    send_4g_cmd_check((char *)temp, 2, 3, AT_MQTT_INT);

    send_4g_cmd_check("AT+MQTTIP=\"mqtt.jxwserver.work\",\"1883\"\r\n", 3, 3, AT_MQIP_INT);

    printf("ESP32-NVS已清空,4G已重置!!!即将重启!!!\r\n");
}

/**
 * @brief 清除配网结构体数据
 *
 */
void clean_struct(void)
{
    memset(config_net_info.devicepass, 0, sizeof(config_net_info.devicepass));
}

/**
 * @brief
 * @return  无
 */
void net_to_nvs(void)
{
    nvs_handle_t my_handle;
    esp_err_t err = nvs_open("storage", NVS_READWRITE, &my_handle); // Open
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "打开配网NVS失败! 错误原因:(%s)", esp_err_to_name(err));
    }
    else
    {
        printf("Reading restart counter from NVS ... \n");

        err = nvs_set_str(my_handle, "devicepass", config_net_info.devicepass);
        printf((err != ESP_OK) ? "Failed!\n" : "devicepass Done\n");

        printf("Committing updates in NVS ... "); // Commit written value.
        err = nvs_commit(my_handle);
        printf((err != ESP_OK) ? "Failed!\n" : "Done\n");

        nvs_close(my_handle);
    }
}
/**
 * @brief 从nvs中读取网络配置信息
 *
 */
void nvs_to_net(void)
{
    nvs_handle_t my_handle;
    size_t read_name_len;

    esp_err_t err = nvs_open("storage", NVS_READONLY, &my_handle); // Open
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "NVS->STRUCT,打开配网NVS失败! 错误原因:(%s)", esp_err_to_name(err));
    }
    else
    {
        clean_struct();
        printf("\nReading Net info from NVS ... \n"); // Read

        if ((err = nvs_get_str(my_handle, "devicepass", NULL, &read_name_len)) == ESP_OK)
        {
            char *str = (char *)malloc(read_name_len);
            if ((err = nvs_get_str(my_handle, "devicepass", str, &read_name_len)) == ESP_OK)
            {
                memcpy(config_net_info.devicepass, str, read_name_len);
                printf("devicepass = %s\r\n", config_net_info.devicepass);
            }
            free(str);
            str = NULL;
        }

        nvs_close(my_handle);
    }
}
/**
 * @brief 将hx711的校准、归零值写入到NVS中
 * @param type 参数为1，2；1表示写入归零值，2表示写入校准值
 * @param data 需要写入的值
 * @return unsigned long
 */
void hx711_to_nvs(uint8_t type, uint32_t data)
{
    nvs_handle_t hx711_handle;
    esp_err_t err = nvs_open("hx711_nvs", NVS_READWRITE, &hx711_handle); // Open
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "打开校准归零NVS失败! 错误原因:(%s)", esp_err_to_name(err));
    }
    else
    {
        if (type == 1)
        {
            err = nvs_set_u32(hx711_handle, "hx711_std", data);
            printf((err != ESP_OK) ? "Failed!\n" : "hx711_std Done\n");

            printf("Committing updates in NVS : "); // Commit written value.
            err = nvs_commit(hx711_handle);
            printf((err != ESP_OK) ? "Failed!\n" : "Done\n");
        }
        else if (type == 2)
        {
            err = nvs_set_u32(hx711_handle, "hx711_cal", data);
            printf((err != ESP_OK) ? "Failed!\n" : "hx711_cal Done\n");

            printf("Committing updates in NVS : "); // Commit written value.
            err = nvs_commit(hx711_handle);
            printf((err != ESP_OK) ? "Failed!\n" : "Done\n");
        }
        else
        {
            printf("写入类型错误!\r\n");
        }

        nvs_close(hx711_handle);
    }
}
/**
 * @brief 从nvs中HX711配置信息
 *
 */
void nvs_to_hx711(uint32_t *std, uint32_t *calib)
{
    nvs_handle_t hx711_handle;
    uint32_t u32_temp = 0;

    esp_err_t err = nvs_open("hx711_nvs", NVS_READONLY, &hx711_handle); // Open
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "NVS->HX711,打开HX711-NVS失败! 错误原因:(%s)", esp_err_to_name(err));
    }
    else
    {
        if ((err = nvs_get_u32(hx711_handle, "hx711_std", &u32_temp)) == ESP_OK)
        {
            *std = u32_temp;
            printf("hx711_std = %ld\r\n", u32_temp);
        }

        if ((err = nvs_get_u32(hx711_handle, "hx711_cal", &u32_temp)) == ESP_OK)
        {
            *calib = u32_temp;
            printf("hx711_cal = %ld\r\n", u32_temp);
        }

        nvs_close(hx711_handle);
    }
}
/**
 * @brief 将限定最长投食时间写入到NVS中
 * @param data 需要写入的值
 */
void feedmax_to_nvs(uint16_t data)
{
    nvs_handle_t feedmax_handle;
    esp_err_t err = nvs_open("feedmax_nvs", NVS_READWRITE, &feedmax_handle); // Open
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "打开限定时长NVS失败! 错误原因:(%s)", esp_err_to_name(err));
    }
    else
    {
        err = nvs_set_u16(feedmax_handle, "feed_max", data);
        printf((err != ESP_OK) ? "Failed!\n" : "feed_max Done\n");

        printf("Committing updates in NVS : "); // Commit written value.
        err = nvs_commit(feedmax_handle);
        printf((err != ESP_OK) ? "Failed!\n" : "Done\n");

        nvs_close(feedmax_handle);
    }
}
/**
 * @brief 从nvs中feed max配置信息
 *
 */
void nvs_to_feedmax(uint16_t *data)
{
    nvs_handle_t feedmax_handle;
    uint16_t u16_temp = 0;

    esp_err_t err = nvs_open("feedmax_nvs", NVS_READONLY, &feedmax_handle); // Open
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "打开限定时长NVS失败! 错误原因:(%s)", esp_err_to_name(err));
    }
    else
    {
        if ((err = nvs_get_u16(feedmax_handle, "feed_max", &u16_temp)) == ESP_OK)
        {
            *data = u16_temp;
            printf("feed_max = %d\r\n", u16_temp);
        }

        nvs_close(feedmax_handle);
    }
}
