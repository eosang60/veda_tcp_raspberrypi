#include "daemonise.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <syslog.h>
#include <unistd.h>

int daemonise(const char *pid_file)
{
    pid_t pid;
    FILE *fp;
    long max_fd;

    syslog(LOG_DAEMON | LOG_INFO, "becoming daemon");

    pid = fork();
    if (pid < 0) {
        syslog(LOG_DAEMON | LOG_ERR, "first fork failed");
        return -1;
    }
    if (pid > 0) {
        exit(EXIT_SUCCESS);
    }

    if (setsid() < 0) {
        syslog(LOG_DAEMON | LOG_ERR, "setsid failed");
        return -1;
    }

    signal(SIGHUP, SIG_IGN);
    signal(SIGCHLD, SIG_IGN);

    pid = fork();
    if (pid < 0) {
        syslog(LOG_DAEMON | LOG_ERR, "second fork failed");
        return -1;
    }
    if (pid > 0) {
        exit(EXIT_SUCCESS);
    }

    umask(0);
    chdir("/");

    max_fd = sysconf(_SC_OPEN_MAX);
    for (long i = 0; i < max_fd; i++) {
        close((int)i);
    }

    if (pid_file != NULL) {
        fp = fopen(pid_file, "w");
        if (fp == NULL) {
            /* PID 파일은 부가 정보일 뿐이라, 못 써도 데몬은 계속 동작하게 한다.
             * (예: /var/run 권한 부족) 죽이지 않고 경고만 남긴다. */
            syslog(LOG_DAEMON | LOG_WARNING, "pid file open failed (continuing): %s", pid_file);
        } else {
            fprintf(fp, "%d\n", getpid());
            fclose(fp);
        }
    }

    return 0;
}
