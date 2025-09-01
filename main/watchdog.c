/**
 * @file watchdog.c
 * @author LiuYang (new0youth@qq.com)
 * @brief
 * @version 1.0
 * @date 2023-06-08
 *
 * @copyright Copyright (c) 2023
 *
 */
#include "common.h"

static const char *TAG0 = "MONITOR";
uint16_t           feed_time = 0; // 投食时间记时间(本次投食时间)
uint16_t           feed_max = 0;  // 限定最长投食时间

/**
 * @brief 看门狗及系统监视线程
 *
 * @param pvParameters
 */
void monitor_task(void *pvParameters)
{
    uint16_t delay_sg90 = 0;
    nvs_to_feedmax(&feed_max);
    if (feed_max == 0)
    {
        feed_max = FEED_TIME_MAX;
        ESP_LOGI(TAG0, "使用默认限定时间 = %d", feed_max);
    }
    gpio_reset_pin(RUNING_LED);
    gpio_set_direction(RUNING_LED, GPIO_MODE_OUTPUT);

    gpio_reset_pin(WATCH_DOG);
    gpio_set_direction(WATCH_DOG, GPIO_MODE_OUTPUT);

    gpio_reset_pin(CONFIG_KEY);
    gpio_set_direction(CONFIG_KEY, GPIO_MODE_INPUT);

    gpio_reset_pin(CONTROL_M2);
    gpio_set_direction(CONTROL_M2, GPIO_MODE_OUTPUT);
    gpio_set_level(CONTROL_M2, 0);

    gpio_reset_pin(NETING_LED);
    gpio_set_direction(NETING_LED, GPIO_MODE_OUTPUT);
    gpio_set_level(NETING_LED, 1);

    while (true)
    {
        /* 运行灯和看门狗喂狗 */
        gpio_set_level(RUNING_LED, 0);
        gpio_set_level(WATCH_DOG, 0);
        vTaskDelay(500 / portTICK_PERIOD_MS);
        gpio_set_level(RUNING_LED, 1);
        gpio_set_level(WATCH_DOG, 1);
        vTaskDelay(500 / portTICK_PERIOD_MS);

        /* 限定投食时间 */
        if (moto_status == RUNING)
        {
            feed_time++;
            ESP_LOGI(TAG0, "自动关闭倒计时 = %d", feed_max - feed_time);
            if (feed_time == 3) // 监听抛食电机开始后三秒再执行推杆电机
            {
                ESP_LOGI("MOTO CONTROL", "开启推杆电机2~~~");
                gpio_set_level(CONTROL_M2, 1);
            }

            if (feed_time >= feed_max) // 限定最久投食时间60s,后期调整为可配置。
            {
                if (moto_mode == KEY_MODE)
                {
                    if (set_moto(0))
                    {
                        replay_keyfeed(0);
                    }
                    else
                    {
                        replay_keyfeed(0);
                        vTaskDelay(500 / portTICK_PERIOD_MS);
                        printf("超时关闭投食错误!!!\r\n");
                        restart();
                    }
                }
                else if (moto_mode == APP_MODE)
                {
                    if (set_moto(0))
                    {
                        // replay_cloud("app_feed",200,feed_mqtt_id);
                        app_feed_timeout(0);
                    }
                    else
                    {
                        app_feed_timeout(0);
                        vTaskDelay(500 / portTICK_PERIOD_MS);
                        printf("超时关闭投食错误!!!\r\n");
                        restart();
                    }
                }
            }
        }
        else // 中途关闭投食重置最久投食时间。
        {
            feed_time = 0;
        }
        // 等待大概3秒延时后关闭SG90
        if (sg90_plan_close == 1)
        {
            delay_sg90++;
            if (delay_sg90 == 4)
            {
                close_dianji_1();
            }

            if (delay_sg90 == 5)
            {
                sg90_plan_close = 0;
                sg90_angle(0);
                delay_sg90 = 0;
            }
        }
        else
        {
            delay_sg90 = 0;
        }
        // 网络灯检测
        if (mqtt_private_flag)
        {
            gpio_set_level(NETING_LED, 0); // 网络灯亮
        }
        else
        {
            if ((mqtt_connect_flag == 1) && (mqtt_private_flag != 1))
            {
                gpio_set_level(NETING_LED, 0); // 网络灯亮
                vTaskDelay(100 / portTICK_PERIOD_MS);
                gpio_set_level(NETING_LED, 1); // 网络灯灭
                vTaskDelay(100 / portTICK_PERIOD_MS);
            }
            else
            {
                gpio_set_level(NETING_LED, 1); // 网络灯灭
            }
        }
    }
}
/**
 * @brief
 *
 * @param pvParameters
 */
void key_task(void *pvParameters)
{
    uint16_t button = 0;
    while (true)
    {
        if (gpio_get_level(CONFIG_KEY) == 0)
        {
            button++;
        }
        else
        {
            if (button > 10 && button < 1000) // 10秒及以内
            {
                printf("短按 = %0.2f 秒!!!\r\n", button * 0.01);
                // bool ret;
                if (moto_status == LEISURE)
                {

                    printf("开始按键投食!!! 速度:%0.2f %%\r\n", (6144.0 / 8192.0) * 100);
                    if (set_moto(3))
                    {
                        feed_time = 0;
                        moto_mode = KEY_MODE;
                        replay_keyfeed(3);
                    }
                }
                else
                {
                    printf("关闭按键投食!!! %d\r\n", 0);
                    if (set_moto(0))
                    {
                        moto_mode = NOT_MODE;
                        replay_keyfeed(0);
                    }
                }
            }
            if (button >= 1000) // 10秒及以上
            {
                printf("长按 = %0.2f 秒!!!\r\n", button * 0.01);
                factory_reset();
                vTaskDelay(100 / portTICK_PERIOD_MS);
                restart();
            }

            button = 0;
        }
        vTaskDelay(10 / portTICK_PERIOD_MS);
    }
}
/**
 * @brief 创建看门狗及系统监视线程
 *
 */
void watchdog_monitor(void)
{
    xTaskCreate(monitor_task, "Monitoring system task", 4096, NULL, 8, NULL);
}
/**
 * @brief
 *
 */
void key_init(void)
{
    xTaskCreate(key_task, "Check button task", 4096, NULL, 8, NULL);
}
