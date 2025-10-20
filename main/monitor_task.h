#pragma once
#include "common.h"

esp_err_t i2c_master_bus_init(void);
void      ina226_monitor_task(void *arg);
void      ina226_printf_task(void *arg);
void      ina226_task_init(void);
