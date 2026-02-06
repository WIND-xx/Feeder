// components/at_4g/include/at_4g.h

#ifndef AT_4G_H
#define AT_4G_H

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <stdbool.h>
#include <stdint.h>

typedef enum
{
    AT_MQTT_INT = (1 << 0),
    AT_FACT_SET = (1 << 1),
    AT_DTU_TASK = (1 << 2),
    AT_MQIP_INT = (1 << 3),
    // ... 其他标志
} ATResult_TypeDef;

#ifdef __cplusplus
extern "C"
{
#endif

    // 初始化 AT 模块（创建互斥锁等）
    void at_4g_init(void);

    // 发送原始数据（底层）
    int at_4g_send_raw(const char *data, size_t length);

    // 发送带 \r\n 的 AT 命令，并等待特定结果标志
    void at_4g_send_cmd_wait(const char *command, uint8_t wait_100ms, uint8_t retry, ATResult_TypeDef expected_flag);

    // 安全设置/清除/检查 AT 结果标志（供解析函数调用）
    void at_4g_set_result(ATResult_TypeDef flag);
    void at_4g_clear_result(ATResult_TypeDef flag);
    bool at_4g_check_result(ATResult_TypeDef flag);

    // 获取内部互斥锁（仅用于 uart 解析函数）
    SemaphoreHandle_t at_4g_get_mutex(void);

#ifdef __cplusplus
}
#endif

#endif // AT_4G_H