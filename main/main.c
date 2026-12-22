#include "main.h"

//**********************************************************************************************************************

void handle_error(char *msg, bool reboot) {
	ESP_LOGI(TAG_ERROR, "%s", msg);
	if (reboot) esp_restart(); else gpio_set_level(PIN_ERROR_LED, 1);
}

//**********************************************************************************************************************

void wifi_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data) {
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        ESP_ERROR_CHECK(esp_wifi_connect());
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        ESP_LOGE(TAG_ERROR, "Disconnected; reconnecting");
        esp_wifi_connect();
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        ESP_LOGI(TAG_INFO, "Got IP: " IPSTR, IP2STR(&event->ip_info.ip));
    }
}

//**********************************************************************************************************************

void espnow_send_cb(const esp_now_send_info_t *tx_info, esp_now_send_status_t status) {
    if (tx_info == NULL) {
        handle_error("Send cb arg error", false);
        return;
    }
    if (status == ESP_NOW_SEND_FAIL) {
        handle_error("Error sending.", false);
    } else {
        ESP_LOGI(TAG_INFO, "Data sent successfully.");
    }
}

//**********************************************************************************************************************

int get_signal_level(int us_timeout, bool state) {
	int uSec = 0;
	while(gpio_get_level(PIN_DHT) == state) {
		if (uSec > us_timeout) return -1;
		++uSec;
		esp_rom_delay_us(1);		// uSec delay
	}
	return uSec;
}

int read_dht() {
    int uSec;
	uint8_t byte_index, bit_index, dht_data[MAX_DHT_DATA_SIZE];
	uSec = 0;
	byte_index = 0;
	bit_index = 7;

	memset(dht_data, 0, MAX_DHT_DATA_SIZE);

	// Send start signal to DHT sensor
	gpio_set_direction(PIN_DHT, GPIO_MODE_OUTPUT);

	// Pull down for 3 ms for a smooth and nice wake up 
	gpio_set_level(PIN_DHT, 0);
	esp_rom_delay_us(3000);

	// Pull up for 25 us for a gentile asking for data
	gpio_set_level(PIN_DHT, 1);
	esp_rom_delay_us(25);

	// Now we can change to input mode.
	// DHT will keep the line low for 80 us and then high for 80us.
	gpio_set_direction(PIN_DHT, GPIO_MODE_INPUT);
	if ((uSec = get_signal_level(85, 0)) < 0) return DHT_TIMEOUT_ERROR;
	if ((uSec = get_signal_level(85, 1)) < 0) return DHT_TIMEOUT_ERROR;

	// No errors, read the 40 data bits
	for(int8_t i = 0; i < DHT22_NUM_DATA_BITS; i++) {
		// Starts new data transmission with >50us low signal
		if ((uSec = get_signal_level(56, 0)) < 0) return DHT_TIMEOUT_ERROR;

		// Check to see if after >70us rx data is a 0 or a 1
		if ((uSec = get_signal_level(75, 1)) < 0) return DHT_TIMEOUT_ERROR;

		// Add the current read to the output data
		// since all dhtData array where set to 0 at the start, 
		// only look for "1" (>28us us)
		if (uSec > 40) dht_data[byte_index] |= (1 << bit_index);
		
		// Index to next byte
		if (bit_index == 0) { 
			bit_index = 7; 
			++byte_index; 
		} else bit_index--;
	}

	// if(dht_data[2] & 0x80) temperature *= -1;	// negative temp, brrr it's freezing

	// Verify if checksum is ok. If so, then we can create an esp send request.
	// Checksum is the sum of Data 8 bits masked out 0xFF
	if (dht_data[4] == ((dht_data[0] + dht_data[1] + dht_data[2] + dht_data[3]) & 0xFF)) {        
        send_data->data_bits = (((dht_data[0] << 8) | dht_data[1]) << 16) | ((dht_data[2] << 8) | dht_data[3]);
		return DHT_OK;
    } else  {
		return DHT_CHECKSUM_ERROR;
    }
}

void task_read_dht(void *arg) {	
    int ret;
	while (true) {
		ulTaskNotifyTakeIndexed(0, pdTRUE, portMAX_DELAY);

        if ((ret = read_dht() == DHT_TIMEOUT_ERROR)) {
            handle_error("DHT timeout error", false);
        } else if (ret == DHT_CHECKSUM_ERROR) {
            handle_error("DHT checksum error", false);
        } else {
            if ((ret = esp_now_send(dest_mac_address, ((const uint8_t *) send_data), 
                    sizeof(espnow_data_t))) != ESP_OK) {
                handle_error("Send error", false);
            } else {
                ESP_LOGI(TAG_INFO, "Successfully read values from DHT.");
            }
        }
        
        vTaskDelay(1000);
	}
}

