#include "network.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int setup_server_socket(int port)
{
    int fd;
    int on = 1;
    struct sockaddr_in addr;

    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        return -1;
    }

    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));

    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((uint16_t)port);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return -1;
    }

    if (listen(fd, 8) != 0) {
        close(fd);
        return -1;
    }

    return fd;
}

int accept_client(int server_fd, char *ip_out, size_t ip_out_size)
{
    struct sockaddr_in client_addr;
    socklen_t client_len = sizeof(client_addr);
    int fd;

    fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_len);
    if (fd < 0) {
        return -1;
    }

    if (ip_out != NULL && ip_out_size > 0) {
        snprintf(ip_out, ip_out_size, "%s", inet_ntoa(client_addr.sin_addr));
    }

    return fd;
}

int send_all(int fd, const char *data, size_t len)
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

int recv_line(int fd, char *buf, size_t buf_size)
{
    size_t used = 0;
    char ch;
    ssize_t n;

    if (buf_size == 0) {
        return -1;
    }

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
