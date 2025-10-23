/**
 * @file esp32_sys_nvs.h
 * @author LiuYang (email@live.com)
 * @brief  配网数据解析，NVS操作相关函数
 * @version 0.1
 * @date 2022-02-17
 *
 * @attention
 * EV Technology co.,Ltd.
 * ALL right reserved!
 *
 */
/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __ESP32_SYS_NVS_H
#define __ESP32_SYS_NVS_H
/* Includes ------------------------------------------------------------------*/
#include "common.h"
/* Exported types ------------------------------------------------------------*/
/**
 * @brief 配网相关数据
 *
 */
typedef struct
{
    char devicename[20]; // MQTT连接用户账号,20个字符
    char devicepass[20]; // MQTT连接用户密钥,20个字符
} net_info;
/* Exported constants --------------------------------------------------------*/
/* Exported macro ------------------------------------------------------------*/
extern net_info config_net_info;
/* Exported functions --------------------------------------------------------*/
void esp32_board_init(void);
void restart(void);
void connect_pub_mqtt(void);
void factory_reset(void);

void clean_struct(void);

void net_to_nvs(void);
void nvs_to_net(void);

void hx711_to_nvs(uint8_t type, uint32_t data);
void nvs_to_hx711(uint32_t *std, uint32_t *calib);

void feedmax_to_nvs(uint16_t data);
void nvs_to_feedmax(uint16_t *data);
#endif /* __ESP32_SYS_NVS_H */
