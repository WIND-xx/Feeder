/**
 * @file ble_tools.c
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

/* Private includes ----------------------------------------------------------*/
#include "common.h"
/* Private typedef -----------------------------------------------------------*/
static const char *manuf_name = "EV IOT";       // 制造商
static const char *model_num = "Feeder Config"; // 设备号,配网信息中可更改
static const char *tag = "NimBLE_BLE";
bool notify_state;
bool ble_connected_flag;
uint8_t ble_receive_flag;
uint8_t apply_pass_flag = 0;
uint16_t conn_handle;
uint16_t hrs_hrm_handle;
static char device_name[64] = {0};
static int blehr_gap_event(struct ble_gap_event *event, void *arg);
static uint8_t blehr_addr_type;
/* Private define ------------------------------------------------------------*/
/* Private macro -------------------------------------------------------------*/
SemaphoreHandle_t register_sem;
/* Private function prototypes -----------------------------------------------*/
/* Private user code ---------------------------------------------------------*/
/* 59462f12-9543-9999-12c8-58b459a2712d */
static const ble_uuid128_t gatt_svr_svc_sec_test_uuid =
    BLE_UUID128_INIT(0x2d, 0x71, 0xa2, 0x59, 0xb4, 0x58, 0xc8, 0x12, 0x99, 0x99, 0x43, 0x95, 0x12, 0x2f, 0x46, 0x59);

/* 5c3a659e-897e-45e1-b016-007107c96df7 */
static const ble_uuid128_t gatt_svr_chr_sec_test_static_uuid =
    BLE_UUID128_INIT(0xf7, 0x6d, 0xc9, 0x07, 0x71, 0x00, 0x16, 0xb0, 0xe1, 0x45, 0x7e, 0x89, 0x9e, 0x65, 0x3a, 0x5c);

static int gatt_svr_chr_access_device_info(uint16_t conn_handle, uint16_t attr_handle,
                                           struct ble_gatt_access_ctxt *ctxt, void *arg);

static int gatt_svr_chr_access_sec_test(uint16_t conn_handle, uint16_t attr_handle, struct ble_gatt_access_ctxt *ctxt,
                                        void *arg);

static const struct ble_gatt_svc_def gatt_svr_svcs[] = {
    {/*** Service: Security test. */
     .type = BLE_GATT_SVC_TYPE_PRIMARY,
     .uuid = &gatt_svr_svc_sec_test_uuid.u,
     .characteristics = (struct ble_gatt_chr_def[]){{
                                                        /*** Characteristic: Static value. */
                                                        .uuid = &gatt_svr_chr_sec_test_static_uuid.u,
                                                        .access_cb = gatt_svr_chr_access_sec_test,
                                                        .val_handle = &hrs_hrm_handle,
                                                        .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY |
                                                                 BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC,
                                                    },

                                                    {
                                                        0, /* No more characteristics in this service. */
                                                    }}},

    {/* Service: Device Information */
     .type = BLE_GATT_SVC_TYPE_PRIMARY,
     .uuid = BLE_UUID16_DECLARE(GATT_DEVICE_INFO_UUID),
     .characteristics =
         (struct ble_gatt_chr_def[]){
             {
                 /* Characteristic: * Manufacturer name */
                 .uuid = BLE_UUID16_DECLARE(GATT_MANUFACTURER_NAME_UUID),
                 .access_cb = gatt_svr_chr_access_device_info,
                 .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE,
             },
             {
                 /* Characteristic: Model number string */
                 .uuid = BLE_UUID16_DECLARE(GATT_MODEL_NUMBER_UUID),
                 .access_cb = gatt_svr_chr_access_device_info,
                 .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE,
             },
             {
                 0, /* No more characteristics in this service */
             },
         }},

    {
        0, /* No more services */
    },
};
// 接收处理蓝牙数据
// {"method":"config_device","msg_id":9370}
static int gatt_svr_chr_write(struct os_mbuf *om)
{
    uint16_t om_len;

    char iot_config_string[512] = {0};
    om_len = OS_MBUF_PKTLEN(om);
    ble_hs_mbuf_to_flat(om, iot_config_string, om_len, NULL);
    iot_config_string[om_len] = '\0';

    printf("om_len: %d, %s\r\n\r\n", om_len, iot_config_string);
    // 开始配网指令 {"type":"ble","method":"config_device"}
    if (strstr(iot_config_string, "\"method\":\"config_device\"") != NULL)
    {
        printf("蓝牙指令正确,开始配网!!!\r\n");
        apply_pass_flag = 1;
        ble_receive_flag = 2;
    }
    else
    {
        printf("蓝牙指令错误,开始配网!!!\r\n");
        ble_receive_flag = 1;
    }

    return 0;
}

