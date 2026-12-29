#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"

#include "driver/gpio.h"
#include "driver/ledc.h"

#include "esp_timer.h"
#include "esp_rom_sys.h"
#include "esp_err.h"
#include "esp_log.h"

#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "nvs_flash.h"

#include "parking_config.h"

// =================================================
// PINOVI - WEMOS LOLIN32 LITE
// =================================================

#define IR_PIN          GPIO_NUM_27
#define TRIG_PIN        GPIO_NUM_23
#define ECHO_PIN        GPIO_NUM_18
#define SERVO_PIN       GPIO_NUM_13

#define LED_RED_PIN     GPIO_NUM_25
#define LED_GREEN_PIN   GPIO_NUM_26

#define BUZZER_PIN      GPIO_NUM_14

// =================================================
// PODESAVANJA
// =================================================

#define IR_ACTIVE_LEVEL 0

#define BUZZER_ON_LEVEL 1
#define BUZZER_OFF_LEVEL 0

#define GATE_CLOSED_ANGLE 0
#define GATE_OPEN_ANGLE   90

#define SERVO_STEP_MS 12

#define PARK_DISTANCE_CM  15.0
#define LEAVE_DISTANCE_CM 20.0

#define PARK_CONFIRM_MS  2000
#define LEAVE_CONFIRM_MS 1500

#define US_READ_INTERVAL_MS 100
#define US_TIMEOUT_US 12000

#define IR_CONFIRM_MS 300

#define GATE_CLEAR_MS 2000
#define GATE_OPEN_TIMEOUT_MS 15000

#define ENTRY_TIMEOUT_MS 60000

#define BILLING_INTERVAL_MS 60000

#define PRICE_PER_INTERVAL 10

#define SERVO_FREQUENCY 50
#define SERVO_RESOLUTION LEDC_TIMER_14_BIT

// =================================================
// STANJA PARKINGA
// =================================================

typedef enum {
    ST_FREE,
    ST_ENTERING,
    ST_OCCUPIED,
    ST_LEAVING
} State;

static const char *STATE_NAMES[] = {
    "SLOBODNO",
    "ULAZI",
    "ZAUZETO",
    "IZLAZI"
};

static State state = ST_FREE;

static uint64_t state_since = 0;

// =================================================
// GLOBALNE PROMENLJIVE
// =================================================

// Servo

static int servo_angle = GATE_CLOSED_ANGLE;
static int servo_target = GATE_CLOSED_ANGLE;

static uint64_t last_servo_step = 0;

// Rampa

static bool gate_open = false;
static bool gate_pass_seen = false;

static uint64_t gate_opened_at = 0;

// IR senzor

static bool ir_raw = false;
static bool ir_confirmed = false;

static uint64_t ir_since = 0;
static uint64_t ir_clear_since = 0;

// Ultrazvucni senzor

static float distance_cm = 999.0;

static uint64_t last_us_read = 0;

static uint64_t near_since = 0;
static uint64_t far_since = 0;

// Buzzer

static uint64_t buzzer_off_at = 0;

// Naplata

static uint64_t park_start = 0;

static int billed_intervals = 0;
static int total_cost = 0;

// Poslednja sesija

static uint32_t last_session_sec = 0;
static int last_session_cost = 0;


// =================================================
// WI-FI + BACKEND STATUS
// =================================================

#define WIFI_CONNECTED_BIT BIT0
#define PARKING_HTTP_TASK_STACK 6144

static EventGroupHandle_t wifi_event_group;

static const char *NETWORK_TAG = "SMART_PARKING_NET";

static int wifi_retry_count = 0;

static portMUX_TYPE snapshot_mux = portMUX_INITIALIZER_UNLOCKED;

typedef struct {
    char state[16];
    bool ir_detected;
    float distance_cm;
    bool gate_open;
    int current_cost_rsd;
    uint32_t current_session_seconds;
    uint32_t last_session_seconds;
    int last_session_cost_rsd;
} parking_snapshot_t;

