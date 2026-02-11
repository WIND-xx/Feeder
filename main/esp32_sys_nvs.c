/**
 * @file esp32_sys_nvs.c
 * @author LiuYang (email@live.com)
 * @brief ESP32 NVS存储管理模块（网络配置、传感器校准值等持久化存储）
 * @version 0.2
 * @date 2025-09-02
 *
 * @attention
 * EV Technology co.,Ltd.
 * ALL right reserved!
 *
 */

/* Private includes ----------------------------------------------------------*/
#include "esp32_sys_nvs.h"
#include "common.h"
#include "freertos/idf_additions.h"
#include "freertos/projdefs.h"
#include <stdlib.h>
#include <string.h>

/* Private typedef -----------------------------------------------------------*/
// NVS命名空间宏定义（统一管理，便于修改）
#define NVS_NAMESPACE_STORAGE "storage"     // 网络配置存储命名空间
#define NVS_NAMESPACE_HX711   "hx711_nvs"   // HX711校准值存储命名空间
#define NVS_NAMESPACE_FEEDMAX "feedmax_nvs" // 最大投食时间存储命名空间

// 4G模块AT指令宏定义（避免硬编码，便于维护）
#define AT_CMD_FACTORY_RESET "AT+FACTORYSET\r\n"
#define AT_CMD_DTU_TASK      "AT+DTUTASK=\"0\",\"20\"\r\n"
#define AT_CMD_MQTT_IP       "AT+MQTTIP=\"mqtt.jxwserver.work\",\"1883\"\r\n"

// 默认值定义（解决未初始化时的默认行为）
#define DEFAULT_FEED_MAX        300 // 默认最大投食时间（秒）
#define RESTART_LED_BLINK_COUNT 10  // 重启前LED闪烁次数
#define RESTART_LED_BLINK_DELAY 100 // 闪烁间隔（毫秒）

/* Private define ------------------------------------------------------------*/
static const char *TAG = "NVS";

/* Private macro -------------------------------------------------------------*/
net_info config_net_info; // 外部声明网络配置结构体（假设在common.h中定义）

/* Private function prototypes -----------------------------------------------*/
static esp_err_t nvs_common_open(const char *namespace, nvs_open_mode_t mode, nvs_handle_t *handle);
static void      nvs_common_close(nvs_handle_t handle);

/* Private user code ---------------------------------------------------------*/

/**
 * @brief 通用NVS打开函数（封装重复逻辑，减少冗余）
 * @param namespace NVS命名空间
 * @param mode 打开模式（读/写）
 * @param handle 输出参数，返回打开的NVS句柄
 * @return ESP_OK成功，其他为错误码
 */
static esp_err_t nvs_common_open(const char *namespace, nvs_open_mode_t mode, nvs_handle_t *handle)
{
    if (namespace == NULL || handle == NULL)
    {
        ESP_LOGE(TAG, "nvs_common_open: 无效参数（namespace或handle为空）");
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = nvs_open(namespace, mode, handle);
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "打开NVS命名空间[%s]失败: %s", namespace, esp_err_to_name(err));
    }
    return err;
}

/**
 * @brief 通用NVS关闭函数（封装重复逻辑）
 * @param handle 已打开的NVS句柄
 */
static void nvs_common_close(nvs_handle_t handle)
{
    if (handle != 0)
    { // 句柄为0表示未成功打开，无需关闭
        nvs_close(handle);
    }
}

/**
 * @brief 板级初始化（NVS、网络接口、设备名生成）
 * @note 必须在应用启动时调用，初始化核心系统组件
 */