static int gatt_svr_chr_access_sec_test(uint16_t conn_handle, uint16_t attr_handle, struct ble_gatt_access_ctxt *ctxt,
                                        void *arg)
{
    const ble_uuid_t *uuid;
    // uint16_t temp_str[256] = {0};
    // uint16_t temp_str_len = 0;
    int rc;

    uuid = ctxt->chr->uuid;

    /* Determine which characteristic is being accessed by examining its
     * 128-bit UUID.
     */

    if (ble_uuid_cmp(uuid, &gatt_svr_chr_sec_test_static_uuid.u) == 0)
    {
        switch (ctxt->op)
        {
        case BLE_GATT_ACCESS_OP_READ_CHR:
            // read_net_info((uint8_t *)temp_str);
            // temp_str_len = (uint16_t)strlen((char *)temp_str);
            // rc = os_mbuf_append(ctxt->om, &temp_str, temp_str_len);
            // return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;

        case BLE_GATT_ACCESS_OP_WRITE_CHR:
            rc = gatt_svr_chr_write(ctxt->om);
            return rc;

        default:
            assert(0);
            return BLE_ATT_ERR_UNLIKELY;
        }
    }

    /* Unknown characteristic; the nimble stack should not have called this
     * function.
     */
    assert(0);
    return BLE_ATT_ERR_UNLIKELY;
}

static int gatt_svr_chr_access_device_info(uint16_t conn_handle, uint16_t attr_handle,
                                           struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    uint16_t uuid;
    int rc;

    uuid = ble_uuid_u16(ctxt->chr->uuid);

    if (uuid == GATT_MODEL_NUMBER_UUID)
    {
        rc = os_mbuf_append(ctxt->om, model_num, strlen(model_num));
        return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }

    if (uuid == GATT_MANUFACTURER_NAME_UUID)
    {
        rc = os_mbuf_append(ctxt->om, manuf_name, strlen(manuf_name));
        return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }

    assert(0);
    return BLE_ATT_ERR_UNLIKELY;
}

void gatt_svr_register_cb(struct ble_gatt_register_ctxt *ctxt, void *arg)
{
    char buf[BLE_UUID_STR_LEN];

    switch (ctxt->op)
    {
    case BLE_GATT_REGISTER_OP_SVC:
        MODLOG_DFLT(DEBUG, "registered service %s with handle=%d\n", ble_uuid_to_str(ctxt->svc.svc_def->uuid, buf),
                    ctxt->svc.handle);
        break;

    case BLE_GATT_REGISTER_OP_CHR:
        MODLOG_DFLT(DEBUG,
                    "registering characteristic %s with "
                    "def_handle=%d val_handle=%d\n",
                    ble_uuid_to_str(ctxt->chr.chr_def->uuid, buf), ctxt->chr.def_handle, ctxt->chr.val_handle);
        break;

    case BLE_GATT_REGISTER_OP_DSC:
        MODLOG_DFLT(DEBUG, "registering descriptor %s with handle=%d\n", ble_uuid_to_str(ctxt->dsc.dsc_def->uuid, buf),
                    ctxt->dsc.handle);
        break;

    default:
        assert(0);
        break;
    }
}

int gatt_svr_init(void)
{
    int rc;

    ble_svc_gap_init();
    ble_svc_gatt_init();

    rc = ble_gatts_count_cfg(gatt_svr_svcs);
    if (rc != 0)
    {
        return rc;
    }

    rc = ble_gatts_add_svcs(gatt_svr_svcs);
    if (rc != 0)
    {
        return rc;
    }

    return 0;
}

/**
 * Utility function to log an array of bytes.
 */
void print_bytes(const uint8_t *bytes, int len)
{
    int i;
    for (i = 0; i < len; i++)
    {
        MODLOG_DFLT(INFO, "%s0x%02x", i != 0 ? ":" : "", bytes[i]);
    }
}

void print_addr(const void *addr)
{
    const uint8_t *u8p;

    u8p = addr;
    MODLOG_DFLT(INFO, "%02x:%02x:%02x:%02x:%02x:%02x", u8p[5], u8p[4], u8p[3], u8p[2], u8p[1], u8p[0]);
}

/*
 * 通过以下参数启用广播:
 *     o 通用发现模式
 *     o 无向可连接模式
 */