static parking_snapshot_t dashboard_snapshot;


// =================================================
// DEKLARACIJA FUNKCIJE VREMENA
// =================================================

static uint64_t get_time_ms(void);


// =================================================
// SNAPSHOT ZA WEB DASHBOARD
// =================================================

static void publish_dashboard_snapshot(void)
{
    parking_snapshot_t snapshot = {0};

    uint64_t now = get_time_ms();

    snprintf(
        snapshot.state,
        sizeof(snapshot.state),
             "%s",
             STATE_NAMES[state]
    );

    snapshot.ir_detected = ir_raw;
    snapshot.distance_cm = distance_cm;
    snapshot.gate_open = gate_open;

    snapshot.current_cost_rsd =
    (state == ST_OCCUPIED) ? total_cost : 0;

    snapshot.current_session_seconds =
    (state == ST_OCCUPIED)
    ? (uint32_t)((now - park_start) / 1000ULL)
    : 0;

    snapshot.last_session_seconds = last_session_sec;
    snapshot.last_session_cost_rsd = last_session_cost;

    portENTER_CRITICAL(&snapshot_mux);

    dashboard_snapshot = snapshot;

    portEXIT_CRITICAL(&snapshot_mux);
}


// =================================================
// WI-FI EVENT HANDLER
// =================================================

static void wifi_event_handler(
    void *arg,
    esp_event_base_t event_base,
    int32_t event_id,
    void *event_data
)
{
    (void)arg;

    if (event_base == WIFI_EVENT &&
        event_id == WIFI_EVENT_STA_START) {

        ESP_LOGI(
            NETWORK_TAG,
            "Povezivanje na Wi-Fi..."
        );

    esp_wifi_connect();
        }

        else if (
            event_base == WIFI_EVENT &&
            event_id == WIFI_EVENT_STA_DISCONNECTED
        ) {

            xEventGroupClearBits(
                wifi_event_group,
                WIFI_CONNECTED_BIT
            );

            wifi_retry_count++;

            ESP_LOGW(
                NETWORK_TAG,
                "Wi-Fi prekinut; pokusaj ponovnog povezivanja (%d)",
                     wifi_retry_count
            );

            esp_wifi_connect();
        }

        else if (
            event_base == IP_EVENT &&
            event_id == IP_EVENT_STA_GOT_IP
        ) {

            ip_event_got_ip_t *event =
            (ip_event_got_ip_t *)event_data;

            wifi_retry_count = 0;

            xEventGroupSetBits(
                wifi_event_group,
                WIFI_CONNECTED_BIT
            );

            ESP_LOGI(
                NETWORK_TAG,
                "Wi-Fi povezan. IP: " IPSTR,
                IP2STR(&event->ip_info.ip)
            );
        }
}


// =================================================
// WI-FI INICIJALIZACIJA
// =================================================

