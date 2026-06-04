#include "protocol.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static void upper_copy(char *dst, size_t dst_size, const char *src)
{
    size_t i;

    if (dst_size == 0) {
        return;
    }

    for (i = 0; i + 1 < dst_size && src[i] != '\0'; i++) {
        dst[i] = (char)toupper((unsigned char)src[i]);
    }
    dst[i] = '\0';
}

int protocol_parse(const char *line, control_request_t *request)
{
    char buffer[CONTROL_LINE_MAX];
    char *saveptr = NULL;
    char *device;
    char *action;
    char *value;

    if (line == NULL || request == NULL) {
        return -1;
    }

    memset(request, 0, sizeof(*request));
    snprintf(buffer, sizeof(buffer), "%s", line);

    device = strtok_r(buffer, " \t\r\n", &saveptr);
    action = strtok_r(NULL, " \t\r\n", &saveptr);
    value = strtok_r(NULL, " \t\r\n", &saveptr);

    if (device == NULL) {
        return -1;
    }

    upper_copy(request->device, sizeof(request->device), device);
    if (action != NULL) {
        upper_copy(request->action, sizeof(request->action), action);
    }
    if (value != NULL) {
        upper_copy(request->value, sizeof(request->value), value);
    }

    return 0;
}

int protocol_response(char *out, size_t out_size, int ok, const char *fmt, ...)
{
    va_list ap;
    int prefix_len;

    if (out == NULL || out_size == 0) {
        return -1;
    }

    prefix_len = snprintf(out, out_size, "%s ", ok ? "OK" : "ERR");
    if (prefix_len < 0 || (size_t)prefix_len >= out_size) {
        return -1;
    }

    va_start(ap, fmt);
    vsnprintf(out + prefix_len, out_size - (size_t)prefix_len, fmt, ap);
    va_end(ap);

    return (int)strlen(out);
}

const char *protocol_help(void)
{
    return "LED ON|OFF|BRIGHT MAX|MID|MIN, BUZZER ON|OFF, SENSOR ON|OFF, "
           "LIGHT READ, SEG DISPLAY 0-9|START 0-9|STOP|CLEAR, EXIT";
}