static void blehr_advertise(void)
{
    struct ble_gap_adv_params adv_params;
    struct ble_hs_adv_fields fields;
    int rc;

    /*
     *  Set the advertisement data included in our advertisements:
     *     o Flags (indicates advertisement type and other general info)
     *     o Advertising tx power
     *     o Device name
     */
    memset(&fields, 0, sizeof(fields));

    /*
     * Advertise two flags:
     *      o Discoverability in forthcoming advertisement (general)
     *      o BLE-only (BR/EDR unsupported)
     */
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;

    /*
     * Indicate that the TX power level field should be included; have the
     * stack fill this value automatically.  This is done by assigning the
     * special value BLE_HS_ADV_TX_PWR_LVL_AUTO.
     */
    fields.tx_pwr_lvl_is_present = 1;
    fields.tx_pwr_lvl = BLE_HS_ADV_TX_PWR_LVL_AUTO;

    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    sprintf(device_name, "EV_FD_%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    fields.name = (uint8_t *)device_name;
    fields.name_len = strlen(device_name);
    fields.name_is_complete = 1;

    rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0)
    {
        MODLOG_DFLT(ERROR, "error setting advertisement data; rc=%d\n", rc);
        return;
    }

    /* Begin advertising */
    memset(&adv_params, 0, sizeof(adv_params));
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    rc = ble_gap_adv_start(blehr_addr_type, NULL, BLE_HS_FOREVER, &adv_params, blehr_gap_event, NULL);
    if (rc != 0)
    {
        MODLOG_DFLT(ERROR, "error enabling advertisement; rc=%d\n", rc);
        return;
    }
}
/**
 * @brief BLEHR GAP事件
 *
 * @param event 触发事件
 * @param arg 参数
 * @return int
 */
static int blehr_gap_event(struct ble_gap_event *event, void *arg)
{
    switch (event->type)
    {
    case BLE_GAP_EVENT_CONNECT:
        /* A new connection was established or a connection attempt failed */
        MODLOG_DFLT(INFO, "connection %s; status=%d\n", event->connect.status == 0 ? "established" : "failed",
                    event->connect.status);
        ble_connected_flag = true;
        printf("蓝牙已连接～～～\n");
        if (event->connect.status != 0)
        {
            /* Connection failed; resume advertising */
            blehr_advertise();
        }
        conn_handle = event->connect.conn_handle;
        break;

    case BLE_GAP_EVENT_DISCONNECT:
        MODLOG_DFLT(INFO, "disconnect; reason=%d\n", event->disconnect.reason);
        ble_connected_flag = false;
        printf("蓝牙已断开～～～\n");
        /* Connection terminated; resume advertising */
        blehr_advertise();
        break;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        MODLOG_DFLT(INFO, "adv complete\n");
        blehr_advertise();
        break;

    case BLE_GAP_EVENT_SUBSCRIBE:
        MODLOG_DFLT(INFO,
                    "subscribe event; cur_notify=%d\n value handle; "
                    "val_handle=%d\n",
                    event->subscribe.cur_notify, hrs_hrm_handle);
        if (event->subscribe.attr_handle == hrs_hrm_handle)
        {
            notify_state = event->subscribe.cur_notify;
            ESP_LOGI(tag, " notify_state = %d\r\n", notify_state);
        }
        else if (event->subscribe.attr_handle != hrs_hrm_handle)
        {
            notify_state = event->subscribe.cur_notify;
            ESP_LOGI(tag, " notify_state = %d\r\n", notify_state);
        }
        ESP_LOGI("BLE_GAP_SUBSCRIBE_EVENT", "conn_handle from subscribe=%d", conn_handle);
        break;

    case BLE_GAP_EVENT_MTU:
        MODLOG_DFLT(INFO, "mtu update event; conn_handle=%d mtu=%d\n", event->mtu.conn_handle, event->mtu.value);
        break;
    }

    return 0;
}

static void blehr_on_sync(void)
{
    int rc;

    rc = ble_hs_id_infer_auto(0, &blehr_addr_type);
    assert(rc == 0);

    uint8_t addr_val[6] = {0};
    rc = ble_hs_id_copy_addr(blehr_addr_type, addr_val, NULL);

    MODLOG_DFLT(INFO, "Device Address: ");
    print_addr(addr_val);
    MODLOG_DFLT(INFO, "\n");

    /* Begin advertising */
    blehr_advertise();
}

static void blehr_on_reset(int reason)
{
    MODLOG_DFLT(ERROR, "Resetting state; reason=%d\n", reason);
}

