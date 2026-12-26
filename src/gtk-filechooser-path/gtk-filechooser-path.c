/*
 * gtk-filechooser-path: Global GTK3 module giving every GtkFileChooserWidget
 * (xdg-desktop-portal-gtk, browsers, VSCodium, Electron, GTK3 apps) Thunar's
 * exact single-bar switchable location bar:
 * - Default: clean breadcrumb path-bar (zero double bars).
 * - Click empty space beside breadcrumbs OR press Ctrl+L: swaps IN-PLACE to
 *   a monochrome editable path entry [ folder | /current/path/ ] with text
 *   pre-selected, ~/ expansion, and Tab autocomplete.
 * - Enter navigates and returns to breadcrumbs; Esc or clicking outside
 *   (focus-out) returns seamlessly to breadcrumbs, identical to Thunar.
 */

#include <gdk/gdkkeysyms.h>
#include <gtk/gtk.h>
#include <string.h>

typedef struct {
    GtkFileChooserWidget *chooser;
    GtkRevealer *revealer;
    GtkStack *stack;
    GtkWidget *frame;
    GtkEntry *entry;
    gboolean updating_entry;
    gboolean in_edit_mode;
} FcPathState;

static void install_css_once(void) {
    static gboolean installed = FALSE;
    if (installed)
        return;
    GdkScreen *screen = gdk_screen_get_default();
    if (!screen)
        return;
    installed = TRUE;

    GtkCssProvider *prov = gtk_css_provider_new();
    const char *css =
        /* Exact Thunar #location-toolbar bar styling */
        "filechooser .path-bar,"
        "dialog .path-bar,"
        "window .path-bar {"
        "  background-color: #000000;"
        "  padding: 0px;"
        "  margin: 0px;"
        "  min-height: 28px;"
        "}"
        "filechooser .path-bar button,"
        "filechooser .path-bar togglebutton,"
        "dialog:not(.thunar-custom-modal) .path-bar button,"
        "dialog:not(.thunar-custom-modal) .path-bar togglebutton,"
        "window.background:not(.thunar):not(.thunar-custom-modal):not(.mozilla) .path-bar button,"
        "window.background:not(.thunar):not(.thunar-custom-modal):not(.mozilla) .path-bar togglebutton {"
        "  background-color: transparent;"
        "  background-image: none;"
        "  color: #cfcfcf;"
        "  border: 1px solid transparent;"
        "  border-radius: 0px;"
        "  box-shadow: none;"
        "  padding: 2px 8px;"
        "  margin: 0px 2px;"
        "  min-height: 24px;"
        "  min-width: 24px;"
        "  font-size: 8.5pt;"
        "}"
        "filechooser .path-bar button:hover,"
        "filechooser .path-bar togglebutton:hover,"
        "dialog:not(.thunar-custom-modal) .path-bar button:hover,"
        "dialog:not(.thunar-custom-modal) .path-bar togglebutton:hover,"
        "window.background:not(.thunar):not(.thunar-custom-modal):not(.mozilla) .path-bar button:hover,"
        "window.background:not(.thunar):not(.thunar-custom-modal):not(.mozilla) .path-bar togglebutton:hover {"
        "  background-color: #0d0d0d;"
        "  border-color: #3a3a3a;"
        "  color: #f2f2f2;"
        "}"
        "filechooser .path-bar button:checked,"
        "filechooser .path-bar button:active,"
        "filechooser .path-bar togglebutton:checked,"
        "filechooser .path-bar togglebutton:active,"
        "dialog:not(.thunar-custom-modal) .path-bar button:checked,"
        "dialog:not(.thunar-custom-modal) .path-bar togglebutton:checked,"
        "window.background:not(.thunar):not(.thunar-custom-modal):not(.mozilla) .path-bar button:checked,"
        "window.background:not(.thunar):not(.thunar-custom-modal):not(.mozilla) .path-bar togglebutton:checked {"
        "  background-color: #1c1c1c;"
        "  border-color: #f2f2f2;"
        "  color: #f2f2f2;"
        "  font-weight: 600;"
        "}"
        /* Hide disabled < / > pathbar scroll arrows just like Thunar */
        "filechooser .path-bar button.slider-button:disabled,"
        "dialog:not(.thunar-custom-modal) .path-bar button.slider-button:disabled,"
        "window.background:not(.thunar):not(.thunar-custom-modal):not(.mozilla) .path-bar button.slider-button:disabled {"
        "  min-width: 0px;"
        "  min-height: 0px;"
        "  padding: 0px;"
        "  margin: 0px;"
        "  border: none;"
        "  opacity: 0;"
        "}"
        /* Keep compact height on the entire pathbar row (matches Thunar 32px toolbar) */
        "filechooser #hypr-fc-pbrow,"
        "dialog #hypr-fc-pbrow,"
        "window #hypr-fc-pbrow {"
        "  background-color: #000000;"
        "  border-bottom: 1px solid #1c1c1c;"
        "  padding: 3px 6px;"
        "  margin: 0px;"
        "  min-height: 30px;"
        "}"
        /* Seamless full-width clickable area + far-right [✎] pencil icon (matches Thunar) */
        "filechooser #hypr-fc-editbtn,"
        "dialog:not(.thunar-custom-modal) #hypr-fc-editbtn,"
        "window.background:not(.thunar):not(.thunar-custom-modal):not(.mozilla) #hypr-fc-editbtn {"
        "  background-color: transparent;"
        "  background-image: none;"
        "  border: 1px solid transparent;"
        "  border-radius: 0px;"
        "  box-shadow: none;"
        "  color: #cfcfcf;"
        "  padding: 2px 8px;"
        "  margin: 0px 2px;"
        "  min-height: 24px;"
        "}"
        "filechooser #hypr-fc-editbtn:hover,"
        "dialog:not(.thunar-custom-modal) #hypr-fc-editbtn:hover,"
        "window.background:not(.thunar):not(.thunar-custom-modal):not(.mozilla) #hypr-fc-editbtn:hover {"
        "  background-color: #0d0d0d;"
        "  border: 1px solid #3a3a3a;"
        "  color: #ffffff;"
        "}"
        /* Align sibling action buttons (e.g. New Folder) in #hypr-fc-pbrow to exact 30px height */
        "filechooser #hypr-fc-pbrow > button:not(#hypr-fc-editbtn),"
        "dialog:not(.thunar-custom-modal) #hypr-fc-pbrow > button:not(#hypr-fc-editbtn),"
        "window.background:not(.thunar):not(.thunar-custom-modal):not(.mozilla) #hypr-fc-pbrow > button:not(#hypr-fc-editbtn) {"
        "  padding: 2px 8px;"
        "  margin: 0px 0px 0px 2px;"
        "  min-height: 24px;"
        "  min-width: 28px;"
        "}"
        /* Outer wrapper for edit mode matching #hypr-fc-pbrow height & divider */
        "filechooser #hypr-fc-locwrap,"
        "dialog #hypr-fc-locwrap,"
        "window #hypr-fc-locwrap {"
        "  background-color: #000000;"
        "  border-bottom: 1px solid #1c1c1c;"
        "  padding: 3px 6px;"
        "  margin: 0px;"
        "  min-height: 30px;"
        "}"
        /* Single crisp 1px white GtkEntry with primary folder icon INSIDE border (exact Thunar) */
        "filechooser entry#hypr-fc-locentry,"
        "filechooser entry#hypr-fc-locentry:focus,"
        "dialog:not(.thunar-custom-modal) entry#hypr-fc-locentry,"
        "dialog:not(.thunar-custom-modal) entry#hypr-fc-locentry:focus,"
        "window.background:not(.thunar):not(.thunar-custom-modal):not(.mozilla) entry#hypr-fc-locentry,"
        "window.background:not(.thunar):not(.thunar-custom-modal):not(.mozilla) entry#hypr-fc-locentry:focus {"
        "  background-color: #000000;"
        "  background-image: none;"
        "  border: 1px solid #f2f2f2;"
        "  border-radius: 0px;"
        "  box-shadow: none;"
        "  outline: none;"
        "  color: #f2f2f2;"
        "  caret-color: #f2f2f2;"
        "  padding: 1px 8px;"
        "  margin: 0px;"
        "  min-height: 26px;"
        "  font-family: \"JetBrainsMono Nerd Font\", monospace;"
        "  font-size: 8.5pt;"
        "}"
        "filechooser entry#hypr-fc-locentry.error,"
        "filechooser entry#hypr-fc-locentry.error:focus,"
        "dialog:not(.thunar-custom-modal) entry#hypr-fc-locentry.error,"
        "dialog:not(.thunar-custom-modal) entry#hypr-fc-locentry.error:focus,"
        "window.background:not(.thunar):not(.thunar-custom-modal):not(.mozilla) entry#hypr-fc-locentry.error,"
        "window.background:not(.thunar):not(.thunar-custom-modal):not(.mozilla) entry#hypr-fc-locentry.error:focus {"
        "  border-color: #ef4444;"
        "}"
        "filechooser entry#hypr-fc-locentry selection,"
        "filechooser entry#hypr-fc-locentry:focus selection,"
        "dialog:not(.thunar-custom-modal) entry#hypr-fc-locentry selection,"
        "dialog:not(.thunar-custom-modal) entry#hypr-fc-locentry:focus selection,"
        "window.background:not(.thunar):not(.thunar-custom-modal):not(.mozilla) entry#hypr-fc-locentry selection,"
        "window.background:not(.thunar):not(.thunar-custom-modal):not(.mozilla) entry#hypr-fc-locentry:focus selection {"
        "  background-color: #f2f2f2;"
        "  color: #000000;"
        "}"
        "filechooser entry#hypr-fc-locentry image.left,"
        "dialog:not(.thunar-custom-modal) entry#hypr-fc-locentry image.left,"
        "window.background:not(.thunar):not(.thunar-custom-modal):not(.mozilla) entry#hypr-fc-locentry image.left {"
        "  color: #8f8f8f;"
        "  margin-right: 6px;"
        "}";
    gtk_css_provider_load_from_data(prov, css, -1, NULL);
    gtk_style_context_add_provider_for_screen(
        screen,
        GTK_STYLE_PROVIDER(prov),
        GTK_STYLE_PROVIDER_PRIORITY_USER + 200);
    g_object_unref(prov);
}

