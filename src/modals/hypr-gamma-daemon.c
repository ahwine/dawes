#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <wayland-client.h>

#include "wlr-gamma-control-unstable-v1-client-protocol.h"

#define SOCK_PATH "/tmp/hypr-gamma.sock"

struct output_state {
    uint32_t wl_name;
    struct wl_output *wl_output;
    struct zwlr_gamma_control_v1 *gamma_ctrl;
    uint32_t gamma_size;
    int failed;
    struct output_state *next;
};

static struct wl_display *g_dpy = NULL;
static struct wl_registry *g_reg = NULL;
static struct zwlr_gamma_control_manager_v1 *g_mgr = NULL;
static struct output_state *g_outputs = NULL;

static double g_r = 1.0, g_g = 1.0, g_b = 1.0;
static int g_active = 0;
static volatile sig_atomic_t g_stop = 0;

static void on_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

static double clamp01(double v) {
    if (v < 0.0) return 0.0;
    if (v > 1.0) return 1.0;
    return v;
}

static int apply_gamma_to_output(struct output_state *o) {
    if (!o || !o->gamma_ctrl || o->failed || o->gamma_size < 2) {
        return 0;
    }
    uint32_t sz = o->gamma_size;
    size_t bytes = (size_t)sz * 3 * sizeof(uint16_t);
    int fd = memfd_create("hypr-gamma-lut", MFD_CLOEXEC);
    if (fd < 0) return 0;
    if (ftruncate(fd, (off_t)bytes) < 0) {
        close(fd);
        return 0;
    }
    uint16_t *tbl = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (tbl == MAP_FAILED) {
        close(fd);
        return 0;
    }
    uint16_t *r_lut = tbl;
    uint16_t *g_lut = tbl + sz;
    uint16_t *b_lut = tbl + 2 * sz;
    double denom = (double)(sz - 1);
    double cr = g_active ? clamp01(g_r) : 1.0;
    double cg = g_active ? clamp01(g_g) : 1.0;
    double cb = g_active ? clamp01(g_b) : 1.0;

    for (uint32_t i = 0; i < sz; i++) {
        double v = (double)i / denom;
        double rv = v * cr * 65535.0;
        double gv = v * cg * 65535.0;
        double bv = v * cb * 65535.0;
        r_lut[i] = (uint16_t)(rv > 65535.0 ? 65535.0 : (rv < 0.0 ? 0.0 : rv + 0.5));
        g_lut[i] = (uint16_t)(gv > 65535.0 ? 65535.0 : (gv < 0.0 ? 0.0 : gv + 0.5));
        b_lut[i] = (uint16_t)(bv > 65535.0 ? 65535.0 : (bv < 0.0 ? 0.0 : bv + 0.5));
    }
    munmap(tbl, bytes);
    zwlr_gamma_control_v1_set_gamma(o->gamma_ctrl, fd);
    close(fd);
    return 1;
}

static void handle_gamma_size(void *data, struct zwlr_gamma_control_v1 *ctrl, uint32_t size) {
    (void)ctrl;
    struct output_state *o = (struct output_state *)data;
    o->gamma_size = size;
    if (size >= 2 && g_active) {
        apply_gamma_to_output(o);
    }
}

static void handle_gamma_failed(void *data, struct zwlr_gamma_control_v1 *ctrl) {
    struct output_state *o = (struct output_state *)data;
    o->failed = 1;
    if (o->gamma_ctrl == ctrl) {
        zwlr_gamma_control_v1_destroy(o->gamma_ctrl);
        o->gamma_ctrl = NULL;
    }
}

static const struct zwlr_gamma_control_v1_listener gamma_listener = {
    .gamma_size = handle_gamma_size,
    .failed = handle_gamma_failed,
};

static void bind_gamma_for_output(struct output_state *o) {
    if (!g_mgr || !o || !o->wl_output || o->gamma_ctrl || o->failed) {
        return;
    }
    o->gamma_ctrl = zwlr_gamma_control_manager_v1_get_gamma_control(g_mgr, o->wl_output);
    zwlr_gamma_control_v1_add_listener(o->gamma_ctrl, &gamma_listener, o);
}

static void reg_global(void *data, struct wl_registry *reg, uint32_t name,
                       const char *iface, uint32_t ver) {
    (void)data;
    (void)ver;
    if (strcmp(iface, zwlr_gamma_control_manager_v1_interface.name) == 0) {
        g_mgr = wl_registry_bind(reg, name, &zwlr_gamma_control_manager_v1_interface, 1);
        for (struct output_state *o = g_outputs; o; o = o->next) {
            bind_gamma_for_output(o);
        }
    } else if (strcmp(iface, wl_output_interface.name) == 0) {
        struct output_state *o = calloc(1, sizeof(*o));
        if (!o) return;
        o->wl_name = name;
        o->wl_output = wl_registry_bind(reg, name, &wl_output_interface, 1);
        o->next = g_outputs;
        g_outputs = o;
        bind_gamma_for_output(o);
    }
}

static void reg_global_remove(void *data, struct wl_registry *reg, uint32_t name) {
    (void)data;
    (void)reg;
    struct output_state **pp = &g_outputs;
    while (*pp) {
        struct output_state *o = *pp;
        if (o->wl_name == name) {
            *pp = o->next;
            if (o->gamma_ctrl) zwlr_gamma_control_v1_destroy(o->gamma_ctrl);
            if (o->wl_output) wl_output_destroy(o->wl_output);
            free(o);
            return;
        }
        pp = &o->next;
    }
}

static const struct wl_registry_listener reg_listener = {
    .global = reg_global,
    .global_remove = reg_global_remove,
};

