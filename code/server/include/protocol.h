#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stddef.h>

#define CONTROL_PORT_DEFAULT 9090
#define CONTROL_LINE_MAX 256
#define CONTROL_TOKEN_MAX 32

typedef struct {
    char device[CONTROL_TOKEN_MAX];
    char action[CONTROL_TOKEN_MAX];
    char value[CONTROL_TOKEN_MAX];
} control_request_t;

int protocol_parse(const char *line, control_request_t *request);
int protocol_response(char *out, size_t out_size, int ok, const char *fmt, ...);
const char *protocol_help(void);

#endif
