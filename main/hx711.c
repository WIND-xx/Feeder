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
// static const char *TAG = "HX711_METER";
hx711_gain gain_data = 0;
uint32_t hx711_std = 0;
float calibration_value = 0;
int32_t diff_value = 0;
int32_t weight_data = 0; // 单位克
/**
 * @brief
 *
 * @return unsigned long
 */
unsigned long hx711_read(void)
{
    unsigned long value = 0;
    // wait for the chip to become ready
    while (gpio_get_level(DIO_PIN))
    {
        vTaskDelay(10 / portTICK_PERIOD_MS);
    }
    gpio_set_level(CLK_PIN, LOW);
    //--- Enter critical section ----
    portDISABLE_INTERRUPTS();
    for (int i = 0; i < 24; i++)
    {
        gpio_set_level(CLK_PIN, HIGH);
        ets_delay_us(CLOCK_DELAY_US);
        value = value << 1;
        gpio_set_level(CLK_PIN, LOW);
        ets_delay_us(CLOCK_DELAY_US);
        if (gpio_get_level(DIO_PIN))
            value++;
    }
    // set the channel and the gain factor for the next reading using the clock pin
    for (unsigned int i = 0; i < gain_data; i++)
    {
        gpio_set_level(CLK_PIN, HIGH);
        ets_delay_us(CLOCK_DELAY_US);
        gpio_set_level(CLK_PIN, LOW);
        ets_delay_us(CLOCK_DELAY_US);
    }
    portENABLE_INTERRUPTS();
    //--- Exit critical section ----
    value = value ^ 0x800000;
    return (value);
}
/**
 * @brief 中值滤波 丢掉前两个和最后两个数据
 *
 * @param times 一共采集次数
 * @return unsigned long
 */
uint32_t filter_read(int times)
{
    uint8_t count, i, j;
    uint32_t temp = 0, sum = 0;
    uint32_t value_buf[times];

    for (count = 0; count < times; count++)
    {
        value_buf[count] = hx711_read();
        vTaskDelay(5 / portTICK_PERIOD_MS);
    }
    // 从小到大排序，冒泡法排序
    for (j = 0; j < times - 1; j++)
    {
        for (i = 0; i < times - j - 1; i++)
        {
            if (value_buf[i] > value_buf[i + 1])
            {
                temp = value_buf[i];
                value_buf[i] = value_buf[i + 1];
                value_buf[i + 1] = temp;
            }
        }
    }
    // printf("原数据列表value_buf:");
    // for( count = 0; count < times; count++ ) //丢掉第一和最后一位
    // {
    //     printf("  %d", value_buf[count]);
    // }
    // printf("\n");
    // printf("去值后列表value_buf:");
    for (count = 2; count < times - 2; count++) // 丢掉第一和最后一位
    {
        sum += value_buf[count];
        // printf("  %d", value_buf[count]);
    }
    // printf("\n");
    // printf("中值滤波后总值 = %d, 平均值(最后重量原数据) = %d\n", sum, sum / ( times - 4 ));
    return (sum / (times - 4));
}

/**
 * @brief 去皮、归零
 *
 */
void change_hx711_std(void)
{
    hx711_std = filter_read(20);
    printf("hx711_std = %ld\n", hx711_std);
    hx711_to_nvs(1, hx711_std);
}
/**
 * @brief 校准HX711，获取校准值
 *
 * @param data 传入的校准值，实际放置的砝码重量单位g
 */
void calibration_hx711(int data)
{
    uint32_t calibration_value_temp = 0;
    calibration_value = diff_value / (data / 1000.0);
    calibration_value_temp = calibration_value * 1000; // 扩大1000倍再存入NVS
    printf("diff_value = %ld, data = %d", diff_value, data);
    printf("calibration_value = %0.3f， calibration_value_temp = %ld\n", calibration_value, calibration_value_temp);
    hx711_to_nvs(2, calibration_value_temp);
}

/**
 * @brief 测量重量线程
 *
 * @param pvParameters
 */
void weight_Task(void *pvParameters)
{
    uint32_t temp = 0;
    float weight_temp = 0;
    uint32_t calibration_value_temp = 0;
    nvs_to_hx711(&hx711_std, &calibration_value_temp);
    calibration_value = calibration_value_temp / 1000.0;
    if (hx711_std == 0)
    {
        hx711_std = 8602680; // 实际值还需要根据实际情况编写。（8459016）
    }
    if (calibration_value_temp == 0)
    {
        calibration_value = 50680.0; // 1kg的差值（55000）
    }
    vTaskDelay(1000 / portTICK_PERIOD_MS);
    while (1)
    {
        temp = filter_read(20);
        // temp2 = filter_read(20);
        // temp = (temp+temp2)/2;
        int32_t diff_temp = temp - hx711_std;
        // diff_value = abs(diff_temp);
        diff_value = diff_temp;
        weight_temp = diff_value / calibration_value;
        weight_data = weight_temp * 1000;
        printf("形变值 = %ld, 归零值 = %ld, 校准值 = %0.3f, 克值 = %ld\r\n", diff_value, hx711_std, calibration_value,
               weight_data);

        vTaskDelay(500 / portTICK_PERIOD_MS);
    }
}

void weight_init(void)
{
    gpio_config_t io_conf;
    io_conf.intr_type = GPIO_INTR_DISABLE;
    io_conf.mode = GPIO_MODE_OUTPUT;
    io_conf.pin_bit_mask = (1UL << CLK_PIN);
    io_conf.pull_down_en = 0;
    io_conf.pull_up_en = 0;
    gpio_config(&io_conf);

    io_conf.intr_type = GPIO_INTR_DISABLE;
    io_conf.pin_bit_mask = (1UL << DIO_PIN);
    io_conf.mode = GPIO_MODE_INPUT;
    io_conf.pull_up_en = 0;
    gpio_config(&io_conf);

    gain_data = eGAIN_64;

    xTaskCreate(weight_Task, "hx711_Task", 1024 * 6, NULL, 6, NULL);
}
