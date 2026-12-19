#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef void GtkWidget;
typedef void GtkWindow;
typedef void GtkEntry;
typedef void GtkSettings;

void zunder_trail_attach(GtkWidget *entry);

typedef struct {
    int x;
    int y;
    int width;
    int height;
} PangoRectangle;

enum {
    BLINK_IDLE_DELAY_MS = 800,
    BLINK_ON_MS = 800,
    BLINK_OFF_MS = 650
};

static bool is_zunder_process = false;
static GtkEntry *tracked_entry = NULL;
static unsigned int blink_timer_id = 0;
static bool caret_hidden = false;
static bool entry_mapped = false;

__attribute__((constructor))
static void zunder_cursor_init(void) {
    FILE *f = fopen("/proc/self/comm", "r");
    if (f) {
        char comm[64] = {0};
        if (fgets(comm, sizeof(comm), f)) {
            if (strncmp(comm, "zunder", 6) == 0) {
                is_zunder_process = true;
            }
        }
        fclose(f);
    }

    /* Strip LD_PRELOAD so apps launched by Zunder never inherit this library. */
    const char *preload = getenv("LD_PRELOAD");
    if (preload && strstr(preload, "libzunder-block-cursor.so")) {
        unsetenv("LD_PRELOAD");
    }
}

static void trim_cursor_rect(PangoRectangle *rect) {
    if (!rect || rect->height <= 0) {
        return;
    }
    int orig_h = rect->height;
    rect->y += (orig_h * 18) / 100;
    rect->height = (orig_h * 65) / 100;
}

void pango_layout_get_caret_pos(
    void *layout,
    int index_,
    PangoRectangle *strong_pos,
    PangoRectangle *weak_pos
) {
    typedef void (*caret_pos_fn)(void *, int, PangoRectangle *, PangoRectangle *);
    static caret_pos_fn real_get_caret_pos = NULL;
    if (!real_get_caret_pos) {
        real_get_caret_pos = (caret_pos_fn)dlsym(RTLD_NEXT, "pango_layout_get_caret_pos");
    }
    if (!real_get_caret_pos) {
        return;
    }
    real_get_caret_pos(layout, index_, strong_pos, weak_pos);
    if (is_zunder_process) {
        trim_cursor_rect(strong_pos);
        trim_cursor_rect(weak_pos);
    }
}

void pango_layout_get_cursor_pos(
    void *layout,
    int index_,
    PangoRectangle *strong_pos,
    PangoRectangle *weak_pos
) {
    typedef void (*cursor_pos_fn)(void *, int, PangoRectangle *, PangoRectangle *);
    static cursor_pos_fn real_get_cursor_pos = NULL;
    if (!real_get_cursor_pos) {
        real_get_cursor_pos = (cursor_pos_fn)dlsym(RTLD_NEXT, "pango_layout_get_cursor_pos");
    }
    if (!real_get_cursor_pos) {
        return;
    }
    real_get_cursor_pos(layout, index_, strong_pos, weak_pos);
    if (is_zunder_process) {
        trim_cursor_rect(strong_pos);
        trim_cursor_rect(weak_pos);
    }
}

static void apply_thin_caret_settings(void) {
    if (!is_zunder_process) {
        return;
    }

    typedef GtkSettings *(*settings_fn)(void);
    typedef void (*g_object_set_fn)(void *, const char *, ...);

    settings_fn get_settings = (settings_fn)dlsym(RTLD_DEFAULT, "gtk_settings_get_default");
    g_object_set_fn obj_set = (g_object_set_fn)dlsym(RTLD_DEFAULT, "g_object_set");
    if (!get_settings || !obj_set) {
        return;
    }

    GtkSettings *settings = get_settings();
    if (!settings) {
        return;
    }

    /* Disable GTK's built-in blink so our CSS idle timer controls blinking cleanly on layer-shell. */
    obj_set(
        settings,
        "gtk-cursor-aspect-ratio", (double)0.08,
        "gtk-cursor-blink", (int)0,
        (void *)NULL
    );
}

static void set_caret_hidden(bool hidden) {
    if (!tracked_entry || caret_hidden == hidden) {
        return;
    }

    typedef void (*css_class_fn)(GtkWidget *, const char *);
    typedef void (*queue_draw_fn)(GtkWidget *);
    static css_class_fn add_class = NULL;
    static css_class_fn remove_class = NULL;
    static queue_draw_fn queue_draw = NULL;

    if (!add_class) add_class = (css_class_fn)dlsym(RTLD_DEFAULT, "gtk_widget_add_css_class");
    if (!remove_class) remove_class = (css_class_fn)dlsym(RTLD_DEFAULT, "gtk_widget_remove_css_class");
    if (!queue_draw) queue_draw = (queue_draw_fn)dlsym(RTLD_DEFAULT, "gtk_widget_queue_draw");

    caret_hidden = hidden;
    if (hidden) {
        if (add_class) add_class((GtkWidget *)tracked_entry, "caret-blink-off");
    } else {
        if (remove_class) remove_class((GtkWidget *)tracked_entry, "caret-blink-off");
    }
    if (queue_draw) {
        queue_draw((GtkWidget *)tracked_entry);
    }
}

static void stop_blink_timer(void) {
    if (blink_timer_id == 0) {
        return;
    }
    typedef int (*source_remove_fn)(unsigned int);
    static source_remove_fn source_remove = NULL;
    if (!source_remove) {
        source_remove = (source_remove_fn)dlsym(RTLD_DEFAULT, "g_source_remove");
    }
    if (source_remove) {
        source_remove(blink_timer_id);
    }
    blink_timer_id = 0;
}

