/**
 * @file pwm.c
 * @author LiuYang (new0youth@qq.com)
 * @brief
 * @version 1.0
 * @date 2023-03-13
 *
 * @copyright Copyright (c) 2023
 *
 */
#include "common.h"
#include "pwm_tools.h"
#include "mqtt_tools.h"
#include "esp32_sys_nvs.h"
#define LEDC_TIMER     LEDC_TIMER_0
#define LEDC_MODE      LEDC_LOW_SPEED_MODE
#define LEDC_CHANNEL   LEDC_CHANNEL_0
#define LEDC_DUTY_RES  LEDC_TIMER_13_BIT // 设置占空比分辨率(0~8192)
#define LEDC_DUTY      (0)               // 设置占空比为 50%. ((2^13) * 50%)- 1 = 4095
#define LEDC_FREQUENCY (2000)            // 设置频率，单位是Hz，一秒内产生多少次周期。  A4095推荐频率500Hz~30KHz

#if RELAY == 0
void close_dianji_1(void)
{
    esp_err_t stop_ret = ESP_FAIL;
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
 * @brief 初始化LEDC PWM相关参数
 *
 */
#if RELAY == 0
static void ledc_init(void)
{
    // 准备并应用LEDC PWM定时器配置
    ledc_timer_config_t ledc_timer = {.speed_mode = LEDC_MODE,
                                      .timer_num = LEDC_TIMER,
                                      .duty_resolution = LEDC_DUTY_RES,
                                      .freq_hz = LEDC_FREQUENCY, // 设置输出频率为5kHz
                                      .clk_cfg = LEDC_AUTO_CLK};
    ESP_ERROR_CHECK(ledc_timer_config(&ledc_timer));

    // 准备并应用LEDC PWM通道配置
    ledc_channel_config_t ledc_channel = {.speed_mode = LEDC_MODE,
                                          .channel = LEDC_CHANNEL,
                                          .timer_sel = LEDC_TIMER,
                                          .intr_type = LEDC_INTR_DISABLE,
                                          .gpio_num = LEDC_OUTPUT_IO,
                                          .duty = 0, // 设置初始占空比为0%
                                          .hpoint = 0};
    ESP_ERROR_CHECK(ledc_channel_config(&ledc_channel));
}
#endif
/**
 * @brief Set the moto object
 *
 * @param data 投食功率
 * @return int 返回值
 */
#if RELAY == 0
bool set_moto(uint32_t data)
{
    esp_err_t set_ret = ESP_FAIL, run_ret = ESP_FAIL;
    bool      m3_ret = false;
    if (data >= 1 && data <= 3)
    {
        sg90_plan_close = 0;
        m3_ret = sg90_angle(180);
        data = (data + 1) * 1024 + 4095;
        // data = data * 1024 + 4095;
        printf("speed data = %d\n", data);
        // // 设置占空比
        // ESP_ERROR_CHECK(ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, 4095));
        // // 更新应用新的占空比值
        // ESP_ERROR_CHECK(ledc_update_duty(LEDC_MODE, LEDC_CHANNEL));
        // vTaskDelay(500 / portTICK_PERIOD_MS);
        // 设置占空比
        set_ret = ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, data);
        // 更新应用新的占空比值
        run_ret = ledc_update_duty(LEDC_MODE, LEDC_CHANNEL);
        if (set_ret != ESP_OK || run_ret != ESP_OK || m3_ret != true)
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
    else if (data == 0) // 挡位为0，则关闭PWM，电平置低
    {
        gpio_set_level(CONTROL_M2, 0);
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
        gpio_set_level(CONTROL_M1, 0);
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
#endif

/**
 * @brief ledc生成pwm波初始化函数
 *
 */
void pwm_init(void)
{
#if RELAY == 0
    // 设置LEDC外围配置
    ledc_init();
    // 设置占空比为50%
    ESP_ERROR_CHECK(ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, LEDC_DUTY));
    // 更新应用新的占空比值
    ESP_ERROR_CHECK(ledc_update_duty(LEDC_MODE, LEDC_CHANNEL));
    sg90_init();
#elif RELAY == 1
    gpio_reset_pin(CONTROL_M1);
    gpio_set_direction(CONTROL_M1, GPIO_MODE_INPUT_OUTPUT_OD);
    gpio_set_level(CONTROL_M1, 0);
    sg90_init();
#endif
}
