#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "driver/gpio.h"
#include "driver/ledc.h"

#include "esp_timer.h"
#include "esp_rom_sys.h"
#include "esp_err.h"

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

// Servo PWM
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
// VREME
// =================================================

static uint64_t get_time_ms(void)
{
    return (uint64_t)(esp_timer_get_time() / 1000ULL);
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

    // Impuls od 500 do 2400 mikrosekundi

    uint32_t pulse_us = 500 + (1900 * angle) / 180;

    uint32_t max_duty = (1U << 14) - 1U;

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

    ESP_ERROR_CHECK(ledc_timer_config(&timer));

    ledc_channel_config_t channel = {
        .gpio_num = SERVO_PIN,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
        .hpoint = 0
    };

    ESP_ERROR_CHECK(ledc_channel_config(&channel));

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
    } else {
        servo_angle--;
    }

    servo_write_angle(servo_angle);
}

// =================================================
// BUZZER
// =================================================

static void beep(uint32_t duration_ms)
{
    gpio_set_level(BUZZER_PIN, BUZZER_ON_LEVEL);

    buzzer_off_at = get_time_ms() + duration_ms;
}

static void update_buzzer(void)
{
    if (buzzer_off_at == 0) {
        return;
    }

    if (get_time_ms() >= buzzer_off_at) {

        gpio_set_level(BUZZER_PIN, BUZZER_OFF_LEVEL);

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

    } else {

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

    // Cekamo ECHO HIGH

    while (gpio_get_level(ECHO_PIN) == 0) {

        if (esp_timer_get_time() - start > US_TIMEOUT_US) {
            return 999.0;
        }
    }

    int64_t pulse_start = esp_timer_get_time();

    // Merimo trajanje ECHO impulsa

    while (gpio_get_level(ECHO_PIN) == 1) {

        if (esp_timer_get_time() - pulse_start > US_TIMEOUT_US) {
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
    if ((a >= b && a <= c) ||
        (a <= b && a >= c)) {
        return a;
    }

    if ((b >= a && b <= c) ||
        (b <= a && b >= c)) {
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

    } else {

        near_since = 0;
    }

    if (distance_cm > LEAVE_DISTANCE_CM) {

        if (far_since == 0) {
            far_since = now;
        }

    } else {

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

    printf("\n>> STANJE: %s\n", STATE_NAMES[state]);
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

            } else if (ir_confirmed) {

                printf("IR: AUTO NA ULAZU\n");

                open_gate(true);

                change_state(ST_ENTERING);
            }

            break;

        case ST_ENTERING:

            if (car_parked) {

                start_parking();

            } else if (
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

    } else {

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
    // IZLAZNI PINOVI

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

    ESP_ERROR_CHECK(gpio_config(&output_config));

    // IR ULAZ

    gpio_config_t ir_config = {
        .pin_bit_mask = (1ULL << IR_PIN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };

    ESP_ERROR_CHECK(gpio_config(&ir_config));

    // ECHO ULAZ

    gpio_config_t echo_config = {
        .pin_bit_mask = (1ULL << ECHO_PIN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };

    ESP_ERROR_CHECK(gpio_config(&echo_config));

    gpio_set_level(TRIG_PIN, 0);

    gpio_set_level(LED_RED_PIN, 0);

    gpio_set_level(LED_GREEN_PIN, 1);

    gpio_set_level(BUZZER_PIN, BUZZER_OFF_LEVEL);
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

    printf("\nSISTEM JE SPREMAN!\n");

    while (1) {

        read_ir();

        read_ultrasonic();

        update_gate();

        update_servo();

        update_buzzer();

        run_state_machine();

        update_leds();

        print_status();

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
