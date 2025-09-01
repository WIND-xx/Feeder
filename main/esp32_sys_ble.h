/**
 * @file ble_tools.h
 * @author LiuYang (email@live.com)
 * @brief
 * @version 1.0
 * @date 2022-02-17
 *
 * @attention
 * EV Technology co.,Ltd.
 * ALL right reserved!
 *
 */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __BLE_TOOLS_H
#define __BLE_TOOLS_H
/* Includes ------------------------------------------------------------------*/
#include "nimble/ble.h"
#include "modlog/modlog.h"

/* Heart-rate configuration */
#define GATT_HRS_UUID                 0x180D
#define GATT_HRS_MEASUREMENT_UUID     0x2A37
#define GATT_HRS_BODY_SENSOR_LOC_UUID 0x2A38
#define GATT_DEVICE_INFO_UUID         0x180A
#define GATT_MANUFACTURER_NAME_UUID   0x2A29
#define GATT_MODEL_NUMBER_UUID        0x2A24
struct ble_hs_cfg;
struct ble_gatt_register_ctxt;
/* Exported types ------------------------------------------------------------*/
/* Exported constants --------------------------------------------------------*/
extern bool    ble_connected_flag;
extern uint8_t apply_pass_flag;
/* Exported macro ------------------------------------------------------------*/
/* Exported functions --------------------------------------------------------*/
void ble_send(uint16_t statusCode, char *statusText, char *data);
void gatt_svr_register_cb(struct ble_gatt_register_ctxt *ctxt, void *arg);
int  gatt_svr_init(void);
void esp32_ble_init(void);
#endif /* __BLE_TOOLS_H */
