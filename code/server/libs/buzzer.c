#include "device_plugin.h"
#include "pins.h"

#include <pthread.h>
#include <string.h>
#include <unistd.h>
#include <wiringPi.h>

#define MELODY_PLAY_MS 6000

static pthread_t buzzer_thread;
static pthread_mutex_t buzzer_lock = PTHREAD_MUTEX_INITIALIZER;
static int buzzer_running;
static int buzzer_playing;

typedef struct {
    int half_period_us;
    int duration_ms;
} melody_note_t;

/*
 * Beethoven - Ode to Joy (환희의 송가) 첫 부분.
 * half_period_us는 부저를 HIGH/LOW로 뒤집는 반주기 시간이다.
 * 예: E4(약 330Hz)는 한 주기 약 3030us -> 반주기 약 1515us.
 */
static const melody_note_t melody[] = {
    {1515, 350}, {1515, 350}, {1433, 350}, {1276, 350},
    {1276, 350}, {1433, 350}, {1515, 350}, {1701, 350},
    {1908, 350}, {1908, 350}, {1701, 350}, {1515, 350},
    {1515, 525}, {1701, 175}, {1701, 700},

    {1515, 350}, {1515, 350}, {1433, 350}, {1276, 350},
    {1276, 350}, {1433, 350}, {1515, 350}, {1701, 350},
    {1908, 350}, {1908, 350}, {1701, 350}, {1515, 350},
    {1701, 525}, {1908, 175}, {1908, 700}
};

static void read_buzzer_state(int *running, int *playing)
{
    pthread_mutex_lock(&buzzer_lock);
    *running = buzzer_running;
    *playing = buzzer_playing;
    pthread_mutex_unlock(&buzzer_lock);
}

static int play_note(const melody_note_t *note)
{
    int elapsed_us = 0;
    int level = 0;
    int running;
    int playing;
    int duration_us = note->duration_ms * 1000;

    while (elapsed_us < duration_us) {
        read_buzzer_state(&running, &playing);
        if (!running || !playing) {
            digitalWrite(PIN_BUZZER_BCM, LOW);
            return running;
        }

        digitalWrite(PIN_BUZZER_BCM, level ? HIGH : LOW);
        level = !level;
        delayMicroseconds(note->half_period_us);
        elapsed_us += note->half_period_us;
    }

    digitalWrite(PIN_BUZZER_BCM, LOW);
    usleep(30000);
    return 1;
}

static void *buzzer_worker(void *arg)
{
    size_t note = 0;
    int played_ms = 0;
    (void)arg;

    while (1) {
        int running;
        int playing;

        read_buzzer_state(&running, &playing);

        if (!running) {
            break;
        }

        if (!playing) {
            note = 0;
            played_ms = 0;
            digitalWrite(PIN_BUZZER_BCM, LOW);
            usleep(50000);
            continue;
        }

        if (!play_note(&melody[note])) {
            break;
        }

        read_buzzer_state(&running, &playing);
        if (!running) {
            break;
        }
        if (!playing) {
            continue;
        }

        played_ms += melody[note].duration_ms + 30;
        note = (note + 1) % (sizeof(melody) / sizeof(melody[0]));

        if (played_ms >= MELODY_PLAY_MS) {
            pthread_mutex_lock(&buzzer_lock);
            buzzer_playing = 0;
            pthread_mutex_unlock(&buzzer_lock);
            note = 0;
            played_ms = 0;
            digitalWrite(PIN_BUZZER_BCM, LOW);
        }
    }

    digitalWrite(PIN_BUZZER_BCM, LOW);
    return NULL;
}

static int buzzer_init(void)
{
    if (wiringPiSetupGpio() < 0) {
        return -1;
    }

    pinMode(PIN_BUZZER_BCM, OUTPUT);
    digitalWrite(PIN_BUZZER_BCM, LOW);
    buzzer_running = 1;
    buzzer_playing = 0;

    if (pthread_create(&buzzer_thread, NULL, buzzer_worker, NULL) != 0) {
        buzzer_running = 0;
        return -1;
    }

    return 0;
}

void buzzer_start_melody(void)
{
    pthread_mutex_lock(&buzzer_lock);
    buzzer_playing = 1;
    pthread_mutex_unlock(&buzzer_lock);
}

void buzzer_stop_melody(void)
{
    pthread_mutex_lock(&buzzer_lock);
    buzzer_playing = 0;
    pthread_mutex_unlock(&buzzer_lock);
    digitalWrite(PIN_BUZZER_BCM, LOW);
}

int buzzer_is_playing(void)
{
    int playing;

    pthread_mutex_lock(&buzzer_lock);
    playing = buzzer_playing;
    pthread_mutex_unlock(&buzzer_lock);
    return playing;
}

static int buzzer_handle(const control_request_t *request, char *response, size_t response_size)
{
    if (strcmp(request->device, "BUZZER") != 0 && strcmp(request->device, "BUZ") != 0) {
        return 0;
    }

    if (strcmp(request->action, "ON") == 0) {
        buzzer_start_melody();
        protocol_response(response, response_size, 1, "BUZZER melody ON");
        return 1;
    }

    if (strcmp(request->action, "OFF") == 0) {
        buzzer_stop_melody();
        protocol_response(response, response_size, 1, "BUZZER OFF");
        return 1;
    }

    protocol_response(response, response_size, 0, "unknown BUZZER action");
    return 1;
}

static void buzzer_cleanup(void)
{
    pthread_mutex_lock(&buzzer_lock);
    buzzer_running = 0;
    buzzer_playing = 0;
    pthread_mutex_unlock(&buzzer_lock);

    pthread_join(buzzer_thread, NULL);
    digitalWrite(PIN_BUZZER_BCM, LOW);
}

static const device_plugin_t plugin = {
    .name = "BUZZER",
    .init = buzzer_init,
    .handle = buzzer_handle,
    .cleanup = buzzer_cleanup
};

const device_plugin_t *device_plugin_entry(void)
{
    return &plugin;
}