void esp32_board_init(void)
{
    uint8_t mac[6] = {0};
    ESP_LOGI(TAG, "[APP] Startup..");
    ESP_LOGI(TAG, "[APP] Free memory: %d bytes", esp_get_free_heap_size());
    ESP_LOGI(TAG, "[APP] IDF version: %s", esp_get_idf_version());

    // 初始化TCP/IP网络接口（全局仅需一次）
    esp_err_t err = esp_netif_init();
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "esp_netif_init失败: %s", esp_err_to_name(err));
        return; // 网络初始化失败，后续操作可能异常
    }

    // 创建默认事件循环
    err = esp_event_loop_create_default();
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "esp_event_loop_create_default失败: %s", esp_err_to_name(err));
        return;
    }

    // 初始化NVS（处理分区满或版本不匹配问题）
    err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_LOGW(TAG, "NVS分区需要擦除，执行擦除操作...");
        err = nvs_flash_erase();
        if (err != ESP_OK)
        {
            ESP_LOGE(TAG, "nvs_flash_erase失败: %s", esp_err_to_name(err));
            return;
        }
        err = nvs_flash_init(); // 擦除后重新初始化
    }
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "nvs_flash_init最终失败: %s", esp_err_to_name(err));
        return;
    }
    ESP_LOGI(TAG, "NVS初始化成功");

    // 生成设备名（基于WiFi STA MAC地址）
    err = esp_read_mac(mac, ESP_MAC_WIFI_STA);
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "esp_read_mac失败: %s", esp_err_to_name(err));
        // 若MAC读取失败，使用默认设备名
        strncpy(config_net_info.devicename, "FD_DEFAULT", sizeof(config_net_info.devicename) - 1);
    }
    else
    {
        snprintf(config_net_info.devicename, sizeof(config_net_info.devicename), "FD_%02X%02X%02X%02X%02X%02X", mac[0],
                 mac[1], mac[2], mac[3], mac[4], mac[5]);
    }
    ESP_LOGI(TAG, "DeviceName: %s", config_net_info.devicename);
}

/**
 * @brief 设备重启（带LED闪烁提示）
 * @note 重启前闪烁LED，提示用户设备即将重启
 */
void restart(void)
{
    // 重启前闪烁运行指示灯
    for (uint8_t i = 0; i < RESTART_LED_BLINK_COUNT; i++)
    {
        gpio_set_level(RUNING_LED, 0);
        vTaskDelay(RESTART_LED_BLINK_DELAY / portTICK_PERIOD_MS);
        gpio_set_level(RUNING_LED, 1);
        vTaskDelay(RESTART_LED_BLINK_DELAY / portTICK_PERIOD_MS);
    }

    ESP_LOGI(TAG, "设备即将重启...");
    fflush(stdout); // 确保日志输出完成
    esp_restart();
}

/**
 * @brief 恢复出厂设置（清除所有NVS数据，重置4G模块）
 * @note 1. 清除网络配置、HX711校准值、最大投食时间等所有NVS数据
 *       2. 发送AT指令重置4G模块参数
 */
void factory_reset(void)
{
    // 1. 清空配置结构体
    clean_struct();
    ESP_LOGE(TAG, "恢复出厂设置...");
    // 2. 擦除所有NVS分区（网络配置、HX711、投食时间）
    ESP_LOGI(TAG, "开始擦除所有NVS分区...");
    esp_err_t err = nvs_flash_erase();
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "nvs_flash_erase失败: %s", esp_err_to_name(err));
        return; // 擦除失败，不继续后续操作
    }
    ESP_LOGI(TAG, "ESP32-NVS已清空，4G模块已重置，即将重启...");
    restart(); // 重置完成后重启设备
}
void connect_pub_mqtt(void)
{
    char mqtt_cmd[64] = {0};
    // 3. 重置4G模块（发送AT指令）
    ESP_LOGI(TAG, "重置4G模块参数...");
    at_4g_send_raw(AT_CMD_FACTORY_RESET, strlen(AT_CMD_FACTORY_RESET));
    vTaskDelay(pdMS_TO_TICKS(1000)); // 延迟1秒等待4G模块复位

    // 设置MQTT服务器地址和端口
    at_4g_send_raw(AT_CMD_MQTT_IP, strlen(AT_CMD_MQTT_IP));
    vTaskDelay(pdMS_TO_TICKS(200));

    // 生成随机MQTT客户端ID（10-99之间的随机数）
    snprintf(mqtt_cmd, sizeof(mqtt_cmd), "AT+MQTT=\"Feed-4G-%" PRIu32 "\",\"\",\"\"\r\n", (esp_random() % 90) + 10);
    at_4g_send_raw(mqtt_cmd, strlen(mqtt_cmd));
    vTaskDelay(pdMS_TO_TICKS(200));
    at_4g_send_raw(AT_CMD_DTU_TASK, strlen(AT_CMD_DTU_TASK));
    vTaskDelay(pdMS_TO_TICKS(200));
    sub_topic();
    pub_topic();
    at_4g_send_raw("AT+REST\r\n", strlen("AT+REST\r\n"));
}

/**
 * @brief 清空网络配置结构体（初始化所有字段）
 * @note 确保结构体成员均被正确初始化，避免脏数据
 */