static int count_ready_outputs(void) {
    int n = 0;
    for (struct output_state *o = g_outputs; o; o = o->next) {
        if (o->gamma_ctrl && !o->failed && o->gamma_size >= 2) {
            n++;
        }
    }
    return n;
}

static int apply_all_outputs(void) {
    int applied = 0;
    for (struct output_state *o = g_outputs; o; o = o->next) {
        if (!o->gamma_ctrl && !o->failed) {
            bind_gamma_for_output(o);
        }
        if (apply_gamma_to_output(o)) {
            applied++;
        }
    }
    wl_display_flush(g_dpy);
    return applied;
}

static void handle_client(int cfd) {
    char buf[256];
    ssize_t n = recv(cfd, buf, sizeof(buf) - 1, 0);
    if (n <= 0) {
        close(cfd);
        return;
    }
    buf[n] = '\0';
    char *nl = strpbrk(buf, "\r\n");
    if (nl) *nl = '\0';

    char reply[128];
    if (strncmp(buf, "rgb ", 4) == 0) {
        double r = 1.0, g = 1.0, b = 1.0;
        if (sscanf(buf + 4, "%lf %lf %lf", &r, &g, &b) == 3) {
            g_r = clamp01(r);
            g_g = clamp01(g);
            g_b = clamp01(b);
            g_active = 1;
            int cnt = apply_all_outputs();
            snprintf(reply, sizeof(reply), "%s\n", cnt > 0 ? "ok" : "failed");
        } else {
            snprintf(reply, sizeof(reply), "error\n");
        }
    } else if (strcmp(buf, "reset") == 0) {
        g_r = 1.0;
        g_g = 1.0;
        g_b = 1.0;
        g_active = 0;
        int cnt = apply_all_outputs();
        snprintf(reply, sizeof(reply), "%s\n", cnt > 0 ? "ok" : "failed");
    } else if (strcmp(buf, "status") == 0) {
        int ready = count_ready_outputs();
        snprintf(reply, sizeof(reply), "%s %d %.4f %.4f %.4f\n",
                 ready > 0 ? "ok" : "failed", ready, g_r, g_g, g_b);
    } else {
        snprintf(reply, sizeof(reply), "unknown\n");
    }
    ssize_t _w = send(cfd, reply, strlen(reply), MSG_NOSIGNAL);
    (void)_w;
    close(cfd);
}

static int setup_socket(void) {
    unlink(SOCK_PATH);
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCK_PATH, sizeof(addr.sun_path) - 1);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(fd);
        return -1;
    }
    if (listen(fd, 16) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

int main(void) {
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    signal(SIGPIPE, SIG_IGN);

    g_dpy = wl_display_connect(NULL);
    if (!g_dpy) {
        fprintf(stderr, "hypr-gamma-daemon: failed to connect to Wayland display\n");
        return 1;
    }

    g_reg = wl_display_get_registry(g_dpy);
    wl_registry_add_listener(g_reg, &reg_listener, NULL);
    wl_display_roundtrip(g_dpy);
    wl_display_roundtrip(g_dpy);

    if (!g_mgr) {
        fprintf(stderr, "hypr-gamma-daemon: zwlr_gamma_control_manager_v1 not supported\n");
        wl_display_disconnect(g_dpy);
        return 2;
    }

    int sfd = setup_socket();
    if (sfd < 0) {
        fprintf(stderr, "hypr-gamma-daemon: failed to bind %s\n", SOCK_PATH);
        wl_display_disconnect(g_dpy);
        return 1;
    }

    int wl_fd = wl_display_get_fd(g_dpy);

    while (!g_stop) {
        while (wl_display_prepare_read(g_dpy) != 0) {
            if (wl_display_dispatch_pending(g_dpy) < 0) {
                g_stop = 1;
                break;
            }
        }
        if (g_stop) break;
        if (wl_display_flush(g_dpy) < 0 && errno != EAGAIN) {
            wl_display_cancel_read(g_dpy);
            break;
        }

        struct pollfd fds[2];
        fds[0].fd = wl_fd;
        fds[0].events = POLLIN;
        fds[1].fd = sfd;
        fds[1].events = POLLIN;

        int rc = poll(fds, 2, 500);
        if (rc < 0) {
            wl_display_cancel_read(g_dpy);
            if (errno == EINTR) continue;
            break;
        }
        if (fds[0].revents & POLLIN) {
            if (wl_display_read_events(g_dpy) < 0) break;
            if (wl_display_dispatch_pending(g_dpy) < 0) break;
        } else {
            wl_display_cancel_read(g_dpy);
            if (fds[0].revents & (POLLERR | POLLHUP)) break;
        }

        if (fds[1].revents & POLLIN) {
            for (;;) {
                int cfd = accept4(sfd, NULL, NULL, SOCK_CLOEXEC);
                if (cfd < 0) {
                    if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                    break;
                }
                handle_client(cfd);
            }
        }
    }

    // Reset hardware LUT cleanly on shutdown
    g_active = 0;
    apply_all_outputs();
    wl_display_roundtrip(g_dpy);

    close(sfd);
    unlink(SOCK_PATH);

    struct output_state *o = g_outputs;
    while (o) {
        struct output_state *next = o->next;
        if (o->gamma_ctrl) zwlr_gamma_control_v1_destroy(o->gamma_ctrl);
        if (o->wl_output) wl_output_destroy(o->wl_output);
        free(o);
        o = next;
    }
    if (g_mgr) zwlr_gamma_control_manager_v1_destroy(g_mgr);
    if (g_reg) wl_registry_destroy(g_reg);
    wl_display_disconnect(g_dpy);
    return 0;
}
