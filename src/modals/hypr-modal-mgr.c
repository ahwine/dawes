#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>

static int check_socket_visible(const char *path) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return 0;

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1);

    struct timeval tv;
    tv.tv_sec = 0;
    tv.tv_usec = 80000;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    if (connect(fd, (struct sockaddr*)&addr, sizeof(addr)) != 0) {
        close(fd);
        return 0;
    }

    if (write(fd, "is_visible\n", 11) <= 0) {
        close(fd);
        return 0;
    }

    char buf[16] = {0};
    int n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n > 0 && strstr(buf, "true") != NULL) {
        return 1;
    }
    return 0;
}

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

static int is_zunder_open(void) {
    int pfd[2];
    if (pipe(pfd) != 0) return 0;

    pid_t pid = fork();
    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        close(pfd[1]);
        freopen("/dev/null", "w", stderr);
        execlp("hyprctl", "hyprctl", "layers", NULL);
        _exit(127);
    }
    close(pfd[1]);
    if (pid < 0) {
        close(pfd[0]);
        return 0;
    }

    FILE *fp = fdopen(pfd[0], "r");
    int found = 0;
    if (fp) {
        char line[256];
        int layer = -1;
        while (fgets(line, sizeof(line), fp)) {
            if (sscanf(line, " Layer level %d", &layer) == 1) continue;
            // The transparent drag origin stays mapped on the bottom layer.
            if (layer != 1 && strstr(line, "namespace: zunder,")) {
                found = 1;
                break;
            }
        }
        fclose(fp);
    } else {
        close(pfd[0]);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return found;
}

static void hide_zunder(void) {
    pid_t pid = fork();
    if (pid == 0) {
        freopen("/dev/null", "w", stdout);
        freopen("/dev/null", "w", stderr);
        execl("/usr/bin/zunder", "zunder", "hide", NULL);
        _exit(127);
    } else if (pid > 0) {
        int st = 0;
        waitpid(pid, &st, 0);
    }
}

static int any_modal_open(int *zunder_open_out) {
    if (check_socket_visible("/tmp/hypr-waypaper.sock")) return 1;
    if (check_socket_visible("/tmp/hypr-power-menu.sock")) return 1;
    if (check_socket_visible("/tmp/hypr-control-center.sock")) return 1;
    if (check_socket_visible("/tmp/hypr-notification-center.sock")) return 1;
    if (check_socket_visible("/tmp/hypr-emoji-picker.sock")) return 1;
    if (check_socket_visible("/tmp/hypr-display-osd.sock")) return 1;
    if (check_socket_visible("/tmp/hypr-media-player.sock")) return 1;
    if (check_socket_visible("/tmp/hypr-clock-popover.sock")) return 1;
    if (check_socket_visible("/tmp/hypr-tray-bar.sock")) return 1;
    if (check_socket_visible("/tmp/hypr-screen-recorder.sock")) return 1;
    int z = is_zunder_open();
    if (zunder_open_out) *zunder_open_out = z;
    if (z) return 1;
    return 0;
}

static void close_all(int hide_z) {
    send_hide("/tmp/hypr-waypaper.sock");
    send_hide("/tmp/hypr-power-menu.sock");
    send_hide("/tmp/hypr-control-center.sock");
    send_hide("/tmp/hypr-notification-center.sock");
    send_hide("/tmp/hypr-emoji-picker.sock");
    send_hide("/tmp/hypr-display-osd.sock");
    send_hide("/tmp/hypr-media-player.sock");
    send_hide("/tmp/hypr-clock-popover.sock");
    send_hide("/tmp/hypr-tray-bar.sock");
    send_hide("/tmp/hypr-screen-recorder.sock");
    if (hide_z) {
        hide_zunder();
    }
}

int main(int argc, char **argv) {
    const char *action = (argc > 1) ? argv[1] : "super";

    if (strcmp(action, "close-all") == 0 || strcmp(action, "hide-all") == 0) {
        close_all(1);
        return 0;
    }

    int z_open = 0;
    if (strcmp(action, "is-open") == 0 || strcmp(action, "status") == 0) {
        if (any_modal_open(&z_open)) {
            printf("true\n");
            return 0;
        } else {
            printf("false\n");
            return 1;
        }
    }

    // Default action: "super"
    if (any_modal_open(&z_open)) {
        close_all(z_open);
        return 0;
    }

    // No modal is open: toggle zunder!
    const char *home = getenv("HOME");
    char zpath[512];
    snprintf(zpath, sizeof(zpath), "%s/.local/bin/zunder", (home && *home) ? home : "");
    execl(zpath, "zunder", "toggle", NULL);
    perror("execl zunder failed");
    return 1;
}
