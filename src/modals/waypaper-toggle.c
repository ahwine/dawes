#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>

static int send_sock_cmd(const char *cmd) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, "/tmp/hypr-waypaper.sock", sizeof(addr.sun_path) - 1);

    struct timeval tv;
    tv.tv_sec = 0;
    tv.tv_usec = 150000;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    if (connect(fd, (struct sockaddr*)&addr, sizeof(addr)) == 0) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%s\n", cmd);
        (void)write(fd, buf, strlen(buf));
        close(fd);
        return 0;
    }
    close(fd);
    return -1;
}

static void run_systemctl_user(const char *arg1, const char *arg2) {
    pid_t pid = fork();
    if (pid == 0) {
        int devnull = 1;
        (void)devnull;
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
    const char *cmd = (argc > 1) ? argv[1] : "toggle";
    if (send_sock_cmd(cmd) == 0) {
        return 0;
    }
    if (strcmp(cmd, "hide") == 0 || strcmp(cmd, "close") == 0 || strcmp(cmd, "reload-theme") == 0) {
        return 0;
    }

    // Daemon not ready or previously hit start-limit: reset-failed & start, then wait up to 2s
    run_systemctl_user("reset-failed", "waypaper-daemon.service");
    run_systemctl_user("start", "waypaper-daemon.service");

    for (int i = 0; i < 80; i++) {
        usleep(25000);
        if (send_sock_cmd("show") == 0) {
            return 0;
        }
    }
    return 1;
}