static int blink_tick_cb(void *user_data) {
    (void)user_data;
    blink_timer_id = 0;
    if (!entry_mapped || !tracked_entry) {
        return 0;
    }

    typedef unsigned int (*timeout_add_fn)(unsigned int, int (*)(void *), void *);
    static timeout_add_fn timeout_add = NULL;
    if (!timeout_add) {
        timeout_add = (timeout_add_fn)dlsym(RTLD_DEFAULT, "g_timeout_add");
    }

    set_caret_hidden(!caret_hidden);
    if (timeout_add) {
        unsigned int next_ms = caret_hidden ? BLINK_OFF_MS : BLINK_ON_MS;
        blink_timer_id = timeout_add(next_ms, blink_tick_cb, NULL);
    }
    return 0;
}

static void reset_idle_blink(void) {
    stop_blink_timer();
    set_caret_hidden(false);

    if (!entry_mapped || !tracked_entry) {
        return;
    }

    typedef unsigned int (*timeout_add_fn)(unsigned int, int (*)(void *), void *);
    static timeout_add_fn timeout_add = NULL;
    if (!timeout_add) {
        timeout_add = (timeout_add_fn)dlsym(RTLD_DEFAULT, "g_timeout_add");
    }
    if (timeout_add) {
        blink_timer_id = timeout_add(BLINK_IDLE_DELAY_MS, blink_tick_cb, NULL);
    }
}

static void ensure_insert_mode(GtkEntry *entry) {
    if (!is_zunder_process || !entry) {
        return;
    }

    typedef int (*get_ovw_fn)(GtkEntry *);
    typedef void (*set_ovw_fn)(GtkEntry *, int);
    static get_ovw_fn get_ovw = NULL;
    static set_ovw_fn set_ovw = NULL;

    if (!get_ovw) get_ovw = (get_ovw_fn)dlsym(RTLD_DEFAULT, "gtk_entry_get_overwrite_mode");
    if (!set_ovw) set_ovw = (set_ovw_fn)dlsym(RTLD_DEFAULT, "gtk_entry_set_overwrite_mode");
    if (get_ovw && set_ovw && get_ovw(entry)) {
        set_ovw(entry, 0);
    }
}

static void on_entry_notify_ovw(GtkEntry *entry, void *pspec, void *user_data) {
    (void)pspec;
    (void)user_data;
    ensure_insert_mode(entry);
}

static void on_entry_activity(GtkEntry *entry, void *user_data) {
    (void)user_data;
    if (entry == tracked_entry) {
        reset_idle_blink();
    }
}

static void on_entry_cursor_pos(GtkEntry *entry, void *pspec, void *user_data) {
    (void)pspec;
    (void)user_data;
    if (entry == tracked_entry) {
        reset_idle_blink();
    }
}

static void on_entry_map(GtkWidget *widget, void *user_data) {
    (void)user_data;
    if ((GtkEntry *)widget == tracked_entry) {
        entry_mapped = true;
        reset_idle_blink();
    }
}

static void on_entry_unmap(GtkWidget *widget, void *user_data) {
    (void)user_data;
    if ((GtkEntry *)widget == tracked_entry) {
        entry_mapped = false;
        stop_blink_timer();
        set_caret_hidden(false);
    }
}

static void on_entry_destroy(GtkWidget *widget, void *user_data) {
    (void)user_data;
    if ((GtkEntry *)widget == tracked_entry) {
        entry_mapped = false;
        stop_blink_timer();
        tracked_entry = NULL;
    }
}

GtkWidget *gtk_entry_new(void) {
    typedef GtkWidget *(*entry_new_fn)(void);
    typedef unsigned long (*sig_connect_fn)(void *, const char *, void *, void *, void *, int);

    static entry_new_fn real_entry_new = NULL;
    static sig_connect_fn sig_connect = NULL;

    if (!real_entry_new) {
        real_entry_new = (entry_new_fn)dlsym(RTLD_NEXT, "gtk_entry_new");
    }
    GtkWidget *entry = real_entry_new ? real_entry_new() : NULL;
    if (is_zunder_process && entry) {
        if (!sig_connect) {
            sig_connect = (sig_connect_fn)dlsym(RTLD_DEFAULT, "g_signal_connect_data");
        }
        ensure_insert_mode((GtkEntry *)entry);
        if (sig_connect) {
            sig_connect(entry, "notify::overwrite-mode", (void *)on_entry_notify_ovw, NULL, NULL, 0);
        }
        if (!tracked_entry) {
            tracked_entry = (GtkEntry *)entry;
            zunder_trail_attach(entry);
            if (sig_connect) {
                sig_connect(entry, "changed", (void *)on_entry_activity, NULL, NULL, 0);
                sig_connect(entry, "notify::cursor-position", (void *)on_entry_cursor_pos, NULL, NULL, 0);
                sig_connect(entry, "map", (void *)on_entry_map, NULL, NULL, 0);
                sig_connect(entry, "unmap", (void *)on_entry_unmap, NULL, NULL, 0);
                sig_connect(entry, "destroy", (void *)on_entry_destroy, NULL, NULL, 0);
            }
        }
    }
    return entry;
}

void gtk_window_present(GtkWindow *window) {
    typedef void (*present_fn)(GtkWindow *);
    static present_fn real_present = NULL;
    if (!real_present) {
        real_present = (present_fn)dlsym(RTLD_NEXT, "gtk_window_present");
    }
    apply_thin_caret_settings();
    if (tracked_entry) {
        ensure_insert_mode(tracked_entry);
    }
    if (real_present) {
        real_present(window);
    }
    if (tracked_entry && entry_mapped) {
        reset_idle_blink();
    }
}