static void wifi_init_station(void)
{
    esp_err_t nvs_ret = nvs_flash_init();

    if (
        nvs_ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        nvs_ret == ESP_ERR_NVS_NEW_VERSION_FOUND
    ) {

        ESP_ERROR_CHECK(nvs_flash_erase());

        nvs_ret = nvs_flash_init();
    }

    ESP_ERROR_CHECK(nvs_ret);

    ESP_ERROR_CHECK(esp_netif_init());

    ESP_ERROR_CHECK(esp_event_loop_create_default());

    esp_netif_create_default_wifi_sta();

    wifi_event_group = xEventGroupCreate();

    if (wifi_event_group == NULL) {

        ESP_LOGE(
            NETWORK_TAG,
            "Ne mogu da kreiram Wi-Fi event group"
        );

        abort();
    }

    wifi_init_config_t wifi_init_cfg =
    WIFI_INIT_CONFIG_DEFAULT();

    ESP_ERROR_CHECK(
        esp_wifi_init(&wifi_init_cfg)
    );

    ESP_ERROR_CHECK(
        esp_event_handler_register(
            WIFI_EVENT,
            ESP_EVENT_ANY_ID,
            &wifi_event_handler,
            NULL
        )
    );

    ESP_ERROR_CHECK(
        esp_event_handler_register(
            IP_EVENT,
            IP_EVENT_STA_GOT_IP,
            &wifi_event_handler,
            NULL
        )
    );

    wifi_config_t wifi_cfg = {0};

    snprintf(
        (char *)wifi_cfg.sta.ssid,
             sizeof(wifi_cfg.sta.ssid),
             "%s",
             PARKING_WIFI_SSID
    );

    snprintf(
        (char *)wifi_cfg.sta.password,
             sizeof(wifi_cfg.sta.password),
             "%s",
             PARKING_WIFI_PASSWORD
    );

    wifi_cfg.sta.threshold.authmode =
    (strlen(PARKING_WIFI_PASSWORD) == 0)
    ? WIFI_AUTH_OPEN
    : WIFI_AUTH_WPA2_PSK;

    wifi_cfg.sta.pmf_cfg.capable = true;

    wifi_cfg.sta.pmf_cfg.required = false;

    ESP_ERROR_CHECK(
        esp_wifi_set_mode(WIFI_MODE_STA)
    );

    ESP_ERROR_CHECK(
        esp_wifi_set_config(
            WIFI_IF_STA,
            &wifi_cfg
        )
    );

    ESP_ERROR_CHECK(
        esp_wifi_start()
    );
}


// =================================================
// HTTP TASK - SLANJE PODATAKA BACKENDU
// =================================================

static void parking_http_task(void *arg)
{
    (void)arg;

    esp_http_client_config_t http_cfg = {

        .url = PARKING_BACKEND_URL,

        .timeout_ms = PARKING_HTTP_TIMEOUT_MS,

        .keep_alive_enable = true
    };

    if (
        strncmp(
            PARKING_BACKEND_URL,
            "https://",
            8
        ) == 0
    ) {

        http_cfg.crt_bundle_attach =
        esp_crt_bundle_attach;
    }

    esp_http_client_handle_t client =
    esp_http_client_init(&http_cfg);

    if (client == NULL) {

        ESP_LOGE(
            NETWORK_TAG,
            "Ne mogu da inicijalizujem HTTP klijent"
        );

        vTaskDelete(NULL);

        return;
    }

    ESP_ERROR_CHECK(
        esp_http_client_set_method(
            client,
            HTTP_METHOD_POST
        )
    );

    ESP_ERROR_CHECK(
        esp_http_client_set_header(
            client,
            "Content-Type",
            "application/json"
        )
    );

    if (strlen(PARKING_API_KEY) > 0) {

        ESP_ERROR_CHECK(
            esp_http_client_set_header(
                client,
                "X-API-Key",
                PARKING_API_KEY
            )
        );
    }

    ESP_LOGI(
        NETWORK_TAG,
        "HTTP slanje ukljuceno: %s",
        PARKING_BACKEND_URL
    );

    while (1) {

        EventBits_t bits = xEventGroupWaitBits(
            wifi_event_group,
            WIFI_CONNECTED_BIT,
            pdFALSE,
            pdFALSE,
            pdMS_TO_TICKS(1000)
        );

        if ((bits & WIFI_CONNECTED_BIT) == 0) {
            continue;
        }

        parking_snapshot_t snapshot;

        portENTER_CRITICAL(&snapshot_mux);

        snapshot = dashboard_snapshot;

        portEXIT_CRITICAL(&snapshot_mux);

        char payload[640];

        int payload_len = snprintf(
            payload,
            sizeof(payload),

                                   "{\"deviceId\":\"%s\",\"state\":\"%s\",\"irDetected\":%s,"
                                   "\"distanceCm\":%.2f,\"gateOpen\":%s,\"currentCostRsd\":%d,"
                                   "\"currentSessionSeconds\":%lu,\"lastSessionSeconds\":%lu,"
                                   "\"lastSessionCostRsd\":%d,\"pricePerIntervalRsd\":%d,\"uptimeSeconds\":%lu}",

                                   PARKING_DEVICE_ID,

                                   snapshot.state,

                                   snapshot.ir_detected ? "true" : "false",

                                   snapshot.distance_cm,

                                   snapshot.gate_open ? "true" : "false",

                                   snapshot.current_cost_rsd,

                                   (unsigned long)snapshot.current_session_seconds,

                                   (unsigned long)snapshot.last_session_seconds,

                                   snapshot.last_session_cost_rsd,

                                   PRICE_PER_INTERVAL,

                                   (unsigned long)(get_time_ms() / 1000ULL)
        );

        if (
            payload_len <= 0 ||
            payload_len >= (int)sizeof(payload)
        ) {

            ESP_LOGE(
                NETWORK_TAG,
                "JSON status je prevelik ili neispravan"
            );
        }

        else {

            esp_http_client_set_post_field(
                client,
                payload,
                payload_len
            );

            esp_err_t err =
            esp_http_client_perform(client);

            if (err == ESP_OK) {

                int status_code =
                esp_http_client_get_status_code(client);

                if (
                    status_code >= 200 &&
                    status_code < 300
                ) {

                    ESP_LOGI(
                        NETWORK_TAG,
                        "Status poslat backendu (HTTP %d)",
                             status_code
                    );
                }

                else {

                    ESP_LOGW(
                        NETWORK_TAG,
                        "Backend je vratio HTTP %d",
                        status_code
                    );
                }
            }

            else {

                ESP_LOGW(
                    NETWORK_TAG,
                    "HTTP slanje nije uspelo: %s",
                    esp_err_to_name(err)
                );
            }
        }

        vTaskDelay(
            pdMS_TO_TICKS(PARKING_STATUS_INTERVAL_MS)
        );
    }
}


