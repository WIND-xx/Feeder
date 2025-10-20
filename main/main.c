/**
 * @file main.c
 * @author LiuYang (new0youth@qq.com)
 * @brief
 * @version 1.0
 * @date 2023-03-10
 *
 * @copyright Copyright (c) 2023
 *
 */

/* Private includes ----------------------------------------------------------*/
#include "common.h"

/* Private typedef -----------------------------------------------------------*/
/* Private define ------------------------------------------------------------*/
/* Private macro -------------------------------------------------------------*/
static const char *TAG = "main_app";
/* Private variables ---------------------------------------------------------*/
uint8_t           moto_status = LEISURE;
uint8_t           moto_mode = NOT_MODE;
SemaphoreHandle_t i2c_mutex; // I2C互斥信号量
/* Private function prototypes -----------------------------------------------*/
/* Private user code ---------------------------------------------------------*/
/**
 * @brief app入口函数
 *
 */
void app_main(void)
{
    uint32_t count = 0;
    char     InfoBuffer[1024];
    esp32_board_init();                          // 初始化NVS,生成设备名
    watchdog_monitor();                          // 初始化看门狗、限定投食时间
    nvs_to_net();                                // 从nvs中读取配置信息到结构体
    init_uart();                                 // 初始化串口
    pwm_init();                                  // 初始化PWM驱动
    key_init();                                  // 初始化按键检测
    ina226_task_init();                          // 初始化电机监测任务
    if (strlen(config_net_info.devicepass) >= 6) // 判断是否存在mqtt密钥
    {
        while (!mqtt_private_flag)
        {
            count++;
            vTaskDelay(100 / portTICK_PERIOD_MS);
            if (count >= 3 * 6000) // 等待连接超时30分钟 直接重启
            {
                count = 0;
                ESP_LOGE(TAG, "4G连接超时!!!立刻重启,如多次失败请重新配网");
                restart();
                break;
            }
        }

        if (mqtt_private_flag)
        {
            printf("4G连接成功,开始初始化外设!!!\r\n");
            mqtt_init();    // 后再开始连接MQTT服务
            ds18b20_init(); // 初始化DS18B20温度传感器
            aht20_init();   // 初始化温湿度传感器
            hx711_init();   // 初始化称重模块
        }
        else
        {
            printf("4G连接超时!继续执行按键!!\r\n");
        }
    }
    else
    {
        // enter_mqtt_mode();
        esp32_ble_init(); // 初始化蓝牙配网
        printf("-------已开启蓝牙,请先配网-------\r\n");
    }

    while (true)
    {
        vTaskDelay(1000 * 60 * 10 / portTICK_PERIOD_MS); // 10分钟打印一次
        vTaskList(InfoBuffer);                           // 获取所有任务的信息
        ESP_LOGI("main", "\r\n%s", InfoBuffer);          // 通过串口打印所有任务的信息
    }
}