void clean_struct(void)
{
    // 清空设备密码（根据实际结构体成员扩展）
    memset(config_net_info.devicepass, 0, sizeof(config_net_info.devicepass));
    // 若有其他字段，在此处添加清空逻辑
    // 例如：memset(config_net_info.ssid, 0, sizeof(config_net_info.ssid));
}

/**
 * @brief 将网络配置写入NVS（持久化存储）
 * @note 保存设备密码等关键网络配置
 */
void net_to_nvs(void)
{
    nvs_handle_t handle;
    esp_err_t    err = nvs_common_open(NVS_NAMESPACE_STORAGE, NVS_READWRITE, &handle);
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "打开NVS失败: %s", esp_err_to_name(err));
        return; // 打开失败，直接返回
    }

    // 写入设备密码
    err = nvs_set_str(handle, "devicepass", config_net_info.devicepass);
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "写入devicepass失败: %s", esp_err_to_name(err));
    }
    else
    {
        // 提交写入（NVS需要显式提交才能生效）
        err = nvs_commit(handle);
        if (err != ESP_OK)
        {
            ESP_LOGE(TAG, "提交devicepass失败: %s", esp_err_to_name(err));
        }
        else
        {
            ESP_LOGI(TAG, "网络配置写入NVS成功（devicepass）");
        }
    }

    nvs_common_close(handle);
}

/**
 * @brief 从NVS读取网络配置到结构体
 * @note 若读取失败，结构体保留初始值（建议提前调用clean_struct清空）
 */
void nvs_to_net(void)
{
    nvs_handle_t handle;
    esp_err_t    err = nvs_common_open(NVS_NAMESPACE_STORAGE, NVS_READONLY, &handle);
    if (err != ESP_OK)
    {
        return; // 打开失败，直接返回
    }

    // 先清空结构体，避免旧数据残留
    clean_struct();

    // 读取设备密码（需先获取长度）
    size_t devicepass_len = 0;
    err = nvs_get_str(handle, "devicepass", NULL, &devicepass_len);
    if (err == ESP_OK && devicepass_len > 0)
    {
        // 分配内存并读取实际内容
        char *devicepass = (char *)malloc(devicepass_len);
        if (devicepass == NULL)
        {
            ESP_LOGE(TAG, "malloc失败（devicepass_len=%d）", devicepass_len);
        }
        else
        {
            err = nvs_get_str(handle, "devicepass", devicepass, &devicepass_len);
            if (err == ESP_OK)
            {
                // 拷贝到结构体（确保不越界）
                strncpy(config_net_info.devicepass, devicepass, sizeof(config_net_info.devicepass) - 1);
                ESP_LOGI(TAG, "读取devicepass成功: %s", config_net_info.devicepass);
            }
            else
            {
                ESP_LOGE(TAG, "读取devicepass内容失败: %s", esp_err_to_name(err));
            }
            free(devicepass); // 释放临时内存
        }
    }
    else if (err == ESP_ERR_NVS_NOT_FOUND)
    {
        ESP_LOGW(TAG, "NVS中无devicepass记录（首次启动或已清空）");
    }
    else
    {
        ESP_LOGE(TAG, "获取devicepass长度失败: %s", esp_err_to_name(err));
    }

    nvs_common_close(handle);
}

/**
 * @brief 将HX711校准值写入NVS
 * @param type 1=归零值（std），2=校准值（cal）
 * @param data 要写入的值（32位无符号整数）
 */
void hx711_to_nvs(uint8_t type, uint32_t data)
{
    nvs_handle_t handle;
    esp_err_t    err = nvs_common_open(NVS_NAMESPACE_HX711, NVS_READWRITE, &handle);
    if (err != ESP_OK)
    {
        return; // 打开失败，直接返回
    }

    const char *key = (type == 1) ? "hx711_std" : "hx711_cal";
    if (type != 1 && type != 2)
    {
        ESP_LOGE(TAG, "无效的写入类型（type=%d），必须为1或2", type);
        nvs_common_close(handle);
        return;
    }

    // 写入32位无符号整数
    err = nvs_set_u32(handle, key, data);
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "写入%s失败: %s", key, esp_err_to_name(err));
    }
    else
    {
        // 提交写入
        err = nvs_commit(handle);
        if (err != ESP_OK)
        {
            ESP_LOGE(TAG, "提交%s失败: %s", key, esp_err_to_name(err));
        }
        else
        {
            ESP_LOGI(TAG, "HX711 %s写入成功: %ld", key, data);
        }
    }

    nvs_common_close(handle);
}

