#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <fcntl.h>

static void send_hide(const char *path) {
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0);
    if (fd < 0) return;

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1);

    if (connect(fd, (struct sockaddr*)&addr, sizeof(addr)) == 0) {
        (void)write(fd, "hide\n", 5);
    }
    close(fd);
}

int main(int argc, char **argv) {
    if (argc == 1 || (argc > 1 && (
        strcmp(argv[1], "toggle") == 0 ||
        strcmp(argv[1], "show") == 0 ||
        strcmp(argv[1], "switch") == 0 ||
        strcmp(argv[1], "switch-prev") == 0 ||
        strcmp(argv[1], "overview") == 0 ||
        strcmp(argv[1], "settings") == 0
    ))) {
        send_hide("/tmp/hypr-control-center.sock");
        send_hide("/tmp/hypr-power-menu.sock");
        send_hide("/tmp/hypr-notification-center.sock");
        send_hide("/tmp/hypr-waypaper.sock");
        send_hide("/tmp/hypr-emoji-picker.sock");
        send_hide("/tmp/hypr-display-osd.sock");
        send_hide("/tmp/hypr-media-player.sock");
    }

    execv("/usr/bin/zunder", argv);
    perror("execv /usr/bin/zunder failed");
    return 1;
}
