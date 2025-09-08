/**
 * @file mqtt_tools.h
 * @author LiuYang (new0youth@qq.com)
 * @brief
 * @version 1.0
 * @date 2023-03-13
 *
 * @copyright Copyright (c) 2023
 *
 */
/* Define to prevent recursive inclusion -------------------------------------*/

#ifndef __MQTT_TOOLS_H
#define __MQTT_TOOLS_H
/* Includes ------------------------------------------------------------------*/
#include "common.h"
/* Exported types ------------------------------------------------------------*/
/* Exported constants --------------------------------------------------------*/
extern uint8_t mqtt_connect_flag; // 仅代表连接了MQTT,外部可见
extern uint8_t mqtt_private_flag; // 4G连接到私有MQTT，外部可见
extern uint8_t mqtt_sub_flag;     // MQTT是否正确设置订阅
extern uint8_t mqtt_pub_flag;     // MQTT是否正确设置推送

extern uint32_t feed_mqtt_id;
/* Exported macro ------------------------------------------------------------*/
/* Exported functions --------------------------------------------------------*/

void mqtt_publish(char *send_data);
void mqtt_send_task(void *pvParameters);
void replay_cloud(char *action, uint16_t code, long msg_id);
void app_feed_timeout(uint16_t code);
void replay_keyfeed(uint16_t code);
void sub_topic(void);
void pub_topic(void);
int  parse_data(char *data, int data_len);
void mqtt_init(void);
#endif /* __MQTT_TOOLS_H */