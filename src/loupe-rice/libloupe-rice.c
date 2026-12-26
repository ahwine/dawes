/*
 * libloupe-rice.c
 * Event-driven GTK4 / Libadwaita modifier for GNOME Loupe (Image Viewer):
 *  1. LOUPE_WARM_HOLD=1 holds org.gnome.Loupe D-Bus service resident (0% idle CPU).
 *  2. Matches Brutalist-Monochrome Image 1 mockup:
 *     - Hides window title label and minimize/maximize/close windowcontrols in headerbar.
 *     - Styles empty dropzone container (.loupe-dropzone) with sharp dashed box & dual-square SVG.
 *     - Converts "Open Files..." pill button into sharp square #f2f2f2 button + [CTRL+O] keycap badge.
 */
#define _GNU_SOURCE
#include <gtk/gtk.h>
#include <adwaita.h>
#include <string.h>

static void set_loupe_chrome_visible(GtkWidget *w, gboolean visible) {
    if (!w) return;
    const char *tname = G_OBJECT_TYPE_NAME(w);
    if (strcmp(tname, "AdwHeaderBar") == 0 ||
        strcmp(tname, "GtkHeaderBar") == 0 ||
        strcmp(tname, "GtkActionBar") == 0) {
        gtk_widget_set_visible(w, visible);
    } else if (gtk_widget_has_css_class(w, "osd") && GTK_IS_BUTTON(w)) {
        gtk_widget_set_visible(w, visible);
    }
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) {
        set_loupe_chrome_visible(c, visible);
    }
}

static gboolean on_loupe_key_pressed(GtkEventControllerKey *ctrl, guint keyval,
                                     guint keycode, GdkModifierType state, gpointer user_data) {
    (void)ctrl; (void)keycode;
    GtkWindow *win = GTK_WINDOW(user_data);
    if (!win || !GTK_IS_WINDOW(win)) return FALSE;

    if ((keyval == GDK_KEY_f || keyval == GDK_KEY_F) &&
        (state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK)) == 0) {
        GtkWidget *focus = gtk_window_get_focus(win);
        if (focus && (GTK_IS_EDITABLE(focus) || GTK_IS_TEXT_VIEW(focus))) {
            return FALSE;
        }
        gboolean is_fs = gtk_window_is_fullscreen(win);
        if (is_fs) {
            gtk_window_unfullscreen(win);
            set_loupe_chrome_visible(GTK_WIDGET(win), TRUE);
        } else {
            gtk_window_fullscreen(win);
            set_loupe_chrome_visible(GTK_WIDGET(win), FALSE);
        }
        return TRUE;
    }
    if (keyval == GDK_KEY_Escape && gtk_window_is_fullscreen(win)) {
        gtk_window_unfullscreen(win);
        set_loupe_chrome_visible(GTK_WIDGET(win), TRUE);
        return TRUE;
    }
    return FALSE;
}

static void on_loupe_fullscreen_notify(GObject *obj, GParamSpec *pspec, gpointer user_data) {
    (void)pspec; (void)user_data;
    GtkWindow *win = GTK_WINDOW(obj);
    if (!GTK_IS_WINDOW(win)) return;
    set_loupe_chrome_visible(GTK_WIDGET(win), !gtk_window_is_fullscreen(win));
}

static GtkWidget *find_child_of_type(GtkWidget *root, const char *type_name) {
    if (!root) return NULL;
    if (strcmp(G_OBJECT_TYPE_NAME(root), type_name) == 0) return root;
    for (GtkWidget *c = gtk_widget_get_first_child(root); c; c = gtk_widget_get_next_sibling(c)) {
        GtkWidget *res = find_child_of_type(c, type_name);
        if (res) return res;
    }
    return NULL;
}

