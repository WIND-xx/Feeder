/**
 * @file ble_tools.c
 * @author LiuYang (email@live.com)
 * @brief BLE配网工具模块（基于NimBLE，适配ESP-IDF v5.5）
 * @version 1.3
 * @date 2022-02-17
 *
 * @attention
 * EV Technology co.,Ltd.
 * ALL right reserved!
 *
 */

/* Private includes ----------------------------------------------------------*/
#include "common.h"

/* Private typedef -----------------------------------------------------------*/
static const char *manuf_name = "EV IOT";
static const char *model_num = "Feeder Config";
static const char *tag = "NimBLE_BLE";
bool               notify_state = false;       // 客户端订阅状态（默认未订阅）
bool               ble_connected_flag = false; // BLE连接状态（默认未连接）
uint8_t            ble_receive_flag = 0;       // 数据接收标志（0=无数据，1=指令错误，2=指令正确）
uint16_t           conn_handle = 0;            // BLE连接句柄（默认无效）
uint16_t           hrs_hrm_handle = 0;         // 安全测试特征值句柄
static char        device_name[64] = {0};      // 设备广播名（含MAC地址）
static int         blehr_gap_event(struct ble_gap_event *event, void *arg); // GAP事件回调
static uint8_t     blehr_addr_type;                                         // BLE设备地址类型

/* Private define ------------------------------------------------------------*/
#define BLE_SEND_WAIT_MAX_MS      5000    // 发送前等待订阅的最大时间（ms）
#define BLE_CONNECT_TIMEOUT_MS    120000  // 连接后无操作超时时间（ms，120秒）
#define BLE_DISCONNECT_TIMEOUT_MS 3600000 // 断开后超时重启时间（ms，1小时）
#define TASK_DELAY_MS             100     // 任务循环延迟（ms）

/* Private macro -------------------------------------------------------------*/
SemaphoreHandle_t register_sem; // 预留：GATT服务注册同步信号量（暂未使用）

/* Private function prototypes -----------------------------------------------*/
static void blehr_advertise(void); // 启动BLE广播（内部调用）

/* Private user code ---------------------------------------------------------*/
// 自定义安全测试服务UUID（128位）
static const ble_uuid128_t gatt_svr_svc_sec_test_uuid =
    BLE_UUID128_INIT(0x2d, 0x71, 0xa2, 0x59, 0xb4, 0x58, 0xc8, 0x12, 0x99, 0x99, 0x43, 0x95, 0x12, 0x2f, 0x46, 0x59);

// 自定义安全测试特征UUID（128位）
static const ble_uuid128_t gatt_svr_chr_sec_test_static_uuid =
    BLE_UUID128_INIT(0xf7, 0x6d, 0xc9, 0x07, 0x71, 0x00, 0x16, 0xb0, 0xe1, 0x45, 0x7e, 0x89, 0x9e, 0x65, 0x3a, 0x5c);

// 设备信息特征访问回调（处理制造商名称、设备型号的读请求）
static int gatt_svr_chr_access_device_info(uint16_t conn_handle, uint16_t attr_handle,
                                           struct ble_gatt_access_ctxt *ctxt, void *arg);

// 安全测试特征访问回调（处理读、写、通知请求）
static int gatt_svr_chr_access_sec_test(uint16_t conn_handle, uint16_t attr_handle, struct ble_gatt_access_ctxt *ctxt,
                                        void *arg);