//**********************************************************************************************************************

void timer_callback_read_dht(TimerHandle_t xTimer) {
	xTaskNotifyGiveIndexed(read_dht_task_handler, 0);
}

//**********************************************************************************************************************

esp_err_t init_pins() {
	// Error LED
    gpio_config_t error_led_config = {
        .pin_bit_mask = (1ULL << PIN_ERROR_LED),
        .mode = GPIO_MODE_OUTPUT,            // Set as input
        .pull_up_en = GPIO_PULLUP_DISABLE,  // Disable pull-up
        .pull_down_en = GPIO_PULLDOWN_DISABLE,  // Disable pull-down
        .intr_type = GPIO_INTR_DISABLE             // Disable interrupts
    };
    return gpio_config(&error_led_config);
}

void init_wifi() {
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL));

    wifi_config_t wifi_config = {0};
    snprintf((char *) wifi_config.sta.ssid, sizeof(wifi_config.sta.ssid), "%s", CONFIG_WIFI_SSID);
    snprintf((char *) &wifi_config.sta.password, sizeof(wifi_config.sta.password), "%s", CONFIG_WIFI_PASSWORD);

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_channel(CONFIG_ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE));
}

esp_err_t init_espnow(void) {
    // Initialize ESPNOW and register sending callback function.
    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_send_cb(espnow_send_cb));
#if CONFIG_ESPNOW_ENABLE_POWER_SAVE
    ESP_ERROR_CHECK(esp_now_set_wake_window(CONFIG_ESPNOW_WAKE_WINDOW));
    ESP_ERROR_CHECK(esp_wifi_connectionless_module_set_wake_interval(CONFIG_ESPNOW_WAKE_INTERVAL));
#endif
    // Add broadcast peer information to peer list.
    esp_now_peer_info_t *peer = (esp_now_peer_info_t *) calloc(1, sizeof(esp_now_peer_info_t));
    if (peer == NULL) {
        handle_error("Calloc peer information fail", true);
    }
    memset(peer, 0, sizeof(esp_now_peer_info_t));
    peer->channel = CONFIG_ESPNOW_CHANNEL;
    peer->ifidx = ESPNOW_WIFI_IF;
    peer->encrypt = false;
    memcpy(peer->peer_addr, dest_mac_address, ESP_NOW_ETH_ALEN);
    ESP_ERROR_CHECK(esp_now_add_peer(peer));
    free(peer);

    // Initialize sending parameters.
    if ((send_data = (espnow_data_t *) calloc(1, sizeof(espnow_data_t))) == NULL) {
        handle_error("Calloc send parameter fail", true);
    }
    memset(send_data, 0, sizeof(espnow_data_t));

    return ESP_OK;
}

//**********************************************************************************************************************

void app_main(void) {
	// Init pins
    ESP_LOGI(TAG_INFO, "Initializing pins ...");
	ESP_ERROR_CHECK(init_pins());

    // Init Wi-Fi
    ESP_LOGI(TAG_INFO, "Initializing Wi-Fi ...");
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    init_wifi();

	// Init ESPNOW.
    ESP_LOGI(TAG_INFO, "Initializing ESPNOW ...");
	ESP_ERROR_CHECK(init_espnow());

	// Create tasks
    ESP_LOGI(TAG_INFO, "Creating tasks ...");
	BaseType_t result;
	if ((result = xTaskCreate(task_read_dht, "read_dht", 4096, NULL, 1, &read_dht_task_handler)) != pdPASS) {
        handle_error("Error creating read_dht task.", true);
    }
	
	// Create timers
    ESP_LOGI(TAG_INFO, "Creating timers ...");
    if ((read_dht_timer = xTimerCreate("read-dht-timer", pdMS_TO_TICKS(READ_DHT_MS), pdTRUE, NULL,
            timer_callback_read_dht)) == NULL) {
        handle_error("Error creating read-dht-timer.", true);
    }

    // Start first run of task.
    xTaskNotifyGiveIndexed(read_dht_task_handler, 0);
	
	// Start timers
    ESP_LOGI(TAG_INFO, "Starting timers ...");
	xTimerStart(read_dht_timer, 0);
}