static char *expand_user_path(const char *raw, GtkFileChooser *fc) {
    if (!raw)
        return NULL;
    char *trimmed = g_strstrip(g_strdup(raw));
    if (trimmed[0] == '\0') {
        g_free(trimmed);
        return NULL;
    }

    char *expanded = NULL;
    if (strcmp(trimmed, "~") == 0) {
        expanded = g_strdup(g_get_home_dir());
    } else if (g_str_has_prefix(trimmed, "~/")) {
        expanded = g_build_filename(g_get_home_dir(), trimmed + 2, NULL);
    } else if (g_path_is_absolute(trimmed)) {
        expanded = g_strdup(trimmed);
    } else {
        char *cwd = gtk_file_chooser_get_current_folder(fc);
        const char *base = cwd ? cwd : g_get_home_dir();
        expanded = g_build_filename(base, trimmed, NULL);
        g_free(cwd);
    }
    g_free(trimmed);

    size_t len = strlen(expanded);
    while (len > 1 && expanded[len - 1] == '/') {
        expanded[--len] = '\0';
    }
    return expanded;
}

static void sync_entry_from_chooser(FcPathState *st) {
    if (!st || !st->chooser || !st->entry)
        return;
    char *folder = gtk_file_chooser_get_current_folder(GTK_FILE_CHOOSER(st->chooser));
    st->updating_entry = TRUE;
    gtk_style_context_remove_class(gtk_widget_get_style_context(st->frame), "error");
    if (folder && folder[0] != '\0') {
        char *disp = NULL;
        size_t len = strlen(folder);
        if (len > 1 && folder[len - 1] != '/')
            disp = g_strconcat(folder, "/", NULL);
        else
            disp = g_strdup(folder);
        gtk_entry_set_text(st->entry, disp);
        g_free(disp);
    } else {
        char *home_slash = g_strconcat(g_get_home_dir(), "/", NULL);
        gtk_entry_set_text(st->entry, home_slash);
        g_free(home_slash);
    }
    st->updating_entry = FALSE;
    g_free(folder);
}