void blehr_host_task(void *param)
{
    ESP_LOGI(tag, "BLE Host Task Started");
    /* This function will return only when nimble_port_stop() is executed */
    nimble_port_run();

    nimble_port_freertos_deinit();
}

void ble_send(uint16_t statusCode, char *statusText, char *data)
{
    uint16_t count = 0;

    while (count <= 50 * 10)
    {
        count++;
        vTaskDelay(100 / portTICK_PERIOD_MS);
        ESP_LOGI(tag, "waiting = %d,notify_state = %d", count, notify_state);
        if (notify_state)
        {
            ESP_LOGI(tag, "wait over");
            break;
        }
    }

    if (ble_connected_flag && notify_state)
    {
        int rc;
        struct os_mbuf *om; // 打包内存buf

        cJSON *send_ble_temp = cJSON_CreateObject();
        cJSON_AddNumberToObject(send_ble_temp, "statusCode", statusCode);
        cJSON_AddStringToObject(send_ble_temp, "statusText", statusText);
        cJSON_AddStringToObject(send_ble_temp, "data", data);
        char *send_data = cJSON_PrintUnformatted(send_ble_temp);
        if (send_data != NULL)
        {
            printf("BLE Send = %s,Length = %d\n", send_data, strlen(send_data));
            om = ble_hs_mbuf_from_flat(send_data, strlen(send_data));
            rc = ble_gattc_notify_custom(conn_handle, hrs_hrm_handle, om);
            assert(rc == 0);

            free(send_data);
            send_data = NULL;
        }
        else
        {
            printf("send_data 构造错误\r\n");
        }
        cJSON_Delete(send_ble_temp);
    }
    else
    {
        ESP_LOGW(tag, "BLE 未连接 或 未订阅!!!");
    }
}

/**
 * @brief 监控设备配网进度
 *
 * @param pvParameters
 */
void watching_ble(void *pvParameters)
{
    uint16_t count = 0, count1 = 0;
    while (true) // 蓝牙小程序已订阅
    {
        if ((ble_connected_flag == true)) // 蓝牙在连接状态不会执行下面的无连接计时重启
        {
            count1 = 0;
            count++;
            if (count == 120 * 10) // 进入配网120秒则超时重启
            {
                printf("蓝牙-已连接，长时间未操作，即将自动重启!!!\r\n");
                ble_send(500, "timeout, error", "Please Reconnection!!!");
                ESP_LOGE(tag, "配网等待超时!!!即将重启!!!");
                // restart(); // 如果蓝牙回复超时则重启。
            }
            if (ble_receive_flag == 2)
            {
                count = 0;
                ble_receive_flag = 0;
                vTaskDelay(2000 / portTICK_PERIOD_MS);
                ble_send(200, "ok", "Configure the device now");
                printf("准备初始化MQTT,开始申领设备!!!\n");
                // wifi_init_esp();
                mqtt_init();
                // restart();
            }
            else if (ble_receive_flag == 1)
            {
                count = 0;
                ble_receive_flag = 0;
                ble_send(500, "err", "Please check the Bluetooth command!!!");
            }
            else
            {
                ;
            }
        }
        count1++;
        if (count1 == 60 * 60 * 10) // 60分钟(1小时)无连接则超时重启
        {
            printf("蓝牙-未连接，长时间未操作，即将自动重启!!!\r\n");
            // ble_send(500,"timeout, error","Please Reconnection!!!");
            // ESP_LOGE(tag, "配网等待超时!!!即将重启!!!");
            restart(); // 如果蓝牙回复超时则重启。
        }
        vTaskDelay(100 / portTICK_PERIOD_MS);
    }
    restart();
    vTaskDelete(NULL);
}
/* This function simulates heart beat and notifies it to the client */
void esp32_ble_init(void)
{
    int rc;
    esp_err_t ret;

    // 初始化 NimBLE 控制器和 HCI
    ret = nimble_port_init();
    ESP_ERROR_CHECK(ret);

    // 初始化 NimBLE 主机配置
    ble_hs_cfg.sync_cb = blehr_on_sync;
    ble_hs_cfg.reset_cb = blehr_on_reset;

    rc = gatt_svr_init();
    assert(rc == 0);

    // 设置默认设备名称
    rc = ble_svc_gap_device_name_set(device_name);
    assert(rc == 0);

    // 启动 NimBLE 任务
    nimble_port_freertos_init(blehr_host_task);

    // 创建 BLE 监控任务
    xTaskCreate(watching_ble, "watching_ble", 4096, NULL, 8, NULL);
}