// GATT服务定义（包含安全测试服务和设备信息服务）
static const struct ble_gatt_svc_def gatt_svr_svcs[] = {
    {/*** 1. 安全测试服务（配网通信核心） ***/
     .type = BLE_GATT_SVC_TYPE_PRIMARY,
     .uuid = &gatt_svr_svc_sec_test_uuid.u,
     .characteristics =
         (struct ble_gatt_chr_def[]){
             {
                 .uuid = &gatt_svr_chr_sec_test_static_uuid.u,                                // 特征UUID
                 .access_cb = gatt_svr_chr_access_sec_test,                                   // 访问回调
                 .val_handle = &hrs_hrm_handle,                                               // 特征值句柄（用于通知）
                 .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY | BLE_GATT_CHR_F_WRITE, // 权限
             },
             {0} // 特征列表结束标记
         }},

    {/*** 2. 设备信息服务（标准服务，用于客户端识别设备） ***/
     .type = BLE_GATT_SVC_TYPE_PRIMARY,
     .uuid = BLE_UUID16_DECLARE(GATT_DEVICE_INFO_UUID), // 标准设备信息服务UUID（0x180A）
     .characteristics =
         (struct ble_gatt_chr_def[]){
             {
                 .uuid = BLE_UUID16_DECLARE(GATT_MANUFACTURER_NAME_UUID), // 制造商名称UUID（0x2A29）
                 .access_cb = gatt_svr_chr_access_device_info,            // 访问回调
                 .flags = BLE_GATT_CHR_F_READ,                            // 仅读权限
             },
             {
                 .uuid = BLE_UUID16_DECLARE(GATT_MODEL_NUMBER_UUID), // 设备型号UUID（0x2A24）
                 .access_cb = gatt_svr_chr_access_device_info,       // 访问回调
                 .flags = BLE_GATT_CHR_F_READ,                       // 仅读权限
             },
             {0} // 特征列表结束标记
         }},

    {0} // 服务列表结束标记
};

/**
 * @brief 处理安全测试特征的写请求（接收客户端配网指令）
 * @param om 接收数据的内存缓冲区（os_mbuf格式）
 * @return 0=成功，-1=缓冲区为空，-2=数据长度无效，-3=数据转换失败
 */
static int gatt_svr_chr_write(struct os_mbuf *om)
{
    if (om == NULL)
    {
        ESP_LOGE(tag, "接收缓冲区为空");
        return -1;
    }

    // 检查数据长度（最大511字节，预留1字节给终止符）
    uint16_t om_len = OS_MBUF_PKTLEN(om);
    if (om_len == 0 || om_len > 511)
    {
        ESP_LOGE(tag, "无效数据长度: %d（需1~511字节）", om_len);
        return -2;
    }

    // 将os_mbuf转换为字符串
    char iot_config_string[512] = {0};
    if (ble_hs_mbuf_to_flat(om, iot_config_string, om_len, NULL) != 0)
    {
        ESP_LOGE(tag, "数据转换失败（无法从os_mbuf提取字符串）");
        return -3;
    }

    ESP_LOGI(tag, "接收配网指令[%d字节]: %s", om_len, iot_config_string);

    // 验证配网指令（关键字："method":"config_device"）
    if (strstr(iot_config_string, "\"method\":\"config_device\"") != NULL)
    {
        ESP_LOGI(tag, "配网指令验证通过");
        ble_receive_flag = 2; // 标记指令正确
    }
    else
    {
        ESP_LOGW(tag, "配网指令格式错误（缺少关键字）");
        ble_receive_flag = 1; // 标记指令错误
    }

    return 0;
}

/**
 * @brief 安全测试特征的访问回调（处理读、写请求）
 */