// =================================================
// VREME
// =================================================

static uint64_t get_time_ms(void)
{
    return (uint64_t)(
        esp_timer_get_time() / 1000ULL
    );
}


// =================================================
// SERVO MOTOR
// =================================================

static void servo_write_angle(int angle)
{
    if (angle < 0) {
        angle = 0;
    }

    if (angle > 180) {
        angle = 180;
    }

    uint32_t pulse_us =
    500 + (1900 * angle) / 180;

    uint32_t max_duty =
    (1U << 14) - 1U;

    uint32_t duty =
    (pulse_us * max_duty) / 20000;

    ESP_ERROR_CHECK(
        ledc_set_duty(
            LEDC_LOW_SPEED_MODE,
            LEDC_CHANNEL_0,
            duty
        )
    );

    ESP_ERROR_CHECK(
        ledc_update_duty(
            LEDC_LOW_SPEED_MODE,
            LEDC_CHANNEL_0
        )
    );
}

static void init_servo(void)
{
    ledc_timer_config_t timer = {

        .speed_mode = LEDC_LOW_SPEED_MODE,

        .duty_resolution = SERVO_RESOLUTION,

        .timer_num = LEDC_TIMER_0,

        .freq_hz = SERVO_FREQUENCY,

        .clk_cfg = LEDC_AUTO_CLK
    };

    ESP_ERROR_CHECK(
        ledc_timer_config(&timer)
    );

    ledc_channel_config_t channel = {

        .gpio_num = SERVO_PIN,

        .speed_mode = LEDC_LOW_SPEED_MODE,

        .channel = LEDC_CHANNEL_0,

        .timer_sel = LEDC_TIMER_0,

        .duty = 0,

        .hpoint = 0
    };

    ESP_ERROR_CHECK(
        ledc_channel_config(&channel)
    );

    servo_angle = GATE_CLOSED_ANGLE;

    servo_target = GATE_CLOSED_ANGLE;

    servo_write_angle(servo_angle);
}

