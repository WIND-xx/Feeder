/**
 * @file pwm.c
 * @author LiuYang (new0youth@qq.com)
 * @brief 使用LEDC驱动的PWM控制实现
 * @version 1.0
 * @date 2025-09-02
 *
 * @copyright Copyright (c) 2023
 *
 */
#include "common.h"
#include "driver/ledc.h" // 引入LEDC驱动头文件

// LEDC配置参数
#define LEDC_TIMER     LEDC_TIMER_0        // 使用的LEDC定时器
#define LEDC_MODE      LEDC_LOW_SPEED_MODE // 低速模式
#define LEDC_CHANNEL   LEDC_CHANNEL_0      // 使用的LEDC通道
#define LEDC_GPIO_PIN  LEDC_OUTPUT_IO      // 复用原来的输出引脚定义
#define LEDC_DUTY_RES  LEDC_TIMER_13_BIT   // 占空比分辨率(0~8191)
#define LEDC_FREQUENCY 2000                // 频率设置，单位Hz

#if RELAY == 0
void close_dianji_1(void)
{
    esp_err_t stop_ret = ESP_FAIL;
    // 使用LEDC停止PWM输出
    stop_ret = ledc_stop(LEDC_MODE, LEDC_CHANNEL, 0);

    if (stop_ret != ESP_OK)
    {
        ESP_LOGI("MOTO CONTROL", "关闭投食电机1失败!!!");
        ledc_stop(LEDC_MODE, LEDC_CHANNEL, 0);
    }
}
#elif RELAY == 1
void close_dianji_1(void)
{
    gpio_set_level(CONTROL_M1, 0);
}
#endif

/**
 * @brief 初始化LEDC相关参数
 *
 */
#if RELAY == 0
static void ledc_init_config(void)
{
    // 配置LEDC定时器
    ledc_timer_config_t timer_config = {
        .speed_mode = LEDC_MODE,
        .timer_num = LEDC_TIMER,
        .duty_resolution = LEDC_DUTY_RES,
        .freq_hz = LEDC_FREQUENCY, // 设置输出频率
        .clk_cfg = LEDC_AUTO_CLK   // 自动选择时钟源
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_config));

    // 配置LEDC通道
    ledc_channel_config_t channel_config = {.speed_mode = LEDC_MODE,
                                            .channel = LEDC_CHANNEL,
                                            .timer_sel = LEDC_TIMER,        // 绑定到上面配置的定时器
                                            .intr_type = LEDC_INTR_DISABLE, // 禁用中断
                                            .gpio_num = LEDC_GPIO_PIN,      // 输出引脚
                                            .duty = 0,                      // 初始占空比0
                                            .hpoint = 0};
    ESP_ERROR_CHECK(ledc_channel_config(&channel_config));
}
#endif

/**
 * @brief 设置电机参数
 *
 * @param data 投食功率
 * @return bool 返回值
 */
#if RELAY == 0
bool set_moto(uint32_t data)
{
    esp_err_t set_ret = ESP_FAIL;
    bool      m3_ret = false;

    if (data >= 1 && data <= 3)
    {
        sg90_plan_close = 0;
        m3_ret = sg90_angle(180);

        // 计算占空比 (1-3档映射到LEDC的分辨率范围)
        // LEDC_DUTY_RES为13位时，最大占空比为8191
        uint32_t max_duty = (1 << LEDC_DUTY_RES) - 1; // 计算最大占空比
        uint32_t duty = (data + 1) * (max_duty / 5);  // 按比例分配占空比
        if (duty > max_duty)
        {
            duty = max_duty;
        }

        printf("speed data = %d, duty = %d, max_duty = %d\n", data, duty, max_duty);

        // 设置占空比
        set_ret = ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, duty);
        // 更新占空比
        set_ret |= ledc_update_duty(LEDC_MODE, LEDC_CHANNEL);

        if (set_ret != ESP_OK || m3_ret != true)
        {
            ESP_LOGI("MOTO CONTROL", "开启投食电机1失败!!!");
            ledc_stop(LEDC_MODE, LEDC_CHANNEL, 0);
            gpio_set_level(CONTROL_M2, 0);
            sg90_angle(0);
            return false;
        }
        else
        {
            moto_status = RUNING;
            ESP_LOGI("MOTO CONTROL", "开启投食电机1~~~");
            return true;
        }
    }
    else if (data == 0) // 挡位为0，则关闭PWM
    {
        gpio_set_level(CONTROL_M2, 0);
        ledc_stop(LEDC_MODE, LEDC_CHANNEL, 0);
        moto_status = LEISURE;
        sg90_plan_close = 1;
        ESP_LOGI("MOTO CONTROL", "关闭投食电机1!!!");
        return true;
    }
    else
    {
        ESP_LOGI("MOTO CONTROL", "档位错误 !!!");
    }
    return true;
}
#elif RELAY == 1
int get_moto(void)
{
    return gpio_get_level(CONTROL_M1);
}

bool set_moto(uint32_t data)
{
    if (data >= 1 && data <= 3)
    {
        sg90_plan_close = 0;
        sg90_angle(165);

        gpio_set_level(CONTROL_M1, 1);
        moto_status = RUNING;
        ESP_LOGI("MOTO CONTROL", "开启投食电机1~~~");
        return true;
    }
    else if (data == 0) // 挡位为0，则关闭PWM，电平置低
    {
        gpio_set_level(CONTROL_M2, 0);
        moto_status = LEISURE;
        sg90_plan_close = 1;
        ESP_LOGI("MOTO CONTROL", "关闭推杆电机2!!!");
        return true;
    }
    else
    {
        ESP_LOGI("MOTO CONTROL", "档位错误 !!!");
    }
    return false;
}
#endif

/**
 * @brief LEDC初始化函数
 *
 */
void pwm_init(void)
{
#if RELAY == 0
    // 初始化LEDC配置
    ledc_init_config();
    sg90_init();
#elif RELAY == 1
    gpio_reset_pin(CONTROL_M1);
    gpio_set_direction(CONTROL_M1, GPIO_MODE_INPUT_OUTPUT);
    gpio_set_level(CONTROL_M1, 0);

    gpio_reset_pin(CONTROL_M2);
    gpio_set_direction(CONTROL_M2, GPIO_MODE_OUTPUT);
    gpio_set_level(CONTROL_M2, 0);
    sg90_init();
#endif
}
