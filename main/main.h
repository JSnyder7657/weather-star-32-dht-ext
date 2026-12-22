#ifndef MAIN_H
#define MAIN_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "esp_wifi.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_mac.h"
#include "esp_now.h"
#include "esp_crc.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "driver/gpio.h"
#include "ws32_shared.h"

// Constants
//**********************************************************************************************************************

// ESP NOW
#if CONFIG_ESPNOW_WIFI_MODE_STATION
#define ESPNOW_WIFI_MODE WIFI_MODE_STA
#define ESPNOW_WIFI_IF   WIFI_IF_STA
#else
#define ESPNOW_WIFI_MODE WIFI_MODE_AP
#define ESPNOW_WIFI_IF   WIFI_IF_AP
#endif

#define ESPNOW_QUEUE_SIZE   UINT8_C(6)

// DHT22
#define MAX_DHT_DATA_SIZE INT8_C(5)
#define DHT22_NUM_DATA_BITS	INT8_C(40)
#define READ_DHT_MS UINT16_C(1000)

// Pins
#define PIN_DHT	27
#define PIN_ERROR_LED   32

// Tags
#define TAG_INFO    "[INFO]"
#define TAG_ERROR   "[ERROR]"

// Structs and enums
//**********************************************************************************************************************

typedef struct {
    uint8_t mac_addr[ESP_NOW_ETH_ALEN];
    esp_now_send_status_t status;
} espnow_event_send_cb_t;

typedef struct {
    uint32_t magic;                       //Magic number to determine which device to send unicast ESPNOW data.
    uint16_t count;                       //Total count of unicast ESPNOW data to be sent.
    int len;                              //Length of ESPNOW data to be sent, unit: byte.
    uint32_t *data_bits;                  //Buffer pointing to ESPNOW data.
    uint8_t dest_mac[ESP_NOW_ETH_ALEN];   //MAC address of destination device.
} espnow_send_param_t;

enum {
    ESPNOW_DATA_BROADCAST,
    ESPNOW_DATA_UNICAST,
    ESPNOW_DATA_MAX,
};

enum {
    DHT_OK,
    DHT_TIMEOUT_ERROR,
    DHT_CHECKSUM_ERROR
};

// Global vars
//**********************************************************************************************************************

static const uint8_t dest_mac_address[ESP_NOW_ETH_ALEN] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

espnow_send_param_t *send_param = NULL;

TimerHandle_t read_dht_timer;
TaskHandle_t read_dht_task_handler;

// Function headers
//**********************************************************************************************************************

void handle_error(char *msg, bool reboot);

//**********************************************************************************************************************

void espnow_send_cb(const esp_now_send_info_t *tx_info, esp_now_send_status_t status);
void espnow_data_prepare(espnow_send_param_t *send_param);

//**********************************************************************************************************************

int get_signal_level(int us_timeout, bool state);
int read_dht(uint32_t *data_bits);
void task_read_dht(void *arg);

//**********************************************************************************************************************

void timer_callback_read_dht(TimerHandle_t xTimer);

//**********************************************************************************************************************

esp_err_t init_pins();
esp_err_t init_espnow(void);

#endif