#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/time.h>

static int send_ipc(const char *cmd) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, "/tmp/hypr-notification-center.sock", sizeof(addr.sun_path) - 1);

    struct timeval tv = {0, 150000};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) == 0) {
        char buf[64];
        size_t len = strlen(cmd);
        if (write(fd, cmd, len) == (ssize_t)len && write(fd, "\n", 1) == 1) {
            (void)read(fd, buf, sizeof(buf));
            close(fd);
            return 0;
        }
    }
    close(fd);
    return -1;
}

int main(int argc, char **argv) {
    const char *cmd = (argc > 1 && argv[1][0]) ? argv[1] : "toggle";
    if (send_ipc(cmd) == 0) return 0;

    const char *home = getenv("HOME");
    if (home && *home) {
        char dpath[512];
        snprintf(dpath, sizeof(dpath), "%s/.local/bin/notification-center-daemon", home);
        if (fork() == 0) {
            setsid();
            execl(dpath, "notification-center-daemon", (char *)NULL);
            _exit(127);
        }
        usleep(350000);
        if (send_ipc(cmd) == 0) return 0;
    }
    return 1;
}