static void update_servo(void)
{
    if (servo_angle == servo_target) {
        return;
    }

    uint64_t now = get_time_ms();

    if (now - last_servo_step < SERVO_STEP_MS) {
        return;
    }

    last_servo_step = now;

    if (servo_target > servo_angle) {

        servo_angle++;
    }

    else {

        servo_angle--;
    }

    servo_write_angle(servo_angle);
}


// =================================================
// BUZZER
// =================================================

static void beep(uint32_t duration_ms)
{
    gpio_set_level(
        BUZZER_PIN,
        BUZZER_ON_LEVEL
    );

    buzzer_off_at =
    get_time_ms() + duration_ms;
}

static void update_buzzer(void)
{
    if (buzzer_off_at == 0) {
        return;
    }

    if (get_time_ms() >= buzzer_off_at) {

        gpio_set_level(
            BUZZER_PIN,
            BUZZER_OFF_LEVEL
        );

        buzzer_off_at = 0;
    }
}


// =================================================
// RAMPA
// =================================================

static void open_gate(bool car_at_gate)
{
    gate_pass_seen = car_at_gate;

    gate_opened_at = get_time_ms();

    if (!gate_open) {

        gate_open = true;

        servo_target = GATE_OPEN_ANGLE;

        beep(400);

        printf("RAMPA: OTVARANJE\n");
    }
}

static void close_gate(void)
{
    gate_open = false;

    servo_target = GATE_CLOSED_ANGLE;

    printf("RAMPA: ZATVARANJE\n");
}

static void update_gate(void)
{
    if (!gate_open) {
        return;
    }

    uint64_t now = get_time_ms();

    if (ir_raw) {
        gate_pass_seen = true;
    }

    bool clear_long_enough =
    (ir_clear_since != 0) &&
    (now - ir_clear_since >= GATE_CLEAR_MS);

    bool passed =
    gate_pass_seen && clear_long_enough;

    bool timed_out =
    (now - gate_opened_at >= GATE_OPEN_TIMEOUT_MS) &&
    clear_long_enough;

    if (passed || timed_out) {
        close_gate();
    }
}


// =================================================
// IR SENZOR
// =================================================

static void read_ir(void)
{
    uint64_t now = get_time_ms();

    ir_raw =
    (gpio_get_level(IR_PIN) == IR_ACTIVE_LEVEL);

    if (ir_raw) {

        if (ir_since == 0) {
            ir_since = now;
        }

        ir_clear_since = 0;

        ir_confirmed =
        (now - ir_since >= IR_CONFIRM_MS);
    }

    else {

        ir_since = 0;

        ir_confirmed = false;

        if (ir_clear_since == 0) {
            ir_clear_since = now;
        }
    }
}


// =================================================
// ULTRAZVUCNI SENZOR
// =================================================

static float read_distance_once(void)
{
    gpio_set_level(TRIG_PIN, 0);

    esp_rom_delay_us(2);

    gpio_set_level(TRIG_PIN, 1);

    esp_rom_delay_us(10);

    gpio_set_level(TRIG_PIN, 0);

    int64_t start = esp_timer_get_time();

    while (gpio_get_level(ECHO_PIN) == 0) {

        if (
            esp_timer_get_time() - start >
            US_TIMEOUT_US
        ) {

            return 999.0;
        }
    }

    int64_t pulse_start =
    esp_timer_get_time();

    while (gpio_get_level(ECHO_PIN) == 1) {

        if (
            esp_timer_get_time() - pulse_start >
            US_TIMEOUT_US
        ) {

            return 999.0;
        }
    }

    int64_t duration =
    esp_timer_get_time() - pulse_start;

    return duration * 0.0343f / 2.0f;
}


// =================================================
// MEDIJANA TRI MERENJA
// =================================================

