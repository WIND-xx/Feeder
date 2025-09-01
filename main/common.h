/**
 * @file common.h
 * @author ZiWang (@live.com)
 * @brief 公用头文件，包含基本idf环境头文件
 * @version 0.1
 * @date 2021-06-03
 *
 * @attention
 * EV Technology co.,Ltd.
 * All right reserved!
 *
 */
/* Define to prevent recursive inclusion -------------------------------------*/

#ifndef __COMMON_H
#define __COMMON_H
/* Includes ------------------------------------------------------------------*/
/* SYS */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <stddef.h>
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "esp_event.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "sdkconfig.h"
#include "esp_system.h"
#include "driver/uart.h"
#include "esp_mac.h"
#include "esp_wifi.h"
#include "esp_eth_mac.h"
#include "esp_eth_phy.h"
#include "esp32/rom/ets_sys.h"
#include "math.h"
/* MQTT */
#include "lwip/dns.h"
#include "lwip/netdb.h"
#include "mqtt_client.h"
#include "lwip/sockets.h"
/* NVS CJSON */
#include "cJSON.h"
#include "nvs_flash.h"
#include "nvs.h"
/* OTA */
#include "esp_ota_ops.h"
#include "esp_image_format.h"
#include "esp_http_client.h"
#include "esp_flash_partitions.h"
#include "esp_partition.h"
#include "errno.h"
/* SMARTCONFIG */
#include "esp_wpa2.h"
#include "esp_smartconfig.h"
/* BLE */
#include <assert.h>
#include "host/ble_hs.h"
#include "host/ble_uuid.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "freertos/FreeRTOSConfig.h"
#include "esp_nimble_hci.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/util/util.h"
#include "console/console.h"
/* LEDC */
#include "driver/ledc.h"
#include "esp_err.h"
/* SG90 */
#include "driver/mcpwm.h"
/*****************************用户自定义文件*************************************/
#include "watchdog.h"
#include "esp32_sys_nvs.h"
#include "mqtt_tools.h"
#include "pwm_tools.h"
#include "uart_4g.h"
#include "esp32_sys_ota.h"
#include "ds18b20.h"
#include "aht20.h"
#include "hx711.h"
// #include "bm8563.h"
#include "esp32_sys_ble.h"
#include "uart_4g.h"
#include "sg90.h"
// 电机监测任务
#include "ina226.h"
#include "monitor_task.h"
#include "ds18b20_task.h"
#include "aht20_task.h"
/******************************************************************************/
#define CONTROL_M1 GPIO_NUM_17  // 定义PWM输出口
#define CONTROL_M2 GPIO_NUM_33  // 推杆电机开关引脚
#define CONTROL_M3 GPIO_NUM_23  // 定义PWM输出口
#define RUNING_LED GPIO_NUM_14  // 运行指示灯引脚
#define NETING_LED GPIO_NUM_13  // 网络指示灯引脚
#define WATCH_DOG GPIO_NUM_32   // 看门狗喂狗引脚
#define CONFIG_KEY GPIO_NUM_22  // 用户按键引脚
#define DIO_PIN GPIO_NUM_19     // HX711数据引脚
#define CLK_PIN GPIO_NUM_21     // HX711时钟引脚
#define DS18B20_PIN GPIO_NUM_27 // DS18B20温度传感器引脚
#define I2C_MASTER_SCL_IO 16    // SCL线引脚
#define I2C_MASTER_SDA_IO 4     // SDA线引脚

#define RELAY 1   // 1:继电器, 0:H桥芯片驱动
#define MODE_4G 0 // 1:GM196, 0:ML307R
/* Exported types ------------------------------------------------------------*/
enum
{
    NOT_MODE = 0, /* 空闲模式 */
    KEY_MODE = 1, /* 按键投食 */
    APP_MODE = 2, /* APP投食 */
    TIM_MODE = 3  /* 定时投食 */
};
extern uint8_t moto_mode;
extern SemaphoreHandle_t i2c_mutex; // I2C互斥信号量
enum
{
    RUNING = 0,  /* 运行状态 */
    LEISURE = 1, /* 空闲状态 */
};
extern uint8_t moto_status;
extern uint16_t feed_time;
#define FEED_TIME_MAX 300
/* Exported constants --------------------------------------------------------*/
/* Exported macro ------------------------------------------------------------*/
#define MACSTR "%02x:%02x:%02x:%02x:%02x:%02x"
#define MAC2STR(a) (a)[0], (a)[1], (a)[2], (a)[3], (a)[4], (a)[5]
// #define IPSTR "%d:%d:%d:%d"
// #define IP2STR(b) (b)[0], (b)[1], (b)[2], (b)[3]

/* Exported functions --------------------------------------------------------*/

#endif /* __COMMON_H */
