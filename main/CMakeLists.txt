file(GLOB srcs "*.c")  # 使用通配符匹配当前目录下所有.c文件

idf_component_register(SRCS "at_4g.c" "esp32_sys_ota.c" "watchdog.c" "monitor_task.c" "ina226.c" "esp32_sys_nvs.c" "main.c" "mqtt_tools.c" "uart_4g.c" "pwm_tools.c" "sg90.c" "hx711.c" "esp32_sys_ble.c" "ds18b20_task.c" "aht20_task.c" "${srcs}"  # 直接引用通配符匹配结果
                       INCLUDE_DIRS ".")