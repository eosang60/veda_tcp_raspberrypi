#include "device_plugin.h"
#include "pins.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wiringPi.h>

static const int bcd_pins[4] = {
    PIN_SEG_A_BCM,
    PIN_SEG_B_BCM,
    PIN_SEG_C_BCM,
    PIN_SEG_D_BCM
};

static pthread_t countdown_thread;
static pthread_mutex_t countdown_lock = PTHREAD_MUTEX_INITIALIZER;
static int countdown_thread_started;
static int countdown_active;
static int countdown_stop;

extern void buzzer_start_melody(void);
extern void buzzer_stop_melody(void);

static int set_digit(int digit)
{
    if (digit < 0 || digit > 9) {
        return -1;
    }

    for (int i = 0; i < 4; i++) {
        digitalWrite(bcd_pins[i], (digit >> i) & 1 ? HIGH : LOW);
    }

    return 0;
}

static void clear_digit(void)
{
    for (int i = 0; i < 4; i++) {
        digitalWrite(bcd_pins[i], LOW);
    }
}

static int parse_digit(const char *value)
{
    if (value == NULL || value[0] < '0' || value[0] > '9' || value[1] != '\0') {
        return -1;
    }
    return value[0] - '0';
}

static void start_finish_melody(void)
{
    buzzer_start_melody();
}

static void *countdown_worker(void *arg)
{
    int start = *(int *)arg;
    free(arg);

    for (int digit = start; digit >= 0; digit--) {
        int stop;

        pthread_mutex_lock(&countdown_lock);
        stop = countdown_stop;
        pthread_mutex_unlock(&countdown_lock);

        if (stop) {
            break;
        }

        set_digit(digit);
        sleep(1);

        if (digit == 0) {
            start_finish_melody();
        }
    }

    pthread_mutex_lock(&countdown_lock);
    countdown_active = 0;
    countdown_stop = 0;
    pthread_mutex_unlock(&countdown_lock);
    return NULL;
}

static int start_countdown(int digit)
{
    int *arg;
    int should_join;

    buzzer_stop_melody();

    pthread_mutex_lock(&countdown_lock);
    should_join = countdown_thread_started;
    if (should_join) {
        countdown_stop = 1;
    }
    pthread_mutex_unlock(&countdown_lock);

    if (should_join) {
        pthread_join(countdown_thread, NULL);
        pthread_mutex_lock(&countdown_lock);
        countdown_thread_started = 0;
        pthread_mutex_unlock(&countdown_lock);
    }

    arg = malloc(sizeof(*arg));
    if (arg == NULL) {
        return -1;
    }
    *arg = digit;

    pthread_mutex_lock(&countdown_lock);
    countdown_stop = 0;
    countdown_thread_started = 1;
    countdown_active = 1;
    pthread_mutex_unlock(&countdown_lock);

    if (pthread_create(&countdown_thread, NULL, countdown_worker, arg) != 0) {
        free(arg);
        pthread_mutex_lock(&countdown_lock);
        countdown_thread_started = 0;
        countdown_active = 0;
        pthread_mutex_unlock(&countdown_lock);
        return -1;
    }

    return 0;
}

static int sevenseg_init(void)
{
    if (wiringPiSetupGpio() < 0) {
        return -1;
    }

    for (int i = 0; i < 4; i++) {
        pinMode(bcd_pins[i], OUTPUT);
    }
    pinMode(PIN_BUZZER_BCM, OUTPUT);
    digitalWrite(PIN_BUZZER_BCM, LOW);
    clear_digit();
    return 0;
}

static int sevenseg_handle(const control_request_t *request, char *response, size_t response_size)
{
    int digit;

    if (strcmp(request->device, "SEG") != 0 && strcmp(request->device, "SEGMENT") != 0) {
        return 0;
    }

    if (strcmp(request->action, "DISPLAY") == 0 || strcmp(request->action, "SHOW") == 0) {
        digit = parse_digit(request->value);
        if (digit < 0) {
            protocol_response(response, response_size, 0, "SEG DISPLAY needs digit 0-9");
            return 1;
        }
        set_digit(digit);
        protocol_response(response, response_size, 1, "SEG display %d via 74LS47", digit);
        return 1;
    }

    if (strcmp(request->action, "START") == 0 || strcmp(request->action, "COUNT") == 0) {
        digit = parse_digit(request->value);
        if (digit < 0) {
            protocol_response(response, response_size, 0, "SEG START needs digit 0-9");
            return 1;
        }
        protocol_response(response, response_size, start_countdown(digit) == 0,
                          "SEG countdown start=%d", digit);
        return 1;
    }

    if (strcmp(request->action, "STOP") == 0) {
        int active;
        pthread_mutex_lock(&countdown_lock);
        active = countdown_active;
        countdown_stop = 1;
        pthread_mutex_unlock(&countdown_lock);
        protocol_response(response, response_size, 1, "SEG countdown stop requested active=%d", active);
        return 1;
    }

    if (strcmp(request->action, "CLEAR") == 0 || strcmp(request->action, "OFF") == 0) {
        clear_digit();
        protocol_response(response, response_size, 1, "SEG clear");
        return 1;
    }

    protocol_response(response, response_size, 0, "unknown SEG action");
    return 1;
}

static void sevenseg_cleanup(void)
{
    int should_join;

    pthread_mutex_lock(&countdown_lock);
    should_join = countdown_thread_started;
    countdown_stop = 1;
    pthread_mutex_unlock(&countdown_lock);

    if (should_join) {
        pthread_join(countdown_thread, NULL);
        pthread_mutex_lock(&countdown_lock);
        countdown_thread_started = 0;
        countdown_active = 0;
        pthread_mutex_unlock(&countdown_lock);
    }

    clear_digit();
}

static const device_plugin_t plugin = {
    .name = "SEVENSEG",
    .init = sevenseg_init,
    .handle = sevenseg_handle,
    .cleanup = sevenseg_cleanup
};

const device_plugin_t *device_plugin_entry(void)
{
    return &plugin;
}
