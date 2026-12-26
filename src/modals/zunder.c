#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <fcntl.h>

#define MODE_FILE "/tmp/hypr-zunder-mode"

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

static void hide_all_other_modals(void) {
    send_hide("/tmp/hypr-control-center.sock");
    send_hide("/tmp/hypr-power-menu.sock");
    send_hide("/tmp/hypr-notification-center.sock");
    send_hide("/tmp/hypr-waypaper.sock");
    send_hide("/tmp/hypr-emoji-picker.sock");
    send_hide("/tmp/hypr-display-osd.sock");
    send_hide("/tmp/hypr-media-player.sock");
    send_hide("/tmp/hypr-clock-popover.sock");
    send_hide("/tmp/hypr-tray-bar.sock");
    send_hide("/tmp/hypr-screen-recorder.sock");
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

static void write_mode(const char *mode) {
    FILE *fp = fopen(MODE_FILE, "w");
    if (fp) {
        fputs(mode, fp);
        fclose(fp);
    }
}

static int read_mode_matches(const char *expected) {
    FILE *fp = fopen(MODE_FILE, "r");
    if (!fp) return 0;
    char buf[128] = {0};
    size_t n = fread(buf, 1, sizeof(buf) - 1, fp);
    fclose(fp);
    buf[n] = '\0';
    return strcmp(buf, expected) == 0;
}

int main(int argc, char **argv) {
    if (argc >= 3 && strcmp(argv[1], "toggle") == 0) {
        const char *query = argv[2];
        if (is_zunder_open() && read_mode_matches(query)) {
            unlink(MODE_FILE);
            execl("/usr/bin/zunder", "zunder", "hide", NULL);
            perror("execl /usr/bin/zunder hide failed");
            return 1;
        }
        hide_all_other_modals();
        write_mode(query);
        execl("/usr/bin/zunder", "zunder", "show", query, NULL);
        perror("execl /usr/bin/zunder show failed");
        return 1;
    }

    if (argc == 1 || (argc > 1 && (
        strcmp(argv[1], "toggle") == 0 ||
        strcmp(argv[1], "show") == 0 ||
        strcmp(argv[1], "switch") == 0 ||
        strcmp(argv[1], "switch-prev") == 0 ||
        strcmp(argv[1], "overview") == 0 ||
        strcmp(argv[1], "settings") == 0
    ))) {
        hide_all_other_modals();
        if (argc > 2 && strcmp(argv[1], "show") == 0) {
            write_mode(argv[2]);
        } else {
            write_mode("launcher");
        }
    } else if (argc > 1 && strcmp(argv[1], "hide") == 0) {
        unlink(MODE_FILE);
    }

    execv("/usr/bin/zunder", argv);
    perror("execv /usr/bin/zunder failed");
    return 1;
}