static void enter_edit_mode(FcPathState *st) {
    if (!st || !st->stack || !st->entry)
        return;
    st->in_edit_mode = TRUE;
    sync_entry_from_chooser(st);
    if (st->revealer)
        gtk_revealer_set_reveal_child(st->revealer, TRUE);
    gtk_stack_set_visible_child_name(st->stack, "hypr-loc");
    gtk_widget_grab_focus(GTK_WIDGET(st->entry));
    gtk_editable_select_region(GTK_EDITABLE(st->entry), 0, -1);
}

static void exit_edit_mode(FcPathState *st) {
    if (!st || !st->stack || !st->in_edit_mode)
        return;
    st->in_edit_mode = FALSE;
    gtk_style_context_remove_class(gtk_widget_get_style_context(st->frame), "error");
    const char *cur = gtk_stack_get_visible_child_name(st->stack);
    if (g_strcmp0(cur, "hypr-loc") == 0) {
        gtk_stack_set_visible_child_name(st->stack, "pathbar");
    }
}

static void on_editbtn_clicked(GtkButton *btn, gpointer data) {
    (void)btn;
    enter_edit_mode((FcPathState *)data);
}

static gboolean on_entry_focus_out(GtkWidget *w, GdkEventFocus *ev, gpointer data) {
    (void)w;
    (void)ev;
    exit_edit_mode((FcPathState *)data);
    return FALSE;
}

