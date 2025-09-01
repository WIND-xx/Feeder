#ifndef INA226_H
#define INA226_H

#include "sdkconfig.h"
#include "driver/i2c_master.h"
#include "esp_err.h"
#include <stdint.h>

// INA226 寄存器地址
// INA226 寄存器地址定义
#define INA226_REG_CONFIG 0x00          // 配置寄存器
#define INA226_REG_SHUNT_VOLTAGE 0x01   // 分流电压寄存器
#define INA226_REG_BUS_VOLTAGE 0x02     // 总线电压寄存器
#define INA226_REG_POWER 0x03           // 功率寄存器
#define INA226_REG_CURRENT 0x04         // 电流寄存器
#define INA226_REG_CALIBRATION 0x05     // 校准寄存器
#define INA226_REG_MASK_ENABLE 0x06     // 掩码/使能寄存器
#define INA226_REG_ALERT_LIMIT 0x07     // 报警限值寄存器
#define INA226_REG_MANUFACTURER_ID 0xFE // 制造商ID寄存器
#define INA226_REG_DEVICE_ID 0xFF       // 设备ID寄存器

// 制造商和设备ID
#define INA226_MANUFACTURER_ID 0x5449
#define INA226_DEVICE_ID 0x2260

// 配置寄存器位定义
#define INA226_CONFIG_RESET (1 << 15)
#define INA226_CONFIG_BRNG_MASK (1 << 13)
#define INA226_CONFIG_BRNG_32V (1 << 13)
#define INA226_CONFIG_BRNG_16V 0

// 分流电压增益和ADC分辨率配置
typedef enum
{
    INA226_CONFIG_GAIN_1_40MV = 0,  // 增益1，量程±40mV
    INA226_CONFIG_GAIN_2_80MV = 1,  // 增益2，量程±80mV
    INA226_CONFIG_GAIN_4_160MV = 2, // 增益4，量程±160mV
    INA226_CONFIG_GAIN_8_320MV = 3  // 增益8，量程±320mV
} ina226_gain_t;

// ADC转换时间配置
typedef enum
{
    INA226_CONFIG_ADC_140US = 0,  // 140us
    INA226_CONFIG_ADC_204US = 1,  // 204us
    INA226_CONFIG_ADC_332US = 2,  // 332us
    INA226_CONFIG_ADC_588US = 3,  // 588us
    INA226_CONFIG_ADC_1100US = 4, // 1.1ms
    INA226_CONFIG_ADC_2116US = 5, // 2.116ms
    INA226_CONFIG_ADC_4156US = 6, // 4.156ms
    INA226_CONFIG_ADC_8244US = 7  // 8.244ms
} ina226_adc_time_t;

// 工作模式配置
typedef enum
{
    INA226_CONFIG_MODE_POWER_DOWN = 0,     // 掉电模式
    INA226_CONFIG_MODE_SHUNT_TRIG = 1,     // 触发分流电压单次测量
    INA226_CONFIG_MODE_BUS_TRIG = 2,       // 触发总线电压单次测量
    INA226_CONFIG_MODE_SHUNT_BUS_TRIG = 3, // 触发分流和总线电压单次测量
    INA226_CONFIG_MODE_ADC_OFF = 4,        // ADC关闭
    INA226_CONFIG_MODE_SHUNT_CONT = 5,     // 连续测量分流电压
    INA226_CONFIG_MODE_BUS_CONT = 6,       // 连续测量总线电压
    INA226_CONFIG_MODE_SHUNT_BUS_CONT = 7  // 连续测量分流和总线电压
} ina226_mode_t;

// INA226设备结构体
typedef struct
{
    i2c_master_dev_handle_t dev_handle; // 新版I2C设备句柄
    float current_lsb;                  // 电流LSB (A/bit)
    float power_lsb;                    // 功率LSB (W/bit)
    float shunt_resistor;               // 分流电阻值 (ohms)
} ina226_dev_t;

esp_err_t ina226_init(ina226_dev_t *dev, i2c_master_bus_handle_t bus_handle, uint8_t i2c_addr, float shunt_resistor);
esp_err_t ina226_deinit(ina226_dev_t *dev);

// 重置INA226
esp_err_t ina226_reset(ina226_dev_t *dev);

// 配置INA226
esp_err_t ina226_config(ina226_dev_t *dev, uint16_t brng, ina226_gain_t gain, ina226_adc_time_t shunt_adc,
                        ina226_adc_time_t bus_adc, ina226_mode_t mode);

// 校准INA226
esp_err_t ina226_calibrate(ina226_dev_t *dev, float max_current);

// 读取分流电压 (V)
esp_err_t ina226_get_shunt_voltage(ina226_dev_t *dev, float *voltage);

// 读取总线电压 (V)
esp_err_t ina226_get_bus_voltage(ina226_dev_t *dev, float *voltage);

// 读取电流 (A)
esp_err_t ina226_get_current(ina226_dev_t *dev, float *current);

// 读取功率 (W)
esp_err_t ina226_get_power(ina226_dev_t *dev, float *power);

// 读取制造商ID
esp_err_t ina226_get_manufacturer_id(ina226_dev_t *dev, uint16_t *id);

// 读取设备ID
esp_err_t ina226_get_device_id(ina226_dev_t *dev, uint16_t *id);

#endif // INA226_H
