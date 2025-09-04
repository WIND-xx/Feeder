/**
 * @file hx711.c
 * @brief HX711 称重传感器驱动程序
 * @version 2.0
 * @date 2023-12-01
 */

#include "common.h"
#include <math.h>
#include <stdlib.h>

// 日志标签
static const char *TAG = "HX711";

// 常量定义
#define CLOCK_DELAY_US            20      // 时钟延迟（微秒）
#define FILTER_SAMPLE_SIZE        20      // 滤波采样次数
#define FILTER_DISCARD_COUNT      2       // 滤波丢弃数据个数（首尾各丢弃2个）
#define WEIGHT_TASK_DELAY_MS      500     // 重量测量任务周期（毫秒）
#define WEIGHT_TASK_STACK_SIZE    6144    // 任务栈大小（6KB）
#define WEIGHT_TASK_PRIORITY      6       // 任务优先级
#define HX711_READY_TIMEOUT_MS    100     // HX711就绪超时时间（毫秒）
#define DEFAULT_HX711_STD         8602680 // 默认HX711标准值
#define DEFAULT_CALIBRATION_VALUE 50680.0 // 默认校准值

// 静态函数声明
static int  compare_uint32(const void *a, const void *b);
static void hx711_delay_us(uint32_t us);

// 模块变量
static hx711_gain gain_config = eGAIN_64;
static uint32_t   hx711_std_value = 0;
static float      calibration_factor = 0;
static int32_t    raw_diff_value = 0;
uint16_t          weight_data = 0; // 单位：克

/**
 * @brief 微秒级延迟函数
 * @param us 延迟时间（微秒）
 */
static void hx711_delay_us(uint32_t us)
{
    if (us < 1000)
    {
        ets_delay_us(us);
    }
    else
    {
        vTaskDelay(pdMS_TO_TICKS((us + 500) / 1000));
    }
}

/**
 * @brief 比较函数用于qsort排序
 */
static int compare_uint32(const void *a, const void *b)
{
    uint32_t val_a = *(const uint32_t *)a;
    uint32_t val_b = *(const uint32_t *)b;

    if (val_a < val_b) return -1;
    if (val_a > val_b) return 1;
    return 0;
}

/**
 * @brief 读取HX711原始数据
 * @return 读取到的原始数据值
 */
uint32_t hx711_read(void)
{
    uint32_t value = 0;
    uint32_t timeout = 0;

    // 等待芯片就绪
    while (gpio_get_level(DIO_PIN))
    {
        vTaskDelay(1);
        if (timeout++ > HX711_READY_TIMEOUT_MS)
        {
            ESP_LOGW(TAG, "HX711 not ready, timeout");
            return 0;
        }
    }

    // 启动读取序列
    gpio_set_level(CLK_PIN, LOW);

    // 进入临界区（禁用中断）
    portDISABLE_INTERRUPTS();

    // 读取24位数据
    for (int i = 0; i < 24; i++)
    {
        gpio_set_level(CLK_PIN, HIGH);
        hx711_delay_us(CLOCK_DELAY_US);

        value = value << 1;
        gpio_set_level(CLK_PIN, LOW);
        hx711_delay_us(CLOCK_DELAY_US);

        if (gpio_get_level(DIO_PIN))
        {
            value++;
        }
    }

    // 设置下一次读取的通道和增益
    for (unsigned int i = 0; i < gain_config; i++)
    {
        gpio_set_level(CLK_PIN, HIGH);
        hx711_delay_us(CLOCK_DELAY_US);
        gpio_set_level(CLK_PIN, LOW);
        hx711_delay_us(CLOCK_DELAY_US);
    }

    // 退出临界区（启用中断）
    portENABLE_INTERRUPTS();

    // 转换补码到原码
    value = value ^ 0x800000;

    return value;
}

/**
 * @brief 中值滤波处理
 * @param sample_count 采样次数
 * @return 滤波后的值
 */
uint32_t filter_read(int sample_count)
{
    if (sample_count <= FILTER_DISCARD_COUNT * 2)
    {
        ESP_LOGE(TAG, "Sample count too small for filtering");
        return hx711_read();
    }

    uint32_t *samples = malloc(sample_count * sizeof(uint32_t));
    if (!samples)
    {
        ESP_LOGE(TAG, "Memory allocation failed for filtering");
        return hx711_read();
    }

    // 采集多个样本
    for (int i = 0; i < sample_count; i++)
    {
        samples[i] = hx711_read();
        vTaskDelay(5 / portTICK_PERIOD_MS);
    }

    // 排序样本
    qsort(samples, sample_count, sizeof(uint32_t), compare_uint32);

    // 计算中间值的和（丢弃首尾各FILTER_DISCARD_COUNT个）
    uint64_t sum = 0;
    for (int i = FILTER_DISCARD_COUNT; i < sample_count - FILTER_DISCARD_COUNT; i++)
    {
        sum += samples[i];
    }

    // 释放内存
    free(samples);

    // 返回平均值
    return (uint32_t)(sum / (sample_count - 2 * FILTER_DISCARD_COUNT));
}