static void on_entry_changed(GtkEditable *ed, gpointer data) {
    (void)ed;
    FcPathState *st = (FcPathState *)data;
    if (!st->updating_entry && st->frame)
        gtk_style_context_remove_class(gtk_widget_get_style_context(st->frame), "error");
}

static void on_entry_activate(GtkEntry *entry, gpointer data) {
    (void)entry;
    FcPathState *st = (FcPathState *)data;
    if (!st || !st->chooser || !st->entry)
        return;
    const char *raw = gtk_entry_get_text(st->entry);
    char *target = expand_user_path(raw, GTK_FILE_CHOOSER(st->chooser));
    if (!target) {
        gtk_style_context_add_class(gtk_widget_get_style_context(st->frame), "error");
        return;
    }

    GtkFileChooser *fc = GTK_FILE_CHOOSER(st->chooser);
    if (g_file_test(target, G_FILE_TEST_IS_DIR)) {
        gtk_style_context_remove_class(gtk_widget_get_style_context(st->frame), "error");
        gtk_file_chooser_set_current_folder(fc, target);
        exit_edit_mode(st);
    } else if (g_file_test(target, G_FILE_TEST_IS_REGULAR)) {
        gtk_style_context_remove_class(gtk_widget_get_style_context(st->frame), "error");
        GtkFileChooserAction act = gtk_file_chooser_get_action(fc);
        if (act == GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER ||
            act == GTK_FILE_CHOOSER_ACTION_CREATE_FOLDER) {
            char *parent = g_path_get_dirname(target);
            gtk_file_chooser_set_current_folder(fc, parent);
            g_free(parent);
        } else {
            gtk_file_chooser_set_filename(fc, target);
        }
        exit_edit_mode(st);
    } else {
        gtk_style_context_add_class(gtk_widget_get_style_context(st->frame), "error");
    }
    g_free(target);
}

static gboolean try_tab_complete(FcPathState *st) {
    const char *raw = gtk_entry_get_text(st->entry);
    if (!raw || raw[0] == '\0')
        return FALSE;

    char *expanded = NULL;
    gboolean used_tilde = FALSE;
    if (strcmp(raw, "~") == 0 || g_str_has_prefix(raw, "~/")) {
        used_tilde = TRUE;
        if (strcmp(raw, "~") == 0) {
            st->updating_entry = TRUE;
            gtk_entry_set_text(st->entry, "~/");
            gtk_editable_set_position(GTK_EDITABLE(st->entry), -1);
            st->updating_entry = FALSE;
            return TRUE;
        }
        expanded = g_strconcat(g_get_home_dir(), raw + 1, NULL);
    } else if (g_path_is_absolute(raw)) {
        expanded = g_strdup(raw);
    } else {
        return FALSE;
    }

    const char *slash = strrchr(expanded, '/');
    if (!slash) {
        g_free(expanded);
        return FALSE;
    }

    char *dir = (slash == expanded) ? g_strdup("/") : g_strndup(expanded, (gsize)(slash - expanded));
    const char *prefix = slash + 1;
    size_t plen = strlen(prefix);

    GDir *gd = g_dir_open(dir, 0, NULL);
    if (!gd) {
        g_free(dir);
        g_free(expanded);
        return FALSE;
    }

    GPtrArray *matches = g_ptr_array_new_with_free_func(g_free);
    const char *name;
    while ((name = g_dir_read_name(gd)) != NULL) {
        if (plen == 0 && name[0] == '.')
            continue;
        if (g_str_has_prefix(name, prefix))
            g_ptr_array_add(matches, g_strdup(name));
    }
    g_dir_close(gd);

    if (matches->len > 0) {
        char *lcp = g_strdup(g_ptr_array_index(matches, 0));
        for (guint i = 1; i < matches->len; i++) {
            const char *cand = g_ptr_array_index(matches, i);
            size_t j = 0;
            while (lcp[j] != '\0' && cand[j] != '\0' && lcp[j] == cand[j])
                j++;
            lcp[j] = '\0';
        }

        char *full = g_build_filename(dir, lcp, NULL);
        gboolean single_dir = (matches->len == 1 && g_file_test(full, G_FILE_TEST_IS_DIR));
        char *completed = single_dir ? g_strconcat(full, "/", NULL) : g_strdup(full);

        const char *home = g_get_home_dir();
        char *display = completed;
        char *tilde_tmp = NULL;
        if (used_tilde && g_str_has_prefix(completed, home)) {
            tilde_tmp = g_strconcat("~", completed + strlen(home), NULL);
            display = tilde_tmp;
        }

        st->updating_entry = TRUE;
        gtk_entry_set_text(st->entry, display);
        gtk_editable_set_position(GTK_EDITABLE(st->entry), -1);
        st->updating_entry = FALSE;

        g_free(tilde_tmp);
        g_free(completed);
        g_free(full);
        g_free(lcp);
    }

    g_ptr_array_unref(matches);
    g_free(dir);
    g_free(expanded);
    return TRUE;
}