static void style_loupe_widget_tree(GtkWidget *w) {
    if (!w) return;
    const char *tname = G_OBJECT_TYPE_NAME(w);

    if (strcmp(tname, "GtkWindowControls") == 0) {
        gtk_widget_set_visible(w, FALSE);
    }

    if (strcmp(tname, "AdwHeaderBar") == 0 && ADW_IS_HEADER_BAR(w)) {
        adw_header_bar_set_show_title(ADW_HEADER_BAR(w), FALSE);
        adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(w), FALSE);
        adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(w), FALSE);
    }

    if (strcmp(tname, "AdwWindowTitle") == 0) {
        gtk_widget_set_visible(w, FALSE);
    }

    if (strcmp(tname, "AdwStatusPage") == 0 &&
        !g_object_get_data(G_OBJECT(w), "loupe-riced")) {
        GtkWidget *vp = find_child_of_type(w, "GtkViewport");
        GtkWidget *box = vp ? gtk_widget_get_first_child(vp) : NULL;
        if (box && GTK_IS_BOX(box)) {
            gtk_widget_set_halign(box, GTK_ALIGN_CENTER);
            gtk_widget_set_valign(box, GTK_ALIGN_CENTER);
            gtk_widget_add_css_class(box, "loupe-dropzone");

            GtkWidget *clamp = find_child_of_type(box, "AdwClamp");
            GtkWidget *icon = clamp ? find_child_of_type(clamp, "GtkImage") : NULL;
            if (icon && GTK_IS_IMAGE(icon)) {
                const char *svg_path = "__HOME__/.local/share/icons/zunder-monochrome/scalable/apps/loupe-empty-outline.svg";
                if (g_file_test(svg_path, G_FILE_TEST_EXISTS)) {
                    GdkTexture *tex = gdk_texture_new_from_filename(svg_path, NULL);
                    if (tex) {
                        gtk_image_set_from_paintable(GTK_IMAGE(icon), GDK_PAINTABLE(tex));
                        g_object_unref(tex);
                    } else {
                        gtk_image_set_from_file(GTK_IMAGE(icon), svg_path);
                    }
                    gtk_image_set_pixel_size(GTK_IMAGE(icon), 56);
                }
            }

            GtkWidget *btn = find_child_of_type(box, "GtkButton");
            if (btn && GTK_IS_BUTTON(btn)) {
                gtk_widget_remove_css_class(btn, "pill");
                gtk_widget_add_css_class(btn, "loupe-open-btn");
                gtk_widget_set_halign(btn, GTK_ALIGN_CENTER);

                GtkWidget *inner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
                gtk_widget_set_halign(inner, GTK_ALIGN_CENTER);
                GtkWidget *lbl = gtk_label_new("Open Files...");
                gtk_widget_add_css_class(lbl, "loupe-open-label");
                GtkWidget *key = gtk_label_new("CTRL+O");
                gtk_widget_add_css_class(key, "loupe-keycap");
                gtk_box_append(GTK_BOX(inner), lbl);
                gtk_box_append(GTK_BOX(inner), key);
                gtk_button_set_child(GTK_BUTTON(btn), inner);
            }
            g_object_set_data(G_OBJECT(w), "loupe-riced", GINT_TO_POINTER(1));
        }
    }

    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) {
        style_loupe_widget_tree(c);
    }
}

static gboolean restyle_window_once(gpointer data) {
    GtkWidget *win = GTK_WIDGET(data);
    if (GTK_IS_WIDGET(win)) {
        gtk_widget_add_css_class(win, "loupe-brutalist");
        style_loupe_widget_tree(win);
    }
    return G_SOURCE_REMOVE;
}

static void on_window_added(GtkApplication *app, GtkWindow *win, gpointer user_data) {
    (void)app; (void)user_data;
    if (!win) return;
    gtk_widget_add_css_class(GTK_WIDGET(win), "loupe-brutalist");
    style_loupe_widget_tree(GTK_WIDGET(win));

    if (!g_object_get_data(G_OBJECT(win), "loupe-f-bind")) {
        GtkEventController *kc = gtk_event_controller_key_new();
        gtk_event_controller_set_propagation_phase(kc, GTK_PHASE_CAPTURE);
        g_signal_connect(kc, "key-pressed", G_CALLBACK(on_loupe_key_pressed), win);
        gtk_widget_add_controller(GTK_WIDGET(win), kc);
        g_signal_connect(win, "notify::fullscreened", G_CALLBACK(on_loupe_fullscreen_notify), NULL);
        g_object_set_data(G_OBJECT(win), "loupe-f-bind", GINT_TO_POINTER(1));
    }

    /* Follow-up idle passes for async template/statuspage population */
    g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, restyle_window_once, g_object_ref(win), g_object_unref);
    g_timeout_add_full(G_PRIORITY_DEFAULT_IDLE, 60, restyle_window_once, g_object_ref(win), g_object_unref);
    g_timeout_add_full(G_PRIORITY_DEFAULT_IDLE, 180, restyle_window_once, g_object_ref(win), g_object_unref);
}

static gboolean hook_app_once(gpointer user_data) {
    (void)user_data;
    const char *prg = g_get_prgname();
    if (prg && strncmp(prg, "loupe", 5) != 0) {
        return G_SOURCE_REMOVE;
    }

    GApplication *app = g_application_get_default();
    if (!app || !g_application_get_is_registered(app)) {
        return G_SOURCE_CONTINUE;
    }

    if (g_getenv("LOUPE_WARM_HOLD")) {
        g_application_hold(app);
    }

    if (GTK_IS_APPLICATION(app)) {
        g_signal_connect(app, "window-added", G_CALLBACK(on_window_added), NULL);
    }

    GListModel *tl = gtk_window_get_toplevels();
    guint n = tl ? g_list_model_get_n_items(tl) : 0;
    for (guint i = 0; i < n; i++) {
        GtkWidget *w = GTK_WIDGET(g_list_model_get_item(tl, i));
        if (w && GTK_IS_WINDOW(w)) {
            on_window_added(GTK_IS_APPLICATION(app) ? GTK_APPLICATION(app) : NULL, GTK_WINDOW(w), NULL);
        }
        if (w) g_object_unref(w);
    }
    return G_SOURCE_REMOVE;
}

__attribute__((constructor)) static void init_loupe_rice(void) {
    g_timeout_add(40, hook_app_once, NULL);
}