/**
 * @brief 去皮/归零操作
 */
void change_hx711_std(void)
{
    hx711_std_value = filter_read(FILTER_SAMPLE_SIZE);
    ESP_LOGI(TAG, "New zero value: %lu", hx711_std_value);
    hx711_to_nvs(1, hx711_std_value);
}

/**
 * @brief 校准HX711
 * @param known_weight 已知重量（克）
 */
void calibration_hx711(int known_weight)
{
    if (known_weight <= 0)
    {
        ESP_LOGE(TAG, "Invalid known weight for calibration: %d", known_weight);
        return;
    }

    uint32_t raw_value = filter_read(FILTER_SAMPLE_SIZE);
    raw_diff_value = raw_value - hx711_std_value;

    if (raw_diff_value == 0)
    {
        ESP_LOGE(TAG, "No difference detected for calibration");
        return;
    }

    calibration_factor = raw_diff_value / (known_weight / 1000.0f);
    uint32_t calibration_stored = (uint32_t)(calibration_factor * 1000); // 扩大1000倍存入NVS

    ESP_LOGI(TAG, "Calibration: diff=%ld, weight=%dg, factor=%.3f", raw_diff_value, known_weight, calibration_factor);

    hx711_to_nvs(2, calibration_stored);
}

/**
 * @brief 重量测量任务
 * @param pvParameters 任务参数（未使用）
 */
void weight_task(void *pvParameters)
{
    ESP_LOGI(TAG, "Weight measurement task started");

    // 从NVS加载校准数据
    uint32_t calibration_stored = 0;
    nvs_to_hx711(&hx711_std_value, &calibration_stored);

    // 设置默认值（如果NVS中没有有效数据）
    if (hx711_std_value == 0)
    {
        hx711_std_value = DEFAULT_HX711_STD;
        ESP_LOGW(TAG, "Using default HX711 std value: %lu", hx711_std_value);
    }

    if (calibration_stored == 0)
    {
        calibration_factor = DEFAULT_CALIBRATION_VALUE;
        ESP_LOGW(TAG, "Using default calibration factor: %.3f", calibration_factor);
    }
    else
    {
        calibration_factor = calibration_stored / 1000.0f;
    }

    vTaskDelay(1000 / portTICK_PERIOD_MS);

    while (1)
    {
        // 读取并滤波原始数据
        uint32_t raw_value = filter_read(FILTER_SAMPLE_SIZE);

        // 计算与标准值的差异
        raw_diff_value = raw_value - hx711_std_value;

        // 计算重量（克）
        if (calibration_factor != 0)
        {
            weight_data = (raw_diff_value / calibration_factor) * 1000.0f;
        }
        else
        {
            weight_data = 0;
            ESP_LOGW(TAG, "Calibration factor is zero");
        }

        ESP_LOGD(TAG, "Raw: %lu, Diff: %ld, Cal: %.3f, Weight: %.3fg", raw_value, raw_diff_value, calibration_factor,
                 weight_data);

        vTaskDelay(pdMS_TO_TICKS(WEIGHT_TASK_DELAY_MS));
    }
}

/**
 * @brief 初始化HX711
 */
void hx711_init(void)
{
    ESP_LOGI(TAG, "Initializing HX711");

    // 配置CLK引脚为输出
    gpio_config_t io_conf = {.pin_bit_mask = (1ULL << CLK_PIN),
                             .mode = GPIO_MODE_OUTPUT,
                             .pull_up_en = GPIO_PULLUP_DISABLE,
                             .pull_down_en = GPIO_PULLDOWN_DISABLE,
                             .intr_type = GPIO_INTR_DISABLE};
    gpio_config(&io_conf);

    // 配置DIO引脚为输入
    io_conf.pin_bit_mask = (1ULL << DIO_PIN);
    io_conf.mode = GPIO_MODE_INPUT;
    gpio_config(&io_conf);

    // 设置默认增益
    gain_config = eGAIN_64;

    // 创建重量测量任务
    BaseType_t result =
        xTaskCreate(weight_task, "hx711_task", WEIGHT_TASK_STACK_SIZE, NULL, WEIGHT_TASK_PRIORITY, NULL);

    if (result != pdPASS)
    {
        ESP_LOGE(TAG, "Failed to create weight measurement task");
    }
    else
    {
        ESP_LOGI(TAG, "HX711 initialization completed");
    }
}