/**
 * @brief 从NVS读取HX711校准值
 * @param std 输出参数，存储归零值（若读取失败保持原值）
 * @param calib 输出参数，存储校准值（若读取失败保持原值）
 */
void nvs_to_hx711(uint32_t *std, uint32_t *calib)
{
    if (std == NULL || calib == NULL)
    {
        ESP_LOGE(TAG, "nvs_to_hx711: 无效参数（std或calib为空）");
        return;
    }

    nvs_handle_t handle;
    esp_err_t    err = nvs_common_open(NVS_NAMESPACE_HX711, NVS_READONLY, &handle);
    if (err != ESP_OK)
    {
        return; // 打开失败，直接返回
    }

    // 读取归零值（hx711_std）
    uint32_t temp;
    err = nvs_get_u32(handle, "hx711_std", &temp);
    if (err == ESP_OK)
    {
        *std = temp;
        ESP_LOGI(TAG, "读取hx711_std成功: %ld", *std);
    }
    else if (err == ESP_ERR_NVS_NOT_FOUND)
    {
        ESP_LOGW(TAG, "NVS中无hx711_std记录（使用默认值）");
    }
    else
    {
        ESP_LOGE(TAG, "读取hx711_std失败: %s", esp_err_to_name(err));
    }

    // 读取校准值（hx711_cal）
    err = nvs_get_u32(handle, "hx711_cal", &temp);
    if (err == ESP_OK)
    {
        *calib = temp;
        ESP_LOGI(TAG, "读取hx711_cal成功: %ld", *calib);
    }
    else if (err == ESP_ERR_NVS_NOT_FOUND)
    {
        ESP_LOGW(TAG, "NVS中无hx711_cal记录（使用默认值）");
    }
    else
    {
        ESP_LOGE(TAG, "读取hx711_cal失败: %s", esp_err_to_name(err));
    }

    nvs_common_close(handle);
}

/**
 * @brief 将最大投食时间写入NVS
 * @param data 最大投食时间（16位无符号整数，单位：秒）
 */
void feedmax_to_nvs(uint16_t data)
{
    nvs_handle_t handle;
    esp_err_t    err = nvs_common_open(NVS_NAMESPACE_FEEDMAX, NVS_READWRITE, &handle);
    if (err != ESP_OK)
    {
        return; // 打开失败，直接返回
    }

    // 写入16位无符号整数
    err = nvs_set_u16(handle, "feed_max", data);
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "写入feed_max失败: %s", esp_err_to_name(err));
    }
    else
    {
        // 提交写入
        err = nvs_commit(handle);
        if (err != ESP_OK)
        {
            ESP_LOGE(TAG, "提交feed_max失败: %s", esp_err_to_name(err));
        }
        else
        {
            ESP_LOGI(TAG, "最大投食时间写入成功: %d秒", data);
        }
    }

    nvs_common_close(handle);
}

/**
 * @brief 从NVS读取最大投食时间（带默认值处理）
 * @param data 输出参数，存储读取到的最大投食时间
 * @note 若读取失败（如无记录），自动设置为默认值DEFAULT_FEED_MAX（300秒）
 */
void nvs_to_feedmax(uint16_t *data)
{
    if (data == NULL)
    {
        ESP_LOGE(TAG, "nvs_to_feedmax: 无效参数（data为空）");
        return;
    }

    nvs_handle_t handle;
    esp_err_t    err = nvs_common_open(NVS_NAMESPACE_FEEDMAX, NVS_READONLY, &handle);
    if (err != ESP_OK)
    {
        // 打开失败时使用默认值
        *data = DEFAULT_FEED_MAX;
        ESP_LOGW(TAG, "打开feedmax NVS失败，使用默认值: %d秒", *data);
        return;
    }

    // 读取最大投食时间
    uint16_t temp;
    err = nvs_get_u16(handle, "feed_max", &temp);
    if (err == ESP_OK)
    {
        *data = temp;
        ESP_LOGI(TAG, "读取最大投食时间成功: %d秒", *data);
    }
    else if (err == ESP_ERR_NVS_NOT_FOUND)
    {
        // 无记录时使用默认值
        *data = DEFAULT_FEED_MAX;
        ESP_LOGW(TAG, "NVS中无feed_max记录，使用默认值: %d秒", *data);
    }
    else
    {
        // 其他错误时使用默认值
        *data = DEFAULT_FEED_MAX;
        ESP_LOGE(TAG, "读取feed_max失败，使用默认值: %d秒（错误: %s）", *data, esp_err_to_name(err));
    }

    nvs_common_close(handle);
}
