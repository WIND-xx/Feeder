/**
 * @file esp32_sys_ota.h
 * @author LiuYang (email@live.com)
 * @brief ESP32 OTA
 * @version 1.0
 * @date 2022-02-17
 *
 * @attention
 * EV Technology co.,Ltd.
 * ALL right reserved!
 *
 */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __ESP32_SYS_OTA_H
#define __ESP32_SYS_OTA_H
/* Includes ------------------------------------------------------------------*/
/* Exported types ------------------------------------------------------------*/
/* Exported constants --------------------------------------------------------*/
/* Exported macro ------------------------------------------------------------*/
extern char ota_url[128];
/* Exported functions --------------------------------------------------------*/
void esp32_ota(void);
#endif /* __ESP32_SYS_OTA_H */