static float median3(float a, float b, float c)
{
    if (
        (a >= b && a <= c) ||
        (a <= b && a >= c)
    ) {

        return a;
    }

    if (
        (b >= a && b <= c) ||
        (b <= a && b >= c)
    ) {

        return b;
    }

    return c;
}


// =================================================
// CITANJE ULTRAZVUCNOG SENZORA
// =================================================

static void read_ultrasonic(void)
{
    uint64_t now = get_time_ms();

    if (now - last_us_read < US_READ_INTERVAL_MS) {
        return;
    }

    last_us_read = now;

    float a = read_distance_once();

    esp_rom_delay_us(5000);

    float b = read_distance_once();

    esp_rom_delay_us(5000);

    float c = read_distance_once();

    distance_cm = median3(a, b, c);

    if (distance_cm < PARK_DISTANCE_CM) {

        if (near_since == 0) {
            near_since = now;
        }
    }

    else {

        near_since = 0;
    }

    if (distance_cm > LEAVE_DISTANCE_CM) {

        if (far_since == 0) {
            far_since = now;
        }
    }

    else {

        far_since = 0;
    }
}


// =================================================
// PROMENA STANJA
// =================================================

static void change_state(State new_state)
{
    state = new_state;

    state_since = get_time_ms();

    printf(
        "\n>> STANJE: %s\n",
        STATE_NAMES[state]
    );
}


// =================================================
// NAPLATA
// =================================================

static void update_billing(uint64_t now)
{
    int intervals =
    (now - park_start) / BILLING_INTERVAL_MS;

    if (intervals > billed_intervals) {

        billed_intervals = intervals;

        total_cost =
        intervals * PRICE_PER_INTERVAL;

        printf(
            "NAPLATA: %d min -> %d RSD\n",
            intervals,
            total_cost
        );
    }
}


// =================================================
// POCETAK PARKIRANJA
// =================================================

static void start_parking(void)
{
    park_start = get_time_ms();

    billed_intervals = 0;

    total_cost = 0;

    printf("\nAUTO PARKIRAN\n");

    printf("NAPLATA JE POCELA\n");

    change_state(ST_OCCUPIED);
}


// =================================================
// KRAJ PARKIRANJA
// =================================================

static void end_parking(void)
{
    uint64_t seconds =
    (get_time_ms() - park_start) / 1000;

    last_session_sec = (uint32_t)seconds;

    last_session_cost = total_cost;

    printf("\nAUTO NAPUSTIO PARKING\n");

    printf(
        "TRAJANJE: %lu min %lu s\n",
        (unsigned long)(seconds / 60),
           (unsigned long)(seconds % 60)
    );

    printf(
        "ZA NAPLATU: %d RSD\n",
        total_cost
    );

    printf("================================\n");

    open_gate(false);

    change_state(ST_LEAVING);
}


// =================================================
// GLAVNA LOGIKA PARKINGA
// =================================================

static void run_state_machine(void)
{
    uint64_t now = get_time_ms();

    bool car_parked =
    (near_since != 0) &&
    (now - near_since >= PARK_CONFIRM_MS);

    bool car_gone =
    (far_since != 0) &&
    (now - far_since >= LEAVE_CONFIRM_MS);

    switch (state) {

        case ST_FREE:

            if (car_parked) {

                start_parking();
            }

            else if (ir_confirmed) {

                printf("IR: AUTO NA ULAZU\n");

                open_gate(true);

                change_state(ST_ENTERING);
            }

            break;

        case ST_ENTERING:

            if (car_parked) {

                start_parking();
            }

            else if (
                !gate_open &&
                now - state_since >= ENTRY_TIMEOUT_MS
            ) {

                printf("AUTO NIJE PARKIRAO\n");

                change_state(ST_FREE);
            }

            break;

        case ST_OCCUPIED:

            update_billing(now);

            if (car_gone) {

                end_parking();
            }

            break;

        case ST_LEAVING:

            if (!gate_open) {

                change_state(ST_FREE);
            }

            break;
    }
}


