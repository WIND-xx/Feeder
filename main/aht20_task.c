#include "aht20_task.h"
#include "unity.h" // 核心测试宏定义

static const char *TAG = "aht20_task";

#define I2C_MASTER_NUM     I2C_NUM_0 /*!< I2C port number for master dev */
#define I2C_MASTER_FREQ_HZ 100000    /*!< I2C master clock frequency */

TaskHandle_t  measure_task_handle; // aht20测量任务句柄
QueueHandle_t aht20_queue;         // aht20队列

uint32_t                  temperature_raw, humidity_raw; // aht20原始数据
aht20_data_t              aht20_data;
static i2c_bus_handle_t   i2c_bus;
static aht20_dev_handle_t aht20 = NULL;

void aht20_measure_task(void *arg)
{
    const i2c_config_t i2c_bus_conf = {.mode = I2C_MODE_MASTER,
                                       .sda_io_num = I2C_MASTER_SDA_IO,
                                       .sda_pullup_en = GPIO_PULLUP_ENABLE,
                                       .scl_io_num = I2C_MASTER_SCL_IO,
                                       .scl_pullup_en = GPIO_PULLUP_ENABLE,
                                       .master.clk_speed = I2C_MASTER_FREQ_HZ};
    i2c_bus = i2c_bus_create(I2C_MASTER_NUM, &i2c_bus_conf);
    TEST_ASSERT_NOT_NULL_MESSAGE(i2c_bus, "i2c_bus create returned NULL");

    aht20_i2c_config_t i2c_conf = {
        .bus_inst = i2c_bus,
        .i2c_addr = AHT20_ADDRRES_0,
    };

    aht20_new_sensor(&i2c_conf, &aht20);
    TEST_ASSERT_NOT_NULL_MESSAGE(aht20, "AHT20 create returned NULL");
    while (1)
    {
        float temperature = 0, humidity = 0;

        if (xSemaphoreTake(i2c_mutex, portMAX_DELAY) == pdTRUE)
        {
            aht20_read_temperature_humidity(aht20, &temperature_raw, &temperature, &humidity_raw, &humidity);
            xSemaphoreGive(i2c_mutex);
        }
        sprintf(aht20_data.humidity, "%2.0f", humidity);
        sprintf(aht20_data.temperature, "%2.2f", temperature);
        // ESP_LOGI(TAG, "%-20s: %s%%", "humidity is", aht20_data.humidity);
        // ESP_LOGI(TAG, "%-20s: %s°C", "temperature is", aht20_data.temperature);
        xQueueSend(aht20_queue, &aht20_data, 0);
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

void aht20_init(void)
{
    aht20_queue = xQueueCreate(2, sizeof(aht20_data_t));
    xTaskCreate(aht20_measure_task, "aht20_measure_task", 4096, NULL, 5, &measure_task_handle);
}
