#include "daemonise.h"
#include "device_manager.h"
#include "network.h"
#include "protocol.h"
#include "status_http.h"

#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <unistd.h>

#define PID_FILE "/tmp/remote-device-server.pid"
#define STATUS_HTTP_PORT 8080

typedef struct {
    int client_fd;
    char client_ip[64];
} session_arg_t;

static volatile sig_atomic_t g_running = 1;
static int g_server_fd = -1;
static int g_daemon_mode = 0;
static device_manager_t g_device_manager;
static pthread_mutex_t g_device_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_log_lock = PTHREAD_MUTEX_INITIALIZER;

static void log_msg(const char *fmt, ...)
{
    va_list ap;
    char buffer[512];

    pthread_mutex_lock(&g_log_lock);
    va_start(ap, fmt);
    vsnprintf(buffer, sizeof(buffer), fmt, ap);
    va_end(ap);

    if (g_daemon_mode) {
        syslog(LOG_DAEMON | LOG_INFO, "%s", buffer);
    } else {
        printf("%s\n", buffer);
        fflush(stdout);
    }
    pthread_mutex_unlock(&g_log_lock);
}

static void handle_signal(int signo)
{
    g_running = 0;
    if (g_server_fd >= 0) {
        close(g_server_fd);
        g_server_fd = -1;
    }
    if (signo == SIGINT || signo == SIGTERM) {
        unlink(PID_FILE);
    }
}

static void setup_signal_handlers(void)
{
    struct sigaction action;

    memset(&action, 0, sizeof(action));
    sigemptyset(&action.sa_mask);

    action.sa_handler = SIG_IGN;
    sigaction(SIGHUP, &action, NULL);
    sigaction(SIGPIPE, &action, NULL);

    action.sa_handler = handle_signal;
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGTERM, &action, NULL);
    sigaction(SIGQUIT, &action, NULL);
}

static void *session_thread(void *arg)
{
    session_arg_t *session = (session_arg_t *)arg;
    char line[CONTROL_LINE_MAX];
    char response[CONTROL_LINE_MAX];
    control_request_t request;

    log_msg("[server] client connected: %s", session->client_ip);
    send_all(session->client_fd, "OK Raspberry Pi device server connected\n",
             strlen("OK Raspberry Pi device server connected\n"));

    while (g_running) {
        int n = recv_line(session->client_fd, line, sizeof(line));
        if (n <= 0) {
            break;
        }

        line[strcspn(line, "\r\n")] = '\0';
        log_msg("[server] command from %s: %s", session->client_ip, line);

        if (protocol_parse(line, &request) != 0) {
            protocol_response(response, sizeof(response), 0, "empty command");
        } else if (strcmp(request.device, "QUIT") == 0 || strcmp(request.device, "EXIT") == 0) {
            protocol_response(response, sizeof(response), 1, "bye");
            send_all(session->client_fd, response, strlen(response));
            send_all(session->client_fd, "\n", 1);
            break;
        } else {
            pthread_mutex_lock(&g_device_lock);
            device_manager_dispatch(&g_device_manager, &request, response, sizeof(response));
            pthread_mutex_unlock(&g_device_lock);
        }

        send_all(session->client_fd, response, strlen(response));
        send_all(session->client_fd, "\n", 1);
    }

    log_msg("[server] client disconnected: %s", session->client_ip);
    close(session->client_fd);
    free(session);
    return NULL;
}

static void accept_loop(void)
{
    while (g_running) {
        int client_fd;
        pthread_t thread;
        session_arg_t *session;

        session = calloc(1, sizeof(*session));
        if (session == NULL) {
            continue;
        }

        client_fd = accept_client(g_server_fd, session->client_ip, sizeof(session->client_ip));
        if (client_fd < 0) {
            free(session);
            if (errno == EINTR) {
                continue;
            }
            if (g_running) {
                log_msg("[server] accept failed: %s", strerror(errno));
            }
            break;
        }

        session->client_fd = client_fd;
        if (pthread_create(&thread, NULL, session_thread, session) != 0) {
            log_msg("[server] pthread_create failed");
            close(client_fd);
            free(session);
            continue;
        }
        pthread_detach(thread);
    }
}

