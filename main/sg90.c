#include "common.h"
#include "driver/ledc.h"
#include <math.h>

static const char *TAG = "SG90";
uint8_t            sg90_plan_close = 1;
static uint8_t     current_angle = 0; // 记录当前角度

// 舵机硬件参数
#define SG90_LEDc_TIMER    LEDC_TIMER_0
#define SG90_LEDC_MODE     LEDC_LOW_SPEED_MODE
#define SG90_LEDC_CHANNEL  LEDC_CHANNEL_0
#define SG90_LEDC_GPIO     CONTROL_M3
#define SG90_LEDC_DUTY_RES LEDC_TIMER_16_BIT
#define SG90_FREQ_HZ       50
#define SERVO_MIN_PULSE_US 500
#define SERVO_MAX_PULSE_US 2500
#define SERVO_MAX_DEGREE   180

// 平滑控制参数
#define STEP_DELAY_MS       20 // 每步延时(10-30ms)
#define MAX_STEP_ANGLE      2  // 线性插值每步最大角度
#define S_CURVE_ACCEL_STEPS 5  // S曲线加速/减速步数

// 算法选择（通过条件编译切换）
// #define SMOOTH_ALGORITHM 1     // 1: 线性插值算法
#define SMOOTH_ALGORITHM 2 // 2: S曲线算法（默认使用线性插值）

#define PWM_PERIOD_US (1000000 / SG90_FREQ_HZ)

/**
 * 角度转占空比
 */
static uint32_t angle_to_duty(uint8_t angle)
{
    if (angle > SERVO_MAX_DEGREE) angle = SERVO_MAX_DEGREE;
    uint32_t pulse_us = SERVO_MIN_PULSE_US + (angle * (SERVO_MAX_PULSE_US - SERVO_MIN_PULSE_US)) / SERVO_MAX_DEGREE;
    return (pulse_us * (1 << SG90_LEDC_DUTY_RES)) / PWM_PERIOD_US;
}

/**
 * 1. 线性插值算法
 */
#if defined(SMOOTH_ALGORITHM) && SMOOTH_ALGORITHM == 1
#define USE_LINEAR_ALGORITHM
#elif !defined(SMOOTH_ALGORITHM) // 默认使用线性算法
#define USE_LINEAR_ALGORITHM
#endif

#ifdef USE_LINEAR_ALGORITHM
static bool sg90_smooth_linear(uint8_t target_angle)
{
    if (target_angle > SERVO_MAX_DEGREE)
    {
        ESP_LOGE(TAG, "目标角度超出范围");
        return false;
    }

    int16_t angle_diff = target_angle - current_angle;
    if (angle_diff == 0) return true;

    int8_t   step_dir = angle_diff > 0 ? 1 : -1;
    uint16_t total_steps = abs(angle_diff) / MAX_STEP_ANGLE;
    if (abs(angle_diff) % MAX_STEP_ANGLE != 0) total_steps++;

    ESP_LOGI(TAG, "线性平滑转动：从%d到%d度，共%d步", current_angle, target_angle, total_steps);

    for (uint16_t i = 0; i < total_steps; i++)
    {
        if (i == total_steps - 1)
        {
            current_angle = target_angle;
        }
        else
        {
            current_angle += step_dir * MAX_STEP_ANGLE;
            if ((step_dir > 0 && current_angle > target_angle) || (step_dir < 0 && current_angle < target_angle))
            {
                current_angle = target_angle;
            }
        }

        esp_err_t ret = ledc_set_duty(SG90_LEDC_MODE, SG90_LEDC_CHANNEL, angle_to_duty(current_angle));
        if (ret != ESP_OK) return false;
        ret = ledc_update_duty(SG90_LEDC_MODE, SG90_LEDC_CHANNEL);
        if (ret != ESP_OK) return false;

        vTaskDelay(pdMS_TO_TICKS(STEP_DELAY_MS));
    }

    return true;
}
#endif

/**
 * 2. S曲线算法
 */
#if defined(SMOOTH_ALGORITHM) && SMOOTH_ALGORITHM == 2
#define USE_S_CURVE_ALGORITHM
#endif

