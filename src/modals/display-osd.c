#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>

static int send_ipc(const char *cmd) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, "/tmp/hypr-display-osd.sock", sizeof(addr.sun_path) - 1);

    struct timeval tv;
    tv.tv_sec = 2;
    tv.tv_usec = 0;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    if (connect(fd, (struct sockaddr*)&addr, sizeof(addr)) == 0) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%s\n", cmd);
        if (write(fd, buf, strlen(buf)) < 0) {
            close(fd);
            return -1;
        }
        if (strncmp(cmd, "apply:", 6) == 0 || strcmp(cmd, "is_visible") == 0 || strcmp(cmd, "status") == 0) {
            char rbuf[512] = {0};
            ssize_t n = read(fd, rbuf, sizeof(rbuf) - 1);
            if (n > 0) {
                fwrite(rbuf, 1, (size_t)n, stdout);
            }
        }
        close(fd);
        return 0;
    }
    close(fd);
    return -1;
}

static void run_systemctl_user(const char *arg1, const char *arg2) {
    pid_t pid = fork();
    if (pid == 0) {
        freopen("/dev/null", "w", stdout);
        freopen("/dev/null", "w", stderr);
        execlp("systemctl", "systemctl", "--user", arg1, arg2, NULL);
        _exit(127);
    } else if (pid > 0) {
        int st = 0;
        waitpid(pid, &st, 0);
    }
}

int main(int argc, char **argv) {
    const char *cmd = (argc > 1) ? argv[1] : "cycle-or-show";
    if (send_ipc(cmd) == 0) {
        return 0;
    }
    if (strcmp(cmd, "hide") == 0 || strcmp(cmd, "close") == 0 || strcmp(cmd, "reload-theme") == 0) {
        return 0;
    }

    run_systemctl_user("reset-failed", "display-osd.service");
    run_systemctl_user("start", "display-osd.service");

    for (int i = 0; i < 60; i++) {
        usleep(25000);
        if (send_ipc(cmd) == 0) {
            return 0;
        }
    }

    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        const char *home = getenv("HOME");
        char dpath[512];
        snprintf(dpath, sizeof(dpath), "%s/.local/bin/display-osd-daemon", (home && *home) ? home : "");
        execl("/usr/bin/python3", "python3", dpath, NULL);
        _exit(1);
    }
    for (int i = 0; i < 30; i++) {
        usleep(50000);
        if (send_ipc(cmd) == 0) {
            return 0;
        }
    }
    return 1;
}
