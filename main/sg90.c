#include "common.h"

static const char *TAG = "SG90";
uint8_t            sg90_plan_close = 1;
// 你可以从伺服数据表中得到这些值，脉冲宽度在500到2500微秒之间变化(0.5ms~2.5ms)
#define SERVO_MIN_PULSEWIDTH_US (500)  // 以微秒为单位的最小脉冲宽度
#define SERVO_MAX_PULSEWIDTH_US (2500) // 以微秒为单位的最大脉冲宽度
#define SERVO_MAX_DEGREE        (180)  // 伺服电机可以旋转的最大角度

static inline uint32_t convert_servo_angle_to_duty_us(int angle)
{
    return (angle + SERVO_MAX_DEGREE) * (SERVO_MAX_PULSEWIDTH_US - SERVO_MIN_PULSEWIDTH_US) / (2 * SERVO_MAX_DEGREE) +
           SERVO_MIN_PULSEWIDTH_US;
}

// angle:SG90的角度
bool sg90_angle(uint8_t angle)
{
    esp_err_t ret = ESP_OK;
    ESP_LOGI(TAG, "Angle of rotation: %d", angle);
    ret = mcpwm_set_duty_in_us(MCPWM_UNIT_0, MCPWM_TIMER_0, MCPWM_OPR_A, convert_servo_angle_to_duty_us(angle));
    vTaskDelay(pdMS_TO_TICKS(100)); // 增加延时，由于伺服旋转需要时间，一般在5V电源下100ms/60度旋转
    if (ret == ESP_OK)
    {
        return true;
    }
    else
    {
        return false;
    }
}

void sg90_init(void)
{
    mcpwm_gpio_init(MCPWM_UNIT_0, MCPWM0A, CONTROL_M3);

    mcpwm_config_t pwm_config = {
        .frequency = 50, // 频率= 50Hz，即每个伺服电机的时间周期应为20ms
        .cmpr_a = 0,     // PWMxA的占空比= 0
        .counter_mode = MCPWM_UP_COUNTER,
        .duty_mode = MCPWM_DUTY_MODE_0,
    };
    mcpwm_init(MCPWM_UNIT_0, MCPWM_TIMER_0, &pwm_config);
    ESP_ERROR_CHECK(mcpwm_set_duty_in_us(MCPWM_UNIT_0, MCPWM_TIMER_0, MCPWM_OPR_A, convert_servo_angle_to_duty_us(0)));
}
