#include "protocol.h"

#include <errno.h>
#include <netdb.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static volatile sig_atomic_t g_running = 1;

static void handle_int(int signo)
{
    (void)signo;
    g_running = 0;
}

static void ignore_signal(int signo)
{
    (void)signo;
}

static void setup_signal_handlers(void)
{
    signal(SIGINT, handle_int);
    signal(SIGTERM, ignore_signal);
    signal(SIGHUP, ignore_signal);
    signal(SIGQUIT, ignore_signal);
    signal(SIGPIPE, SIG_IGN);
}

static int connect_server(const char *host, const char *port)
{
    struct addrinfo hints;
    struct addrinfo *result = NULL;
    struct addrinfo *rp;
    int fd = -1;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    if (getaddrinfo(host, port, &hints, &result) != 0) {
        return -1;
    }

    for (rp = result; rp != NULL; rp = rp->ai_next) {
        fd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (fd < 0) {
            continue;
        }

        if (connect(fd, rp->ai_addr, rp->ai_addrlen) == 0) {
            break;
        }

        close(fd);
        fd = -1;
    }

    freeaddrinfo(result);
    return fd;
}

static int send_all(int fd, const char *data, size_t len)
{
    size_t sent = 0;
    ssize_t n;

    while (sent < len) {
        n = send(fd, data + sent, len - sent, 0);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        sent += (size_t)n;
    }

    return 0;
}

static int recv_line(int fd, char *buf, size_t buf_size)
{
    size_t used = 0;
    char ch;
    ssize_t n;

    while (used + 1 < buf_size) {
        n = recv(fd, &ch, 1, 0);
        if (n == 0) {
            return 0;
        }
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }

        buf[used++] = ch;
        if (ch == '\n') {
            break;
        }
    }

    buf[used] = '\0';
    return (int)used;
}

static int request_server(int fd, const char *command)
{
    char line[CONTROL_LINE_MAX];
    char response[CONTROL_LINE_MAX];

    snprintf(line, sizeof(line), "%s\n", command);
    if (send_all(fd, line, strlen(line)) != 0) {
        perror("send");
        return -1;
    }

    if (recv_line(fd, response, sizeof(response)) <= 0) {
        fprintf(stderr, "server disconnected\n");
        return -1;
    }

    printf("%s", response);
    return 0;
}

static void print_menu(void)
{
    printf("\n[ Device Control Menu ]\n");
    printf("1. LED ON\n");
    printf("2. LED OFF\n");
    printf("3. Set Brightness\n");
    printf("4. BUZZER ON (play melody)\n");
    printf("5. BUZZER OFF (stop)\n");
    printf("6. SENSOR ON (감시 시작)\n");
    printf("7. SENSOR OFF (감시 종료)\n");
    printf("8. SEGMENT DISPLAY (숫자 표시 후 카운트다운)\n");
    printf("9. SEGMENT STOP (카운트다운 중단)\n");
    printf("10. LIGHT READ\n");
    printf("0. Exit\n");
}

static void menu_loop(int fd)
{
    char input[CONTROL_LINE_MAX];
    char command[CONTROL_LINE_MAX];
    int choice;
    int digit;

    while (g_running) {
        print_menu();
        printf("Select: ");
        fflush(stdout);

        if (fgets(input, sizeof(input), stdin) == NULL) {
            break;
        }

        choice = atoi(input);
        switch (choice) {
        case 1:
            request_server(fd, "LED ON");
            break;
        case 2:
            request_server(fd, "LED OFF");
            break;
        case 3:
            printf("Brightness (MAX/MID/MIN): ");
            fflush(stdout);
            if (fgets(input, sizeof(input), stdin) != NULL) {
                input[strcspn(input, "\r\n")] = '\0';
                snprintf(command, sizeof(command), "LED BRIGHT %s", input);
                request_server(fd, command);
            }
            break;
        case 4:
            request_server(fd, "BUZZER ON");
            break;
        case 5:
            request_server(fd, "BUZZER OFF");
            break;
        case 6:
            request_server(fd, "SENSOR ON");
            break;
        case 7:
            request_server(fd, "SENSOR OFF");
            break;
        case 8:
            printf("Digit (0-9): ");
            fflush(stdout);
            if (fgets(input, sizeof(input), stdin) != NULL) {
                digit = atoi(input);
                if (digit < 0 || digit > 9) {
                    printf("digit must be 0-9\n");
                } else {
                    snprintf(command, sizeof(command), "SEG START %d", digit);
                    request_server(fd, command);
                }
            }
            break;
        case 9:
            request_server(fd, "SEG STOP");
            break;
        case 10:
            request_server(fd, "LIGHT READ");
            break;
        case 0:
            request_server(fd, "QUIT");
            g_running = 0;
            break;
        default:
            printf("unknown menu number\n");
            break;
        }
    }
}

static void usage(const char *program)
{
    fprintf(stderr, "Usage: %s <server-ip> [port]\n", program);
}

int main(int argc, char **argv)
{
    const char *host;
    const char *port = "9090";
    int fd;
    char greeting[CONTROL_LINE_MAX];

    if (argc < 2 || argc > 3) {
        usage(argv[0]);
        return EXIT_FAILURE;
    }

    host = argv[1];
    if (argc == 3) {
        port = argv[2];
    }

    setup_signal_handlers();

    fd = connect_server(host, port);
    if (fd < 0) {
        perror("connect");
        return EXIT_FAILURE;
    }

    if (recv_line(fd, greeting, sizeof(greeting)) > 0) {
        printf("%s", greeting);
    }

    menu_loop(fd);
    close(fd);
    return EXIT_SUCCESS;
}