#ifdef USE_S_CURVE_ALGORITHM
static bool sg90_smooth_s_curve(uint8_t target_angle)
{
    if (target_angle > SERVO_MAX_DEGREE)
    {
        ESP_LOGE(TAG, "目标角度超出范围");
        return false;
    }

    int16_t angle_diff = target_angle - current_angle;
    if (angle_diff == 0) return true;

    int8_t   step_dir = angle_diff > 0 ? 1 : -1;
    uint16_t total_angle = abs(angle_diff);
    uint16_t total_steps = total_angle;

    if (total_steps <= S_CURVE_ACCEL_STEPS * 2)
    {
        // 角度差小时自动切换为线性算法
        int8_t step_dir = angle_diff > 0 ? 1 : -1;
        for (uint16_t i = 0; i < total_steps; i++)
        {
            current_angle += step_dir;
            if ((step_dir > 0 && current_angle > target_angle) || (step_dir < 0 && current_angle < target_angle))
            {
                current_angle = target_angle;
            }

            esp_err_t ret = ledc_set_duty(SG90_LEDC_MODE, SG90_LEDC_CHANNEL, angle_to_duty(current_angle));
            if (ret != ESP_OK) return false;
            ret = ledc_update_duty(SG90_LEDC_MODE, SG90_LEDC_CHANNEL);
            if (ret != ESP_OK) return false;

            vTaskDelay(pdMS_TO_TICKS(STEP_DELAY_MS));
        }
        return true;
    }

    ESP_LOGI(TAG, "S曲线平滑转动：从%d到%d度，共%d步", current_angle, target_angle, total_steps);

    uint16_t accel_steps = S_CURVE_ACCEL_STEPS;
    uint16_t decel_steps = S_CURVE_ACCEL_STEPS;
    uint16_t cruise_steps = total_steps - accel_steps - decel_steps;

    for (uint16_t i = 0; i < total_steps; i++)
    {
        float t, progress;

        if (i < accel_steps)
        {
            t = (float)i / accel_steps;
            progress = t * t;
        }
        else if (i < accel_steps + cruise_steps)
        {
            progress = (float)(i - accel_steps) / cruise_steps * (1 - 2 * S_CURVE_ACCEL_STEPS / (float)total_steps) +
                       S_CURVE_ACCEL_STEPS / (float)total_steps;
        }
        else
        {
            t = (float)(i - accel_steps - cruise_steps) / decel_steps;
            progress = 1 - (1 - t) * (1 - t);
        }

        current_angle = current_angle + step_dir * round(progress * total_angle);

        if ((step_dir > 0 && current_angle > target_angle) || (step_dir < 0 && current_angle < target_angle))
        {
            current_angle = target_angle;
        }

        esp_err_t ret = ledc_set_duty(SG90_LEDC_MODE, SG90_LEDC_CHANNEL, angle_to_duty(current_angle));
        if (ret != ESP_OK) return false;
        ret = ledc_update_duty(SG90_LEDC_MODE, SG90_LEDC_CHANNEL);
        if (ret != ESP_OK) return false;

        vTaskDelay(pdMS_TO_TICKS(STEP_DELAY_MS));
    }

    return true;
}
#endif

/**
 * 对外接口：根据条件编译选择算法
 */
bool sg90_angle(uint8_t angle)
{
#ifdef USE_S_CURVE_ALGORITHM
    return sg90_smooth_s_curve(angle);
#else
    return sg90_smooth_linear(angle);
#endif
}

/**
 * 初始化舵机
 */
void sg90_init(void)
{
    ledc_timer_config_t timer_config = {.speed_mode = SG90_LEDC_MODE,
                                        .timer_num = SG90_LEDc_TIMER,
                                        .duty_resolution = SG90_LEDC_DUTY_RES,
                                        .freq_hz = SG90_FREQ_HZ,
                                        .clk_cfg = LEDC_AUTO_CLK};
    ESP_ERROR_CHECK(ledc_timer_config(&timer_config));

    ledc_channel_config_t channel_config = {.speed_mode = SG90_LEDC_MODE,
                                            .channel = SG90_LEDC_CHANNEL,
                                            .timer_sel = SG90_LEDc_TIMER,
                                            .intr_type = LEDC_INTR_DISABLE,
                                            .gpio_num = SG90_LEDC_GPIO,
                                            .duty = 0,
                                            .hpoint = 0};
    ESP_ERROR_CHECK(ledc_channel_config(&channel_config));

    current_angle = 0;
    ledc_set_duty(SG90_LEDC_MODE, SG90_LEDC_CHANNEL, angle_to_duty(current_angle));
    ledc_update_duty(SG90_LEDC_MODE, SG90_LEDC_CHANNEL);
    vTaskDelay(pdMS_TO_TICKS(100));

#ifdef USE_S_CURVE_ALGORITHM
    ESP_LOGI(TAG, "SG90舵机初始化完成");
#else
    ESP_LOGI(TAG, "SG90舵机初始化完成");
#endif
}
