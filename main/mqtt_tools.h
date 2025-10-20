/**
 * @file mqtt_tools.h
 * @author LiuYang (new0youth@qq.com)
 * @brief MQTT通信工具模块接口
 * @version 1.2
 * @date 2025-10-20
 *
 * @copyright Copyright (c) 2025
 */

#ifndef __MQTT_TOOLS_H
#define __MQTT_TOOLS_H

#include <stdbool.h>
#include <stdint.h>

/* Exported global flags (read-only for external modules) */
extern uint8_t mqtt_connect_flag; // MQTT 已连接（不区分公私）
extern uint8_t mqtt_private_flag; // 已连接私有 MQTT
extern uint8_t mqtt_sub_flag;     // 订阅配置正确
extern uint8_t mqtt_pub_flag;     // 推送配置正确

extern uint32_t feed_mqtt_id; // 当前投食消息 ID

/* Exported functions */

/**
 * @brief 发布 MQTT 消息（仅当私有 MQTT 连接时有效）
 * @param send_data JSON 字符串，必须以 \r\n 结尾（由调用者保证）
 */
void mqtt_publish(const char *send_data);

/**
 * @brief 应答云端请求
 * @param action 方法名（如 "init"）
 * @param code 状态码（200=成功，400=失败）
 * @param msg_id 消息 ID
 */
void replay_cloud(const char *action, uint16_t code, long msg_id);

/**
 * @brief APP 投食超时/结束应答
 * @param speed 投食速度（0 表示结束）
 */
void app_feed_timeout(uint16_t speed);

/**
 * @brief 按键投食应答
 * @param speed 投食速度（0 表示结束）
 */
void replay_keyfeed(uint16_t speed);

/**
 * @brief 配置订阅主题
 */
void sub_topic(void);

/**
 * @brief 配置推送主题
 */
void pub_topic(void);

/**
 * @brief 解析云端下发的 JSON 命令
 * @param data 接收到的原始数据
 * @param data_len 数据长度
 * @return 1 成功，0 失败
 */
int parse_data(const char *data, int data_len);

/**
 * @brief 启动 MQTT 相关任务（初始化、发送、断连检测）
 */
// 仅启动连接管理任务（不启动数据发送）
void mqtt_connect_private(void);

// 单独启动数据发送和断连检测任务
void mqtt_start_data_tasks(void);

#endif /* __MQTT_TOOLS_H */
