file(GLOB srcs "*.c")  # 使用通配符匹配当前目录下所有.c文件

idf_component_register(SRCS "esp32_sys_ble.c" "esp32_sys_nvs.c" "hx711.c" "${srcs}"  # 直接引用通配符匹配结果
                       INCLUDE_DIRS ".")