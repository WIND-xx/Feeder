file(GLOB srcs "*.c")  # 使用通配符匹配当前目录下所有.c文件

idf_component_register(SRCS "ds18b20_task.c" "aht20_task.c" "monitor_task.c" "ina226.c" "${srcs}"  # 直接引用通配符匹配结果
                       INCLUDE_DIRS ".")