static void usage(const char *program)
{
    fprintf(stderr, "Usage: %s [-d|--daemon] [-p|--port PORT] [--plugin-dir DIR]\n", program);
}

/*
 * 플러그인 기본 경로를 "실행 파일 자기 위치" 기준으로 계산한다.
 * 데몬 모드에서는 chdir("/")로 작업 디렉터리가 바뀌므로 상대경로(./exec/lib)는
 * 못 찾는다. 또 강사가 어느 위치에서 실행하든(cwd가 달라도) 바이너리 옆의 lib을
 * 찾도록, /proc/self/exe 로 실행 파일 절대경로를 얻어 그 디렉터리 + "/lib"로 만든다.
 * 예: <어딘가>/my_server/exec/server  ->  <어딘가>/my_server/exec/lib
 * 실패하면 기존 상대경로로 폴백한다.
 */
static const char *resolve_default_plugin_dir(void)
{
    static char buf[PATH_MAX];
    ssize_t n;
    char *slash;
    size_t len;

    n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) {
        return "./exec/lib";
    }
    buf[n] = '\0';

    slash = strrchr(buf, '/');
    if (slash == NULL) {
        return "./exec/lib";
    }
    *slash = '\0';   /* 실행 파일 이름을 떼어내면 실행 파일이 있는 디렉터리(.../exec) */

    len = strlen(buf);
    if (len + sizeof("/lib") > sizeof(buf)) {
        return "./exec/lib";
    }
    snprintf(buf + len, sizeof(buf) - len, "/lib");
    return buf;
}

int main(int argc, char **argv)
{
    int port = CONTROL_PORT_DEFAULT;
    const char *plugin_dir = NULL;

    for (int i = 1; i < argc; i++) {
        if ((strcmp(argv[i], "-d") == 0 || strcmp(argv[i], "--daemon") == 0)) {
            g_daemon_mode = 1;
        } else if ((strcmp(argv[i], "-p") == 0 || strcmp(argv[i], "--port") == 0) && i + 1 < argc) {
            port = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--plugin-dir") == 0 && i + 1 < argc) {
            plugin_dir = argv[++i];
        } else {
            usage(argv[0]);
            return EXIT_FAILURE;
        }
    }

    /*
     * --plugin-dir를 명시하지 않았으면 실행 파일 위치 기준 절대경로를 쓴다.
     * 데몬 모드(chdir("/")) 전에 계산해야 하므로 여기서 먼저 확정한다.
     */
    if (plugin_dir == NULL) {
        plugin_dir = resolve_default_plugin_dir();
    }

    if (g_daemon_mode) {
        openlog("remote-device-server", LOG_PID | LOG_CONS, LOG_DAEMON);
        if (daemonise(PID_FILE) != 0) {
            return EXIT_FAILURE;
        }
    }

    setup_signal_handlers();

    if (device_manager_load(&g_device_manager, plugin_dir) != 0) {
        log_msg("[server] no device plugin loaded from %s", plugin_dir);
        return EXIT_FAILURE;
    }

    if (status_http_start(STATUS_HTTP_PORT) != 0) {
        log_msg("[server] status page disabled on port %d", STATUS_HTTP_PORT);
    } else {
        log_msg("[server] status page: http://localhost:%d", STATUS_HTTP_PORT);
    }

    g_server_fd = setup_server_socket(port);
    if (g_server_fd < 0) {
        log_msg("[server] listen failed on port %d: %s", port, strerror(errno));
        status_http_stop();
        device_manager_cleanup(&g_device_manager);
        return EXIT_FAILURE;
    }

    log_msg("[server] daemon device server listening on port %d", port);
    accept_loop();

    status_http_stop();
    device_manager_cleanup(&g_device_manager);
    if (g_server_fd >= 0) {
        close(g_server_fd);
    }
    unlink(PID_FILE);
    closelog();
    return EXIT_SUCCESS;
}