// =================================================
// LED INDIKACIJA
// =================================================

static void update_leds(void)
{
    if (state == ST_OCCUPIED) {

        gpio_set_level(LED_RED_PIN, 1);

        gpio_set_level(LED_GREEN_PIN, 0);
    }

    else {

        gpio_set_level(LED_RED_PIN, 0);

        gpio_set_level(LED_GREEN_PIN, 1);
    }
}


// =================================================
// ISPIS STATUSA
// =================================================

static void print_status(void)
{
    static uint64_t last_print = 0;

    uint64_t now = get_time_ms();

    if (now - last_print < 2000) {
        return;
    }

    last_print = now;

    printf(
        "[%s] IR: %s | US: %.1f cm | RAMPA: %s | CENA: %d RSD\n",

        STATE_NAMES[state],

        ir_raw ? "AUTO" : "SLOBODNO",

        distance_cm,

        gate_open ? "OTVORENA" : "ZATVORENA",

        total_cost
    );
}


// =================================================
// GPIO INICIJALIZACIJA
// =================================================

static void init_gpio(void)
{
    uint64_t output_mask =
    (1ULL << TRIG_PIN) |
    (1ULL << LED_RED_PIN) |
    (1ULL << LED_GREEN_PIN) |
    (1ULL << BUZZER_PIN);

    gpio_config_t output_config = {

        .pin_bit_mask = output_mask,

        .mode = GPIO_MODE_OUTPUT,

        .pull_up_en = GPIO_PULLUP_DISABLE,

        .pull_down_en = GPIO_PULLDOWN_DISABLE,

        .intr_type = GPIO_INTR_DISABLE
    };

    ESP_ERROR_CHECK(
        gpio_config(&output_config)
    );

    gpio_config_t ir_config = {

        .pin_bit_mask = (1ULL << IR_PIN),

        .mode = GPIO_MODE_INPUT,

        .pull_up_en = GPIO_PULLUP_DISABLE,

        .pull_down_en = GPIO_PULLDOWN_DISABLE,

        .intr_type = GPIO_INTR_DISABLE
    };

    ESP_ERROR_CHECK(
        gpio_config(&ir_config)
    );

    gpio_config_t echo_config = {

        .pin_bit_mask = (1ULL << ECHO_PIN),

        .mode = GPIO_MODE_INPUT,

        .pull_up_en = GPIO_PULLUP_DISABLE,

        .pull_down_en = GPIO_PULLDOWN_DISABLE,

        .intr_type = GPIO_INTR_DISABLE
    };

    ESP_ERROR_CHECK(
        gpio_config(&echo_config)
    );

    gpio_set_level(TRIG_PIN, 0);

    gpio_set_level(LED_RED_PIN, 0);

    gpio_set_level(LED_GREEN_PIN, 1);

    gpio_set_level(
        BUZZER_PIN,
        BUZZER_OFF_LEVEL
    );
}


// =================================================
// APP MAIN
// =================================================

void app_main(void)
{
    printf("\n");

    printf("====================================\n");

    printf("        SMART PARKING ESP-IDF\n");

    printf("====================================\n");

    init_gpio();

    init_servo();

    change_state(ST_FREE);

    publish_dashboard_snapshot();

    // Wi-Fi i slanje statusa rade u posebnoj FreeRTOS task funkciji.

    wifi_init_station();

    xTaskCreate(
        parking_http_task,
        "parking_http",
        PARKING_HTTP_TASK_STACK,
        NULL,
        5,
        NULL
    );

    printf("\nSISTEM JE SPREMAN!\n");

    while (1) {

        read_ir();

        read_ultrasonic();

        update_gate();

        update_servo();

        update_buzzer();

        run_state_machine();

        update_leds();

        publish_dashboard_snapshot();

        print_status();

        vTaskDelay(
            pdMS_TO_TICKS(10)
        );
    }
}
