#define _GNU_SOURCE

#include "network.h"
#include "pins.h"
#include "status_http.h"

#include <dlfcn.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#define STATUS_BUF_SIZE 4096

typedef int (*status_int_fn)(void);

static pthread_t status_thread;
static int status_thread_started;
static volatile sig_atomic_t status_running;
static int status_fd = -1;

static int get_status_value(const char *symbol, int default_value)
{
    status_int_fn fn = (status_int_fn)dlsym(RTLD_DEFAULT, symbol);

    if (fn == NULL) {
        return default_value;
    }
    return fn();
}

static const char *brightness_name(int duty)
{
    if (duty >= 100) {
        return "MAX";
    }
    if (duty >= 50) {
        return "MID";
    }
    if (duty > 0) {
        return "MIN";
    }
    return "OFF";
}

static void send_status_page(int client_fd)
{
    char body[STATUS_BUF_SIZE];
    char header[256];
    int led_duty = get_status_value("led_get_current_duty", -1);
    int led_selected = get_status_value("led_get_selected_duty", -1);
    int light_value = get_status_value("light_get_value", -1);
    int light_detected = get_status_value("light_is_detected", -1);
    int light_monitoring = get_status_value("light_is_monitoring", -1);
    int buzzer_playing = get_status_value("buzzer_is_playing", -1);

    snprintf(body, sizeof(body),
             "<!doctype html>\n"
             "<html>\n"
             "<head>\n"
             "<meta charset=\"utf-8\">\n"
             "<title>device status</title>\n"
             "<script>\n"
             "setTimeout(function() { location.reload(); }, 200);\n"
             "</script>\n"
             "</head>\n"
             "<body>\n"
             "<h1>Device Status</h1>\n"
             "<p>현재 상태</p>\n"
             "<table border=\"1\" cellpadding=\"6\" cellspacing=\"0\">\n"
             "<tr><th>device</th><th>status</th><th>value</th></tr>\n"
             "<tr><td>LED</td><td>%s</td><td>duty=%d, brightness=%s(%d)</td></tr>\n"
             "<tr><td>LIGHT</td><td>%s</td><td>value=%d, monitor=%s</td></tr>\n"
             "<tr><td>BUZZER</td><td>%s</td><td>melody %s</td></tr>\n"
             "</table>\n"
             "</body>\n"
             "</html>\n",
             led_duty > 0 ? "ON" : "OFF",
             led_duty, brightness_name(led_selected), led_selected,
             light_detected == 1 ? "LIGHT" : "DARK",
             light_value, light_monitoring == 1 ? "ON" : "OFF",
             buzzer_playing == 1 ? "ON" : "OFF",
             buzzer_playing == 1 ? "playing" : "stopped");

    snprintf(header, sizeof(header),
             "HTTP/1.1 200 OK\r\n"
             "Content-Type: text/html; charset=utf-8\r\n"
             "Cache-Control: no-store\r\n"
             "Content-Length: %zu\r\n"
             "Connection: close\r\n"
             "\r\n",
             strlen(body));

    send_all(client_fd, header, strlen(header));
    send_all(client_fd, body, strlen(body));
}

/*
 * 응답을 보내기 전에 브라우저가 보낸 HTTP 요청을 읽어서 수신버퍼를 비운다.
 * 이걸 안 하면 close() 시 RST가 나가서 브라우저가 ERR_EMPTY_RESPONSE를 띄운다.
 * 단순 status 페이지라 요청 내용은 쓰지 않고 그냥 비우기만 한다.
 */
static void drain_request(int client_fd)
{
    char buf[1024];
    ssize_t n;

    while ((n = recv(client_fd, buf, sizeof(buf), 0)) > 0) {
        /* 요청 헤더 끝(\r\n\r\n)을 만나면 그만 읽는다 */
        if (n >= 4 && memcmp(buf + n - 4, "\r\n\r\n", 4) == 0) {
            break;
        }
        if ((size_t)n < sizeof(buf)) {
            break;
        }
    }
}

/*
 * 한 클라이언트 연결을 처리한다.
 * 1) 수신 타임아웃 설정(요청이 안 와도 멈추지 않게) 2) 요청 비우기
 * 3) 응답 전송 4) 쓰기방향 종료(FIN) 5) 남은 입력 비우기 6) close
 */
static void handle_client(int client_fd)
{
    struct timeval tv;

    tv.tv_sec = 1;
    tv.tv_usec = 0;
    setsockopt(client_fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    drain_request(client_fd);
    send_status_page(client_fd);

    shutdown(client_fd, SHUT_WR);
    drain_request(client_fd);
    close(client_fd);
}

static void *status_worker(void *arg)
{
    (void)arg;

    while (status_running) {
        int client_fd = accept_client(status_fd, NULL, 0);

        if (client_fd < 0) {
            if (status_running) {
                usleep(50000);
            }
            continue;
        }

        handle_client(client_fd);
    }

    return NULL;
}

int status_http_start(int port)
{
    status_fd = setup_server_socket(port);
    if (status_fd < 0) {
        return -1;
    }

    status_running = 1;
    if (pthread_create(&status_thread, NULL, status_worker, NULL) != 0) {
        close(status_fd);
        status_fd = -1;
        status_running = 0;
        return -1;
    }

    status_thread_started = 1;
    return 0;
}

void status_http_stop(void)
{
    status_running = 0;

    if (status_fd >= 0) {
        shutdown(status_fd, SHUT_RDWR);
        close(status_fd);
        status_fd = -1;
    }

    if (status_thread_started) {
        pthread_join(status_thread, NULL);
        status_thread_started = 0;
    }
}
