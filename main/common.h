/**
 * @file common.h
 * @author ZiWang (@live.com)
 * @brief 公用头文件，汇总系统核心、外设及自定义模块头文件与声明
 * @version 0.2
 * @date 2021-06-03
 *
 * @attention
 * EV Technology co.,Ltd.
 * All right reserved!
 */

#ifndef __COMMON_H
#define __COMMON_H

/* ---------------------------- 系统核心头文件 ---------------------------- */
#include <assert.h>
#include <errno.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp32/rom/ets_sys.h"
#include "esp_err.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "sdkconfig.h"

#include "freertos/FreeRTOS.h"
#include "freertos/FreeRTOSConfig.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

/* ---------------------------- 网络相关头文件 ---------------------------- */
#include "esp_eth_mac.h"
#include "esp_eth_phy.h"
#include "esp_smartconfig.h"
#include "esp_wifi.h"

#include "lwip/dns.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"

#include "cJSON.h"
#include "mqtt_client.h"

/* ---------------------------- 存储与OTA头文件 ---------------------------- */
#include "nvs.h"
#include "nvs_flash.h"

#include "esp_flash_partitions.h"
#include "esp_http_client.h"
#include "esp_image_format.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"

/* ---------------------------- BLE相关头文件 ---------------------------- */
#include "console/console.h"
#include "esp_nimble_hci.h"
#include "host/ble_att.h"
#include "host/ble_gatt.h"
#include "host/ble_hs.h"
#include "host/ble_uuid.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

/* ---------------------------- 外设驱动头文件 ---------------------------- */
#include "driver/gpio.h"
#include "driver/uart.h"

/* ---------------------------- 传感器与执行器头文件 ---------------------------- */
#include "aht20.h"
#include "ds18b20.h"
#include "hx711.h"

// #include "bm8563.h"  // 注释：未使用的RTC模块
#include "ina226.h"
#include "sg90.h"

/* ---------------------------- 自定义模块头文件 ---------------------------- */
#include "aht20_task.h"
#include "at_4g.h"
#include "ds18b20_task.h"
#include "esp32_sys_ble.h"
#include "esp32_sys_nvs.h"
#include "esp32_sys_ota.h"
#include "monitor_task.h"
#include "mqtt_tools.h"
#include "pwm_tools.h"
#include "uart_4g.h"
#include "watchdog.h"

/* ---------------------------- 引脚定义（按功能分组） ---------------------------- */
// 电机控制引脚
#define CONTROL_M1 GPIO_NUM_17 // 投食电机开关引脚
#define CONTROL_M2 GPIO_NUM_33 // 推杆电机开关引脚
#define CONTROL_M3 GPIO_NUM_23 // PWM输出口

// 指示灯引脚
#define RUNING_LED GPIO_NUM_14 // 运行指示灯
#define NETING_LED GPIO_NUM_13 // 网络指示灯

// 系统控制引脚
#define WATCH_DOG  GPIO_NUM_32 // 看门狗喂狗引脚
#define CONFIG_KEY GPIO_NUM_22 // 用户按键

// 传感器引脚
#define DIO_PIN     GPIO_NUM_19 // HX711数据引脚
#define CLK_PIN     GPIO_NUM_21 // HX711时钟引脚
#define DS18B20_PIN GPIO_NUM_27 // DS18B20温度传感器引脚

// I2C总线引脚
#define I2C_MASTER_SCL_IO 16 // SCL线
#define I2C_MASTER_SDA_IO 4  // SDA线

/* ---------------------------- 功能配置宏 ---------------------------- */
#define RELAY   1 // 1:继电器驱动, 0:H桥芯片驱动
#define MODE_4G 0 // 1:GM196模块, 0:ML307R模块

#define FEED_TIME_MAX 300 // 最大投食时间

// 格式宏
#define MACSTR     "%02x:%02x:%02x:%02x:%02x:%02x"
#define MAC2STR(a) (a)[0], (a)[1], (a)[2], (a)[3], (a)[4], (a)[5]

/* ---------------------------- 枚举类型定义 ---------------------------- */
// 定义系统状态枚举
typedef enum
{
    STATE_INITIALIZATION,     // 初始化状态
    STATE_4G_CONNECT_PUBLIC,  // 4G连接公有MQTT状态
    STATE_BLE_PROVISIONING,   // 蓝牙配网状态
    STATE_4G_CONNECT_PRIVATE, // 4G连接私有MQTT状态
    STATE_NORMAL_OPERATION,   // 正常工作状态
    STATE_ERROR_RECOVERY      // 错误恢复状态
} system_state_t;

/**
 * @brief 电机工作模式
 */
typedef enum
{
    NOT_MODE = 0, // 空闲模式
    KEY_MODE = 1, // 按键投食
    APP_MODE = 2, // APP投食
    TIM_MODE = 3  // 定时投食
} MotoMode;

/**
 * @brief 电机运行状态
 */
typedef enum
{
    RUNING = 0, // 运行状态
    LEISURE = 1 // 空闲状态
} MotoStatus;

/* ---------------------------- 外部变量声明 ---------------------------- */
extern uint8_t           moto_mode;          // 电机工作模式
extern uint8_t           moto_status;        // 电机运行状态
extern uint16_t          feed_time;          // 投食时间
extern SemaphoreHandle_t i2c_mutex;          // I2C总线互斥信号量
extern system_state_t    sys_current_state;  // 系统当前状态
extern SemaphoreHandle_t g_state_switch_sem; // 状态切换信号量

#endif /* __COMMON_H */
