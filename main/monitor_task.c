#include "monitor_task.h"

static const char *TAG = "monitor_task";

// I2C配置参数
#define I2C_MASTER_NUM            I2C_NUM_0 // I2C端口号
#define I2C_MASTER_FREQ_HZ        100000    // I2C时钟频率
#define I2C_MASTER_TX_BUF_DISABLE 0         // 禁用发送缓冲区
#define I2C_MASTER_RX_BUF_DISABLE 0         // 禁用接收缓冲区

// INA226配置参数
#define INA226_I2C_ADDR       0x40   // I2C地址 (默认地址)
#define INA226_SHUNT_RESISTOR 0.005f // 分流电阻值 (欧姆)
#define INA226_MAX_CURRENT    3.2f   // 最大电流 (安培)

typedef struct
{
    float shunt_voltage; // 分流电压 (V)
    float bus_voltage;   // 总线电压 (V)
    float current;       // 电流 (A)
    float power;         // 功率 (W)
} ina226_data_t;

QueueHandle_t           ina226_queue;   // 队列句柄，用于传输INA226数据
i2c_master_bus_handle_t i2c_bus_handle; // I2C总线句柄
i2c_master_dev_handle_t dev_handle;     // ina226设备句柄

// 初始化I2C
esp_err_t i2c_master_bus_init(void)
{
    i2c_mutex = xSemaphoreCreateMutex();
    i2c_master_bus_config_t i2c_mst_config = {
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = I2C_MASTER_NUM,
        .scl_io_num = I2C_MASTER_SCL_IO,
        .sda_io_num = I2C_MASTER_SDA_IO,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };

    return i2c_new_master_bus(&i2c_mst_config, &i2c_bus_handle);
}

// INA226监控任务
void ina226_monitor_task(void *arg)
{
    if (i2c_master_bus_init() != ESP_OK)
    {
        ESP_LOGE(TAG, "I2C init failed");
        vTaskDelete(NULL);
        return;
    }

    ina226_dev_t ina226;
    if (ina226_init(&ina226, i2c_bus_handle, INA226_I2C_ADDR, INA226_SHUNT_RESISTOR) != ESP_OK)
    {
        ESP_LOGE(TAG, "INA226 init failed");
        vTaskDelete(NULL);
        return;
    }

    if (ina226_calibrate(&ina226, INA226_MAX_CURRENT) != ESP_OK)
    {
        ESP_LOGE(TAG, "INA226 calibration failed");
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "INA226 ready");

    ina226_data_t data;
    while (1)
    {
        if (moto_status == LEISURE)
        {
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }
        if (xSemaphoreTake(i2c_mutex, pdMS_TO_TICKS(100)) == pdTRUE)
        {
            esp_err_t ret = ESP_OK;
            ret |= ina226_get_shunt_voltage(&ina226, &data.shunt_voltage);
            ret |= ina226_get_bus_voltage(&ina226, &data.bus_voltage);
            ret |= ina226_get_current(&ina226, &data.current);
            ret |= ina226_get_power(&ina226, &data.power);
            xSemaphoreGive(i2c_mutex);

            if (ret != ESP_OK)
            {
                ESP_LOGE(TAG, "INA226 read error: %d", ret);
            }
            else
            {
                if (data.current > INA226_MAX_CURRENT)
                {
                    ESP_LOGW(TAG, "Current over limit! Motor OFF");
                    set_moto(0);
                }
                xQueueSend(ina226_queue, &data, 0);
            }
        }
        else
        {
            ESP_LOGE(TAG, "Failed to take I2C mutex");
        }
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

void ina226_printf_task(void *arg)
{
    ina226_data_t data;
    while (1)
    {
        if (moto_status == LEISURE)
        {
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }
        if (xQueueReceive(ina226_queue, &data, pdMS_TO_TICKS(3000)) == pdTRUE)
        {
            ESP_LOGI(TAG, "Shunt: %.6f V | Bus: %.3f V | Current: %.3f A | Power: %.3f W", data.shunt_voltage,
                     data.bus_voltage, data.current, data.power);
        }
        else
        {
            ESP_LOGE(TAG, "Queue receive failed");
        }
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}
void ina226_task_init(void)
{
    ina226_queue = xQueueCreate(4, sizeof(ina226_data_t));
    xTaskCreate(ina226_printf_task, "ina226_printf_task", 2048, NULL, 5, NULL);
    xTaskCreate(ina226_monitor_task, "ina226_monitor_task", 4096, NULL, 5, NULL);
}
