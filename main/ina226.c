#include "ina226.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include <math.h>

static const char *TAG = "INA226";
#define I2C_MASTER_TIMEOUT_MS 1000 // I2C超时时间（毫秒）

// 向INA226写入16位寄存器（新版I2C API）
static esp_err_t ina226_write_reg(ina226_dev_t *dev, uint8_t reg, uint16_t data)
{
    if (dev == NULL || dev->dev_handle == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }
    // 寄存器地址 + 高8位数据 + 低8位数据
    uint8_t write_buf[3] = {reg, (data >> 8) & 0xFF, data & 0xFF};
    return i2c_master_transmit(dev->dev_handle, write_buf, sizeof(write_buf),
                               I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS);
}

// 从INA226读取16位寄存器（新版I2C API）
static esp_err_t ina226_read_reg(ina226_dev_t *dev, uint8_t reg, uint16_t *data)
{
    if (dev == NULL || data == NULL || dev->dev_handle == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t read_buf[2];
    // 先发送寄存器地址，再接收2字节数据
    esp_err_t ret =
        i2c_master_transmit_receive(dev->dev_handle, &reg, 1, read_buf, 2, I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS);
    if (ret == ESP_OK)
    {
        *data = (read_buf[0] << 8) | read_buf[1]; // 组合16位数据
    }
    return ret;
}

// 初始化INA226（使用新版I2C总线句柄）
esp_err_t ina226_init(ina226_dev_t *dev, i2c_master_bus_handle_t bus_handle, uint8_t i2c_addr, float shunt_resistor)
{
    if (dev == NULL || bus_handle == NULL || shunt_resistor <= 0)
    {
        return ESP_ERR_INVALID_ARG;
    }

    // 初始化设备结构体
    dev->shunt_resistor = shunt_resistor;
    dev->current_lsb = 0;
    dev->power_lsb = 0;

    // 创建I2C设备句柄（7位地址模式）
    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = i2c_addr,
        .scl_speed_hz = 100000, // 100kHz通信速率
    };
    esp_err_t ret = i2c_master_bus_add_device(bus_handle, &dev_cfg, &dev->dev_handle);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "创建I2C设备句柄失败");
        return ret;
    }

    // 验证设备ID
    uint16_t manuf_id, dev_id;
    ret = ina226_get_manufacturer_id(dev, &manuf_id);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "读取厂商ID失败");
        goto fail;
    }

    ret = ina226_get_device_id(dev, &dev_id);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "读取设备ID失败");
        goto fail;
    }

    if (manuf_id != INA226_MANUFACTURER_ID || dev_id != INA226_DEVICE_ID)
    {
        ESP_LOGE(TAG, "设备ID无效: 厂商=0x%04X, 设备=0x%04X", manuf_id, dev_id);
        ret = ESP_ERR_NOT_FOUND;
        goto fail;
    }

    // 重置设备
    ret = ina226_reset(dev);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "设备重置失败");
        goto fail;
    }

    // 默认配置：32V总线电压，±320mV分流电压，1.1ms转换时间，连续测量模式
    ret = ina226_config(dev, INA226_CONFIG_BRNG_32V, INA226_CONFIG_GAIN_8_320MV, INA226_CONFIG_ADC_1100US,
                        INA226_CONFIG_ADC_1100US, INA226_CONFIG_MODE_SHUNT_BUS_CONT);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "设备配置失败");
        goto fail;
    }

    return ESP_OK;

fail:
    i2c_master_bus_rm_device(dev->dev_handle); // 清理资源
    dev->dev_handle = NULL;
    return ret;
}