static gboolean on_entry_key_press(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    FcPathState *st = (FcPathState *)data;
    if (ev->keyval == GDK_KEY_Tab &&
        (ev->state & (GDK_CONTROL_MASK | GDK_MOD1_MASK | GDK_SHIFT_MASK)) == 0) {
        if (try_tab_complete(st))
            return TRUE;
    } else if (ev->keyval == GDK_KEY_Escape) {
        exit_edit_mode(st);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_chooser_key_press(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    FcPathState *st = (FcPathState *)data;
    if ((ev->state & GDK_CONTROL_MASK) &&
        (ev->keyval == GDK_KEY_l || ev->keyval == GDK_KEY_L)) {
        if (st->in_edit_mode)
            exit_edit_mode(st);
        else
            enter_edit_mode(st);
        return TRUE;
    }
    return FALSE;
}

static GtkStack *find_pathbar_stack(GtkWidget *root, GtkRevealer **out_rev) {
    if (!GTK_IS_CONTAINER(root))
        return NULL;
    GList *children = gtk_container_get_children(GTK_CONTAINER(root));
    for (GList *l = children; l; l = l->next) {
        GtkWidget *ch = GTK_WIDGET(l->data);
        if (GTK_IS_STACK(ch) && gtk_stack_get_child_by_name(GTK_STACK(ch), "pathbar") != NULL) {
            g_list_free(children);
            return GTK_STACK(ch);
        }
        GtkRevealer *prev_rev = out_rev ? *out_rev : NULL;
        if (out_rev && GTK_IS_REVEALER(ch))
            *out_rev = GTK_REVEALER(ch);
        GtkStack *nested = find_pathbar_stack(ch, out_rev);
        if (nested) {
            g_list_free(children);
            return nested;
        }
        if (out_rev)
            *out_rev = prev_rev;
    }
    g_list_free(children);
    return NULL;
}

static void free_fc_state(gpointer data) {
    g_free(data);
}

static void attach_pathbar(GtkFileChooserWidget *fc) {
    GQuark attached_q = g_quark_from_static_string("hypr_fc_path_attached");
    if (g_object_get_qdata(G_OBJECT(fc), attached_q))
        return;

    GtkRevealer *rev = NULL;
    GtkStack *stk = find_pathbar_stack(GTK_WIDGET(fc), &rev);
    if (!stk)
        return;

    GtkWidget *pathbar_box = gtk_stack_get_child_by_name(stk, "pathbar");
    if (!pathbar_box || !GTK_IS_BOX(pathbar_box))
        return;

    install_css_once();

    FcPathState *st = g_new0(FcPathState, 1);
    st->chooser = fc;
    st->revealer = rev;
    st->stack = stk;

    gtk_widget_set_name(pathbar_box, "hypr-fc-pbrow");

    /* 1. Add full-width clickable bar + far-right pencil icon [ ✎ ] beside breadcrumbs (matches Thunar) */
    GtkWidget *edit_btn = gtk_button_new();
    gtk_widget_set_name(edit_btn, "hypr-fc-editbtn");
    gtk_button_set_relief(GTK_BUTTON(edit_btn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(edit_btn, FALSE);
    gtk_widget_set_hexpand(edit_btn, TRUE);
    gtk_widget_set_halign(edit_btn, GTK_ALIGN_FILL);
    gtk_widget_set_valign(edit_btn, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(edit_btn, "Click to type or paste folder path (Ctrl+L)");

    GtkWidget *btn_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(btn_box, TRUE);
    gtk_widget_set_halign(btn_box, GTK_ALIGN_FILL);
    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(spacer, TRUE);
    GtkWidget *edit_icon = gtk_image_new_from_icon_name("document-edit-symbolic", GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(edit_icon), 14);
    gtk_widget_set_halign(edit_icon, GTK_ALIGN_END);
    gtk_widget_set_valign(edit_icon, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(btn_box), spacer, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(btn_box), edit_icon, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(edit_btn), btn_box);

    /* Place edit_btn right after GtkPathBar (before New Folder / MenuButton) so breadcrumbs stay left-aligned */
    gtk_box_pack_start(GTK_BOX(pathbar_box), edit_btn, TRUE, TRUE, 0);
    GList *pb_kids = gtk_container_get_children(GTK_CONTAINER(pathbar_box));
    for (GList *l = pb_kids; l; l = l->next) {
        GtkWidget *kid = GTK_WIDGET(l->data);
        gtk_widget_set_valign(kid, GTK_ALIGN_CENTER);
    }
    if (pb_kids && pb_kids->data) {
        GtkWidget *pb = GTK_WIDGET(pb_kids->data);
        gtk_widget_set_hexpand(pb, FALSE);
        gtk_box_set_child_packing(GTK_BOX(pathbar_box), pb, FALSE, FALSE, 0, GTK_PACK_START);
        gtk_box_reorder_child(GTK_BOX(pathbar_box), edit_btn, 1);
    }
    g_list_free(pb_kids);
    gtk_widget_show_all(edit_btn);

    /* 2. Add Thunar-style editable entry as a sibling page ("hypr-loc") in the EXACT same GtkStack */
    GtkWidget *wrap = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_name(wrap, "hypr-fc-locwrap");
    gtk_widget_set_hexpand(wrap, TRUE);
    gtk_widget_set_valign(wrap, GTK_ALIGN_CENTER);

    GtkWidget *entry = gtk_entry_new();
    gtk_widget_set_name(entry, "hypr-fc-locentry");
    gtk_widget_set_hexpand(entry, TRUE);
    gtk_widget_set_valign(entry, GTK_ALIGN_CENTER);
    gtk_entry_set_icon_from_icon_name(GTK_ENTRY(entry), GTK_ENTRY_ICON_PRIMARY, "folder");
    gtk_entry_set_icon_activatable(GTK_ENTRY(entry), GTK_ENTRY_ICON_PRIMARY, FALSE);
    gtk_entry_set_activates_default(GTK_ENTRY(entry), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "/path/to/folder");

    gtk_box_pack_start(GTK_BOX(wrap), entry, TRUE, TRUE, 0);
    gtk_widget_show_all(wrap);

    gtk_stack_add_named(stk, wrap, "hypr-loc");

    st->frame = entry;
    st->entry = GTK_ENTRY(entry);

    g_object_set_qdata_full(G_OBJECT(fc), attached_q, st, free_fc_state);

    g_signal_connect(edit_btn, "clicked", G_CALLBACK(on_editbtn_clicked), st);
    g_signal_connect(fc, "key-press-event", G_CALLBACK(on_chooser_key_press), st);
    g_signal_connect(entry, "activate", G_CALLBACK(on_entry_activate), st);
    g_signal_connect(entry, "changed", G_CALLBACK(on_entry_changed), st);
    g_signal_connect(entry, "focus-out-event", G_CALLBACK(on_entry_focus_out), st);
    g_signal_connect(entry, "key-press-event", G_CALLBACK(on_entry_key_press), st);
}

static gboolean on_widget_realize(GSignalInvocationHint *ihint, guint n_param_values,
                                  const GValue *param_values, gpointer data) {
    (void)ihint;
    (void)data;
    if (n_param_values < 1)
        return TRUE;
    GObject *obj = g_value_get_object(&param_values[0]);
    if (GTK_IS_FILE_CHOOSER_WIDGET(obj))
        attach_pathbar(GTK_FILE_CHOOSER_WIDGET(obj));
    return TRUE;
}

G_MODULE_EXPORT void gtk_module_init(gint *argc, gchar ***argv) {
    (void)argc;
    (void)argv;
    g_type_class_ref(GTK_TYPE_WIDGET);
    guint sig_id = g_signal_lookup("realize", GTK_TYPE_WIDGET);
    if (sig_id > 0)
        g_signal_add_emission_hook(sig_id, 0, on_widget_realize, NULL, NULL);
}
