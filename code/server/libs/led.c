#include "device_plugin.h"
#include "pins.h"

#include <softPwm.h>
#include <string.h>
#include <wiringPi.h>

#define PWM_RANGE 100

static int current_duty;
int led_selected_duty = 100;

static int physical_pwm_value(int logical_duty)
{
#if LED_ACTIVE_LOW
    return PWM_RANGE - logical_duty;
#else
    return logical_duty;
#endif
}

static int clamp_duty(int duty)
{
    if (duty < 0) {
        return 0;
    }
    if (duty > PWM_RANGE) {
        return PWM_RANGE;
    }

    return duty;
}

static int set_output_brightness(int duty)
{
    duty = clamp_duty(duty);

    current_duty = duty;
    softPwmWrite(PIN_LED_BCM, physical_pwm_value(duty));
    return 0;
}

static int set_selected_brightness(int duty)
{
    led_selected_duty = clamp_duty(duty);
    return set_output_brightness(led_selected_duty);
}

static int led_init(void)
{
    if (wiringPiSetupGpio() < 0) {
        return -1;
    }

    pinMode(PIN_LED_BCM, OUTPUT);
    current_duty = 0;
    led_selected_duty = 100;
    return softPwmCreate(PIN_LED_BCM, physical_pwm_value(0), PWM_RANGE);
}

int led_get_current_duty(void)
{
    return current_duty;
}

int led_get_selected_duty(void)
{
    return led_selected_duty;
}

static int parse_brightness(const char *value)
{
    if (strcmp(value, "MAX") == 0 || strcmp(value, "3") == 0) {
        return 100;
    }
    if (strcmp(value, "MID") == 0 || strcmp(value, "MEDIUM") == 0 || strcmp(value, "2") == 0) {
        return 50;
    }
    if (strcmp(value, "MIN") == 0 || strcmp(value, "1") == 0) {
        return 15;
    }
    if (strcmp(value, "OFF") == 0 || strcmp(value, "0") == 0) {
        return 0;
    }
    return -1;
}

static int led_handle(const control_request_t *request, char *response, size_t response_size)
{
    int duty;

    if (strcmp(request->device, "LED") != 0) {
        return 0;
    }

    if (strcmp(request->action, "ON") == 0) {
        led_selected_duty = 100;
        set_output_brightness(led_selected_duty);
        protocol_response(response, response_size, 1, "LED ON duty=%d active-low=%d",
                          led_selected_duty, LED_ACTIVE_LOW);
        return 1;
    }

    if (strcmp(request->action, "OFF") == 0) {
        set_output_brightness(0);
        protocol_response(response, response_size, 1, "LED OFF");
        return 1;
    }

    if (strcmp(request->action, "BRIGHT") == 0 || strcmp(request->action, "BRIGHTNESS") == 0) {
        duty = parse_brightness(request->value);
        if (duty < 0) {
            protocol_response(response, response_size, 0, "LED brightness must be MAX/MID/MIN");
            return 1;
        }
        set_selected_brightness(duty);
        protocol_response(response, response_size, 1, "LED brightness duty=%d", led_selected_duty);
        return 1;
    }

    if (strcmp(request->action, "STATUS") == 0) {
        protocol_response(response, response_size, 1, "LED duty=%d selected=%d",
                          current_duty, led_selected_duty);
        return 1;
    }

    protocol_response(response, response_size, 0, "unknown LED action");
    return 1;
}

static void led_cleanup(void)
{
    set_output_brightness(0);
}

static const device_plugin_t plugin = {
    .name = "LED",
    .init = led_init,
    .handle = led_handle,
    .cleanup = led_cleanup
};

const device_plugin_t *device_plugin_entry(void)
{
    return &plugin;
}
