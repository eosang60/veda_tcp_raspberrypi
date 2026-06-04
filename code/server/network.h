#ifndef NETWORK_H
#define NETWORK_H

#include <stddef.h>

int setup_server_socket(int port);
int accept_client(int server_fd, char *ip_out, size_t ip_out_size);
int send_all(int fd, const char *data, size_t len);
int recv_line(int fd, char *buf, size_t buf_size);

#endif