// 释放INA226资源
esp_err_t ina226_deinit(ina226_dev_t *dev)
{
    if (dev == NULL || dev->dev_handle == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t ret = i2c_master_bus_rm_device(dev->dev_handle);
    if (ret == ESP_OK)
    {
        dev->dev_handle = NULL;
    }
    return ret;
}

// 重置INA226
esp_err_t ina226_reset(ina226_dev_t *dev)
{
    if (dev == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }

    return ina226_write_reg(dev, INA226_REG_CONFIG, INA226_CONFIG_RESET);
}

// 配置INA226
esp_err_t ina226_config(ina226_dev_t *dev, uint16_t brng, ina226_gain_t gain, ina226_adc_time_t shunt_adc,
                        ina226_adc_time_t bus_adc, ina226_mode_t mode)
{
    if (dev == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }

    uint16_t config = 0;
    config |= brng;
    config |= (gain << 11);
    config |= (shunt_adc << 9);
    config |= (bus_adc << 6);
    config |= mode;

    return ina226_write_reg(dev, INA226_REG_CONFIG, config);
}

// 校准INA226
esp_err_t ina226_calibrate(ina226_dev_t *dev, float max_current)
{
    if (dev == NULL || max_current <= 0)
    {
        return ESP_ERR_INVALID_ARG;
    }

    // 计算电流LSB (A/bit)，向上取整到最接近的数值
    dev->current_lsb = max_current / 32768.0f;

    // 计算校准寄存器值
    uint32_t cal_value = (uint32_t)(0.00512f / (dev->current_lsb * dev->shunt_resistor));

    // 功率LSB是电流LSB的25倍
    dev->power_lsb = 25.0f * dev->current_lsb;

    // 写入校准值
    return ina226_write_reg(dev, INA226_REG_CALIBRATION, (uint16_t)cal_value);
}

// 读取分流电压 (V)
esp_err_t ina226_get_shunt_voltage(ina226_dev_t *dev, float *voltage)
{
    if (dev == NULL || voltage == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }

    uint16_t  raw_data;
    esp_err_t ret = ina226_read_reg(dev, INA226_REG_SHUNT_VOLTAGE, &raw_data);
    if (ret != ESP_OK)
    {
        return ret;
    }

    // 转换为有符号整数
    int16_t signed_data = (int16_t)raw_data;

    // 分流电压LSB为2.5uV
    *voltage = signed_data * 2.5e-6f;
    return ESP_OK;
}

// 读取总线电压 (V)
esp_err_t ina226_get_bus_voltage(ina226_dev_t *dev, float *voltage)
{
    if (dev == NULL || voltage == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }

    uint16_t  raw_data;
    esp_err_t ret = ina226_read_reg(dev, INA226_REG_BUS_VOLTAGE, &raw_data);
    if (ret != ESP_OK)
    {
        return ret;
    }

    // 总线电压寄存器的低3位是状态位，需要右移3位
    uint16_t voltage_data = raw_data >> 3;

    // 总线电压LSB为4mV
    *voltage = voltage_data * 0.004f;
    return ESP_OK;
}

// 读取电流 (A)
esp_err_t ina226_get_current(ina226_dev_t *dev, float *current)
{
    if (dev == NULL || current == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }

    if (dev->current_lsb == 0)
    {
        ESP_LOGE(TAG, "Device not calibrated");
        return ESP_ERR_INVALID_STATE;
    }

    uint16_t  raw_data;
    esp_err_t ret = ina226_read_reg(dev, INA226_REG_CURRENT, &raw_data);
    if (ret != ESP_OK)
    {
        return ret;
    }

    // 转换为有符号整数
    int16_t signed_data = (int16_t)raw_data;

    // 计算电流值
    *current = signed_data * dev->current_lsb;
    return ESP_OK;
}

// 读取功率 (W)
esp_err_t ina226_get_power(ina226_dev_t *dev, float *power)
{
    if (dev == NULL || power == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }

    if (dev->power_lsb == 0)
    {
        ESP_LOGE(TAG, "Device not calibrated");
        return ESP_ERR_INVALID_STATE;
    }

    uint16_t  raw_data;
    esp_err_t ret = ina226_read_reg(dev, INA226_REG_POWER, &raw_data);
    if (ret != ESP_OK)
    {
        return ret;
    }

    // 功率寄存器值是无符号的
    *power = raw_data * dev->power_lsb;
    return ESP_OK;
}

// 读取制造商ID
esp_err_t ina226_get_manufacturer_id(ina226_dev_t *dev, uint16_t *id)
{
    if (dev == NULL || id == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }

    return ina226_read_reg(dev, INA226_REG_MANUFACTURER_ID, id);
}

// 读取设备ID
esp_err_t ina226_get_device_id(ina226_dev_t *dev, uint16_t *id)
{
    if (dev == NULL || id == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }

    return ina226_read_reg(dev, INA226_REG_DEVICE_ID, id);
}