static int gatt_svr_chr_access_sec_test(uint16_t conn_handle, uint16_t attr_handle, struct ble_gatt_access_ctxt *ctxt,
                                        void *arg)
{
    // 校验输入参数
    if (ctxt == NULL || ctxt->chr == NULL)
    {
        ESP_LOGE(tag, "GATT访问上下文无效（参数为空）");
        return BLE_ATT_ERR_INVALID_PDU; // 返回无效PDU错误
    }

    // 校验特征UUID（确保是当前服务的特征）
    const ble_uuid_t *uuid = ctxt->chr->uuid;
    if (ble_uuid_cmp(uuid, &gatt_svr_chr_sec_test_static_uuid.u) != 0)
    {
        ESP_LOGE(tag, "特征UUID不匹配（非安全测试特征）");
        return BLE_ATT_ERR_UNLIKELY; // 返回异常错误
    }

    int rc = 0;
    switch (ctxt->op)
    {
        // 处理读请求（返回设备当前状态）
        case BLE_GATT_ACCESS_OP_READ_CHR: {
            const char *device_status = "{\"status\":\"idle\",\"device_type\":\"feeder\"}"; // 设备状态JSON
            rc = os_mbuf_append(ctxt->om, device_status, strlen(device_status));            // 将数据写入响应缓冲区
            return (rc == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES; // 成功返回0，失败返回资源不足错误
        }

        // 处理写请求（调用写数据处理函数）
        case BLE_GATT_ACCESS_OP_WRITE_CHR:
            rc = gatt_svr_chr_write(ctxt->om);
            return (rc == 0) ? 0 : BLE_ATT_ERR_UNLIKELY; // 成功返回0，失败返回异常错误

        // 其他操作（未支持）
        default:
            ESP_LOGE(tag, "不支持的GATT操作类型: %d", ctxt->op);
            return BLE_ATT_ERR_UNLIKELY;
    }
}

/**
 * @brief 设备信息特征的访问回调（处理制造商名称、设备型号的读请求）
 */
static int gatt_svr_chr_access_device_info(uint16_t conn_handle, uint16_t attr_handle,
                                           struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    // 校验输入参数
    if (ctxt == NULL || ctxt->chr == NULL)
    {
        ESP_LOGE(tag, "GATT访问上下文无效（参数为空）");
        return BLE_ATT_ERR_INVALID_PDU;
    }

    // 提取特征UUID（16位标准UUID）
    uint16_t uuid = ble_uuid_u16(ctxt->chr->uuid);
    int      rc = 0;

    // 根据UUID返回对应数据
    if (uuid == GATT_MODEL_NUMBER_UUID)
    {
        // 返回设备型号（如"Feeder Config"）
        rc = os_mbuf_append(ctxt->om, model_num, strlen(model_num));
    }
    else if (uuid == GATT_MANUFACTURER_NAME_UUID)
    {
        // 返回制造商名称（如"EV IOT"）
        rc = os_mbuf_append(ctxt->om, manuf_name, strlen(manuf_name));
    }
    else
    {
        ESP_LOGE(tag, "未知的设备信息特征UUID: 0x%04x", uuid);
        return BLE_ATT_ERR_UNLIKELY;
    }

    // 返回结果（成功0，失败返回资源不足错误）
    return (rc == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

/**
 * @brief GATT服务注册回调（打印注册日志，用于调试）
 */
void gatt_svr_register_cb(struct ble_gatt_register_ctxt *ctxt, void *arg)
{
    char buf[BLE_UUID_STR_LEN]; // 存储UUID字符串
    if (ctxt == NULL) return;

    switch (ctxt->op)
    {
        case BLE_GATT_REGISTER_OP_SVC:
            MODLOG_DFLT(DEBUG, "GATT服务注册成功: UUID=%s, 句柄=%d\n", ble_uuid_to_str(ctxt->svc.svc_def->uuid, buf),
                        ctxt->svc.handle);
            break;
        case BLE_GATT_REGISTER_OP_CHR:
            MODLOG_DFLT(DEBUG, "GATT特征注册成功: UUID=%s, 定义句柄=%d, 值句柄=%d\n",
                        ble_uuid_to_str(ctxt->chr.chr_def->uuid, buf), ctxt->chr.def_handle, ctxt->chr.val_handle);
            break;
        case BLE_GATT_REGISTER_OP_DSC:
            MODLOG_DFLT(DEBUG, "GATT描述符注册成功: UUID=%s, 句柄=%d\n", ble_uuid_to_str(ctxt->dsc.dsc_def->uuid, buf),
                        ctxt->dsc.handle);
            break;
        default:
            MODLOG_DFLT(DEBUG, "未知的GATT注册操作类型: %d\n", ctxt->op);
            break;
    }
}

/**
 * @brief 初始化GATT服务（注册服务和特征）
 * @return 0=成功，非0=失败（返回错误码）
 */
int gatt_svr_init(void)
{
    int rc;

    // 初始化标准GAP、GATT服务（必须先初始化）
    ble_svc_gap_init();
    ble_svc_gatt_init();

    // 计算GATT服务所需资源（检查配置是否合法）
    rc = ble_gatts_count_cfg(gatt_svr_svcs);
    if (rc != 0)
    {
        ESP_LOGE(tag, "GATT服务资源计算失败: 错误码=%d", rc);
        return rc;
    }

    // 注册GATT服务和特征到NimBLE协议栈
    rc = ble_gatts_add_svcs(gatt_svr_svcs);
    if (rc != 0)
    {
        ESP_LOGE(tag, "GATT服务注册失败: 错误码=%d", rc);
        return rc;
    }

    ESP_LOGI(tag, "GATT服务初始化完成（含安全测试服务和设备信息服务）");
    return 0;
}

/**
 * @brief 打印字节数组（用于调试，如蓝牙地址、数据内容）
 * @param bytes 字节数组指针
 * @param len 数组长度
 */
void print_bytes(const uint8_t *bytes, int len)
{
    if (bytes == NULL || len <= 0) return;
    for (int i = 0; i < len; i++)
    {
        MODLOG_DFLT(INFO, "%s0x%02x", (i != 0) ? ":" : "", bytes[i]);
    }
}

/**
 * @brief 打印蓝牙设备地址（标准格式：xx:xx:xx:xx:xx:xx）
 * @param addr 地址数组指针（6字节）
 */
void print_addr(const void *addr)
{
    if (addr == NULL) return;
    const uint8_t *u8p = (const uint8_t *)addr;
    MODLOG_DFLT(INFO, "%02x:%02x:%02x:%02x:%02x:%02x", u8p[5], u8p[4], u8p[3], u8p[2], u8p[1],
                u8p[0]); // 地址字节顺序调整（ESP32默认小端）
}

/**
 * @brief 配置并启动BLE广播（设备可被客户端发现）
 */
static void blehr_advertise(void)
{
    struct ble_gap_adv_params adv_params; // 广播参数
    struct ble_hs_adv_fields  fields;     // 广播数据字段
    int                       rc;

    // 初始化广播字段（清空）
    memset(&fields, 0, sizeof(fields));

    // 1. 设置广播标志：通用可发现模式 + 不支持BR/EDR（仅BLE）
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;

    // 2. 包含发送功率（由协议栈自动填充当前功率）
    fields.tx_pwr_lvl_is_present = 1;
    fields.tx_pwr_lvl = BLE_HS_ADV_TX_PWR_LVL_AUTO;

    // 3. 设置广播名（格式：EV_FD_+WiFi STA MAC地址，确保唯一性）
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA); // 读取WiFi STA的MAC地址（固定不变）
    snprintf(device_name, sizeof(device_name), "EV_FD_%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3], mac[4],
             mac[5]);
    fields.name = (uint8_t *)device_name;
    fields.name_len = strlen(device_name);
    fields.name_is_complete = 1; // 完整设备名（非缩写）

    // 4. 设置广播数据字段（将上述配置写入协议栈）
    rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0)
    {
        MODLOG_DFLT(ERROR, "BLE广播字段设置失败: 错误码=%d\n", rc);
        return;
    }

    // 5. 配置广播参数（可连接模式 + 通用发现模式）
    memset(&adv_params, 0, sizeof(adv_params));
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND; // 无定向可连接（任何客户端可连接）
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN; // 通用发现（客户端可发现）

    // 6. 启动广播（永久广播，直到连接或错误）
    rc = ble_gap_adv_start(blehr_addr_type, NULL, BLE_HS_FOREVER, &adv_params, blehr_gap_event, NULL);
    if (rc != 0)
    {
        MODLOG_DFLT(ERROR, "BLE广播启动失败: 错误码=%d\n", rc);
    }
    else
    {
        ESP_LOGI(tag, "BLE广播已启动，设备名: %s", device_name);
    }
}

/**
 * @brief BLE GAP事件处理（连接、断开、订阅等事件）
 * @param event GAP事件结构体
 * @param arg 自定义参数（未使用）
 * @return 0=处理成功，-1=参数无效
 */
static int blehr_gap_event(struct ble_gap_event *event, void *arg)
{
    if (event == NULL)
    {
        ESP_LOGE(tag, "GAP事件参数为空");
        return -1;
    }

    switch (event->type)
    {
        // 连接建立/失败事件
        case BLE_GAP_EVENT_CONNECT:
            MODLOG_DFLT(INFO, "BLE连接状态: %s, 状态码=%d\n", (event->connect.status == 0) ? "成功" : "失败",
                        event->connect.status);
            ble_connected_flag = (event->connect.status == 0); // 更新连接状态

            if (ble_connected_flag)
            {
                conn_handle = event->connect.conn_handle; // 保存连接句柄（用于后续通信）
                ESP_LOGI(tag, "BLE已连接，conn_handle=%d", conn_handle);
            }
            else
            {
                ESP_LOGW(tag, "BLE连接失败，重启广播");
                blehr_advertise(); // 连接失败，重新启动广播
            }
            break;

        // 连接断开事件
        case BLE_GAP_EVENT_DISCONNECT:
            MODLOG_DFLT(INFO, "BLE断开连接，原因码=%d\n", event->disconnect.reason);
            // 重置连接相关状态
            ble_connected_flag = false;
            notify_state = false;
            conn_handle = 0;
            ESP_LOGI(tag, "BLE已断开，重启广播");
            blehr_advertise(); // 断开后重新启动广播（确保设备可被再次发现）
            break;

        // 广播结束事件（如广播超时）
        case BLE_GAP_EVENT_ADV_COMPLETE:
            MODLOG_DFLT(INFO, "BLE广播结束，重启广播\n");
            blehr_advertise(); // 重新启动广播（永久循环）
            break;

        // 客户端订阅/取消订阅事件
        case BLE_GAP_EVENT_SUBSCRIBE:
            // 校验是否是安全测试特征的订阅事件
            if (event->subscribe.attr_handle == hrs_hrm_handle)
            {
                notify_state = event->subscribe.cur_notify; // 更新订阅状态（1=订阅，0=取消）
                ESP_LOGI(tag, "BLE订阅状态变更: %s（conn_handle=%d）", (notify_state) ? "已订阅" : "已取消",
                         event->subscribe.conn_handle);
            }
            break;

        // MTU更新事件（客户端与设备协商最大传输单元）
        case BLE_GAP_EVENT_MTU:
            MODLOG_DFLT(INFO, "BLE MTU更新: conn_handle=%d, 新MTU=%d\n", event->mtu.conn_handle, event->mtu.value);
            break;

        // 其他未处理事件
        default:
            MODLOG_DFLT(DEBUG, "未处理的GAP事件类型: %d\n", event->type);
            break;
    }

    return 0;
}

/**
 * @brief BLE协议栈同步完成回调（协议栈启动后调用）
 */
static void blehr_on_sync(void)
{
    int rc;

    // 1. 自动推断设备地址类型（公共地址/随机地址）
    rc = ble_hs_id_infer_auto(0, &blehr_addr_type);
    if (rc != 0)
    {
        ESP_LOGE(tag, "BLE设备地址类型推断失败: 错误码=%d", rc);
        return;
    }

    // 2. 读取并打印设备地址（用于调试）
    uint8_t addr_val[6] = {0};
    rc = ble_hs_id_copy_addr(blehr_addr_type, addr_val, NULL);
    if (rc == 0)
    {
        MODLOG_DFLT(INFO, "BLE设备地址: ");
        print_addr(addr_val);
        MODLOG_DFLT(INFO, "\n");
    }
    else
    {
        ESP_LOGE(tag, "BLE设备地址读取失败: 错误码=%d", rc);
    }

    // 3. 启动BLE广播（设备进入可发现状态）
    blehr_advertise();

    // 4. 设置设备名（同步到GAP服务，客户端可读取）
    rc = ble_svc_gap_device_name_set(device_name);
    if (rc != 0)
    {
        ESP_LOGE(tag, "BLE设备名设置失败: 错误码=%d", rc);
    }
}

/**
 * @brief BLE协议栈重置回调（协议栈异常重置时调用）
 * @param reason 重置原因码
 */
static void blehr_on_reset(int reason)
{
    MODLOG_DFLT(ERROR, "BLE协议栈重置，原因码=%d\n", reason);
    // 重置连接相关状态
    ble_connected_flag = false;
    notify_state = false;
    conn_handle = 0;
}

/**
 * @brief BLE主机任务（NimBLE协议栈主循环，需在FreeRTOS任务中运行）
 * @param param 任务参数（未使用）
 */
void blehr_host_task(void *param)
{
    ESP_LOGI(tag, "BLE主机任务启动（NimBLE协议栈主循环）");
    nimble_port_run();             // 运行NimBLE协议栈（阻塞函数，直到nimble_port_stop()被调用）
    nimble_port_freertos_deinit(); // 协议栈停止后，释放FreeRTOS资源
    ESP_LOGI(tag, "BLE主机任务退出");
}

/**
 * @brief 通过BLE Notify发送数据到客户端（配网响应、状态通知等）
 * @param statusCode 状态码（200=成功，500=错误）
 * @param statusText 状态描述（如"ok"、"timeout"）
 * @param data 具体数据（如配网结果、设备状态）
 */
void ble_send(uint16_t statusCode, const char *statusText, const char *data)
{
    // 1. 校验输入参数（避免空指针）
    if (statusText == NULL || data == NULL)
    {
        ESP_LOGE(tag, "BLE发送参数为空（statusText或data未设置）");
        return;
    }

    // 2. 等待客户端订阅（最多等待5秒，避免发送失败）
    int wait_count = BLE_SEND_WAIT_MAX_MS / TASK_DELAY_MS;
    while (wait_count-- > 0 && !notify_state)
    {
        vTaskDelay(TASK_DELAY_MS / portTICK_PERIOD_MS);
        ESP_LOGD(tag, "等待客户端订阅（剩余时间: %dms）", wait_count * TASK_DELAY_MS);
    }

    // 3. 检查连接和订阅状态（未连接或未订阅则退出）
    if (!ble_connected_flag || !notify_state)
    {
        ESP_LOGW(tag, "BLE发送失败: 设备未连接（%d）或客户端未订阅（%d）", ble_connected_flag, notify_state);
        return;
    }

    // 4. 构建JSON格式数据（结构化响应，便于客户端解析）
    cJSON *send_ble = cJSON_CreateObject();
    if (send_ble == NULL)
    {
        ESP_LOGE(tag, "BLE发送数据JSON创建失败（内存不足）");
        return;
    }
    cJSON_AddNumberToObject(send_ble, "statusCode", statusCode); // 状态码
    cJSON_AddStringToObject(send_ble, "statusText", statusText); // 状态描述
    cJSON_AddStringToObject(send_ble, "data", data);             // 具体数据

    // 5. JSON序列化（无格式，减少数据量）
    char *send_data = cJSON_PrintUnformatted(send_ble);
    if (send_data == NULL)
    {
        ESP_LOGE(tag, "BLE发送数据JSON序列化失败（内存不足）");
        cJSON_Delete(send_ble); // 释放JSON对象
        return;
    }

    // 6. 转换数据格式（字符串→os_mbuf，适配NimBLE发送接口）
    struct os_mbuf *om = ble_hs_mbuf_from_flat(send_data, strlen(send_data));
    if (om != NULL)
    {
        // 7. 发送Notify通知（通过安全测试特征的句柄）
        int rc = ble_gattc_notify_custom(conn_handle, hrs_hrm_handle, om);
        if (rc != 0)
        {
            ESP_LOGE(tag, "BLE Notify发送失败: 错误码=%d", rc);
            os_mbuf_free_chain(om); // 发送失败，释放os_mbuf资源
        }
        else
        {
            ESP_LOGI(tag, "BLE发送成功[%d字节]: %s", strlen(send_data), send_data);
        }
    }
    else
    {
        ESP_LOGE(tag, "BLE发送缓冲区创建失败（os_mbuf分配失败）");
    }

    // 8. 释放资源（避免内存泄漏）
    free(send_data);        // 释放JSON字符串
    cJSON_Delete(send_ble); // 释放JSON对象
}

/**
 * @brief 设备重启函数（调用ESP32系统重启接口）
 */

/**
 * @brief BLE配网监控任务（监控连接超时、指令处理，确保配网流程正常）
 * @param pvParameters 任务参数（未使用）
 */
void watching_ble(void *pvParameters)
{
    // 计算超时计数阈值（将时间转换为任务循环次数）
    const int connect_timeout_count = BLE_CONNECT_TIMEOUT_MS / TASK_DELAY_MS;
    const int disconnect_timeout_count = BLE_DISCONNECT_TIMEOUT_MS / TASK_DELAY_MS;

    int connect_count = 0;    // 连接后计时（无操作超时）
    int disconnect_count = 0; // 断开后计时（超时重启）

    ESP_LOGI(tag, "BLE配网监控任务启动");

    while (true)
    {
        if (ble_connected_flag)
        {
            // 设备已连接：重置断开计时，递增连接计时
            disconnect_count = 0;
            connect_count++;

            // 1. 连接超时检查（120秒无操作则重启）
            if (connect_count >= connect_timeout_count)
            {
                ESP_LOGE(tag, "BLE连接超时（%ds无操作），设备即将重启", BLE_CONNECT_TIMEOUT_MS / 1000);
                ble_send(500, "timeout", "连接超时，设备重启"); // 发送超时响应
                restart();                                      // 重启设备
            }

            // 2. 处理配网指令（根据ble_receive_flag判断）
            if (ble_receive_flag == 2)
            {
                connect_count = 0;    // 重置超时计时（有有效指令）
                ble_receive_flag = 0; // 清除指令标志

                vTaskDelay(2000 / portTICK_PERIOD_MS);                 // 延迟2秒，确保客户端准备就绪
                ble_send(200, "ok", "开始配置设备（即将初始化MQTT）"); // 发送成功响应
                ESP_LOGI(tag, "BLE配网指令处理完成，启动MQTT初始化");
                xSemaphoreGive(g_state_switch_sem); // 释放状态切换信号量
            }
            else if (ble_receive_flag == 1)
            {
                connect_count = 0;    // 重置超时计时（有指令，即使错误）
                ble_receive_flag = 0; // 清除指令标志

                ble_send(500, "error", "配网指令格式错误，请检查关键字"); // 发送错误响应
                ESP_LOGW(tag, "BLE配网指令格式错误，已通知客户端");
            }
        }
        else
        {
            // 设备未连接：重置连接计时，递增断开计时
            connect_count = 0;
            disconnect_count++;

            // 断开超时检查（1小时未连接则重启，释放资源）
            if (disconnect_count >= disconnect_timeout_count)
            {
                ESP_LOGE(tag, "BLE长时间未连接（%ds），设备即将重启", BLE_DISCONNECT_TIMEOUT_MS / 1000);
                restart(); // 重启设备
            }
        }

        // 任务循环延迟（100ms，平衡响应速度和CPU占用）
        vTaskDelay(TASK_DELAY_MS / portTICK_PERIOD_MS);
    }
}

/**
 * @brief ESP32 BLE模块初始化（入口函数，适配ESP-IDF v5.5）
 */
void esp32_ble_init(void)
{
    int rc;

    // 1. 初始化NVS（BLE依赖NVS存储设备地址、绑定信息等，必须先初始化）
    esp_err_t nvs_err = nvs_flash_init();
    if (nvs_err == ESP_ERR_NVS_NO_FREE_PAGES || nvs_err == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        // NVS分区无空闲空间或版本不匹配：擦除后重新初始化
        ESP_LOGW(tag, "NVS初始化失败（%s），尝试擦除后重新初始化", esp_err_to_name(nvs_err));
        ESP_ERROR_CHECK(nvs_flash_erase());
        nvs_err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(nvs_err); // 确保NVS初始化成功
    ESP_LOGI(tag, "NVS初始化完成（BLE依赖NVS存储设备信息）");

    // 2. 初始化NimBLE协议栈（ESP-IDF v5.5中自动处理HCI和控制器初始化，无需手动调用esp_nimble_hci_init()）
    nimble_port_init();
    ESP_LOGI(tag, "NimBLE协议栈初始化完成（自动处理HCI和BLE控制器）");

    // 3. 配置NimBLE回调函数（同步、重置、GATT注册）
    ble_hs_cfg.sync_cb = blehr_on_sync;                  // 协议栈同步完成回调
    ble_hs_cfg.reset_cb = blehr_on_reset;                // 协议栈重置回调
    ble_hs_cfg.gatts_register_cb = gatt_svr_register_cb; // GATT服务注册回调

    // 4. 初始化GATT服务（注册安全测试服务和设备信息服务）
    rc = gatt_svr_init();
    if (rc != 0)
    {
        ESP_LOGE(tag, "GATT服务初始化失败，BLE模块启动中止: 错误码=%d", rc);
        nimble_port_deinit(); // 初始化失败，释放NimBLE资源
        return;
    }

    // 5. 启动BLE主机任务（NimBLE协议栈主循环，必须在FreeRTOS任务中运行）
    nimble_port_freertos_init(blehr_host_task);

    // 6. 创建BLE配网监控任务（监控超时和指令处理）
    if (xTaskCreate(watching_ble, "watching_ble", 4096, NULL, 10, NULL) != pdPASS)
    {
        ESP_LOGE(tag, "BLE配网监控任务创建失败（内存不足）");
        nimble_port_deinit(); // 任务创建失败，释放NimBLE资源
        return;
    }
    ESP_LOGI(tag, "ESP32 BLE模块初始化完成");
    printf("-------已开启蓝牙,请先配网-------\r\n");
}
