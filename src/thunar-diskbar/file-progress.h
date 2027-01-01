/* Loaded by the Thunar GTK module. Native jobs keep Thunar's scheduler and controls. */

typedef struct {
    GtkWindow *window;
    GtkWidget *content;
    GtkWidget *shade;
    GtkWidget *card;
    GtkWidget *heading;
    GtkWidget *interactive_row;
    GtkWidget *interactive_cancel;
    GtkWidget *rows;
    GtkWidget *other;
    GtkWidget *arrow;
    GtkWidget *arrow_icon;
    GtkWidget *details;
    GWeakRef previous_focus;
    guint show_timer;
    guint active;
    gboolean closing;
    gboolean was_sensitive;
} FileProgressPanel;

typedef struct {
    FileProgressPanel *panel;
    GtkWidget *row;
    GtkWidget *fallback;
    GtkWidget *bar;
    char *title;
    guint pulse_timer;
} FileProgressRow;

static GList *file_progress_rows;

static gboolean file_progress_is_blocking(GtkWindow *window) {
    FileProgressPanel *panel = g_object_get_data(G_OBJECT(window), "thunar-file-progress");
    return panel && gtk_widget_get_visible(panel->shade);
}

static void file_progress_update_lists(void) {
    GHashTable *updated = g_hash_table_new(g_direct_hash, g_direct_equal);
    for (GList *entry = file_progress_rows; entry; entry = entry->next) {
        FileProgressPanel *panel = ((FileProgressRow *)entry->data)->panel;
        if (panel->closing || !g_hash_table_add(updated, panel)) continue;
        GList *children = gtk_container_get_children(GTK_CONTAINER(panel->other));
        g_list_free_full(children, (GDestroyNotify)gtk_widget_destroy);

        for (GList *item = file_progress_rows; item; item = item->next) {
            FileProgressRow *row = item->data;
            if (row->panel == panel || row->panel->closing) continue;
            GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
            GtkWidget *label = gtk_label_new(row->title);
            gtk_label_set_xalign(GTK_LABEL(label), 0);
            gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
            gtk_widget_set_tooltip_text(label, gtk_window_get_title(row->panel->window));
            gtk_box_pack_start(GTK_BOX(box), label, FALSE, FALSE, 0);
            if (row->bar && row->fallback) {
                GtkWidget *bar = gtk_progress_bar_new();
                g_object_bind_property(row->bar, "fraction", bar, "fraction", G_BINDING_SYNC_CREATE);
                g_object_bind_property(row->bar, "text", bar, "text", G_BINDING_SYNC_CREATE);
                gtk_progress_bar_set_show_text(GTK_PROGRESS_BAR(bar), TRUE);
                gtk_box_pack_start(GTK_BOX(box), bar, FALSE, FALSE, 0);
            }
            gtk_box_pack_start(GTK_BOX(panel->other), box, FALSE, FALSE, 0);
            gtk_widget_show_all(box);
        }

        children = gtk_container_get_children(GTK_CONTAINER(panel->other));
        gtk_widget_set_visible(panel->arrow, children != NULL);
        if (!children) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(panel->arrow), FALSE);
        g_list_free(children);
    }
    g_hash_table_unref(updated);
}

static void file_progress_remove_row(FileProgressRow *row) {
    FileProgressPanel *panel = row->panel;
    file_progress_rows = g_list_remove(file_progress_rows, row);
    if (panel->interactive_row == row->row) {
        panel->interactive_row = NULL;
        panel->interactive_cancel = NULL;
        if (!panel->closing) {
            gtk_style_context_remove_class(gtk_widget_get_style_context(panel->card), "usb-format-panel");
            gtk_label_set_text(GTK_LABEL(panel->heading), "File operations");
            gtk_box_set_child_packing(GTK_BOX(panel->card), panel->rows, FALSE, FALSE, 0, GTK_PACK_START);
        }
    }
    if (row->pulse_timer) g_source_remove(row->pulse_timer);
    if (row->fallback)
        g_object_remove_weak_pointer(G_OBJECT(row->fallback), (gpointer *)&row->fallback);
    g_free(row->title);
    g_free(row);

    if (--panel->active == 0 && !panel->closing) {
        g_clear_handle_id(&panel->show_timer, g_source_remove);
        if (gtk_widget_get_visible(panel->shade)) {
            gtk_widget_hide(panel->shade);
            gtk_widget_set_sensitive(panel->content, panel->was_sensitive);
            GtkWidget *focus = g_weak_ref_get(&panel->previous_focus);
            if (focus && gtk_widget_get_toplevel(focus) == GTK_WIDGET(panel->window))
                gtk_widget_grab_focus(focus);
            g_clear_object(&focus);
            g_weak_ref_set(&panel->previous_focus, NULL);
        }
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(panel->arrow), FALSE);
    }
    file_progress_update_lists();
}

static void file_progress_row_destroyed(GtkWidget *widget, gpointer data) {
    (void)widget;
    file_progress_remove_row(data);
}

static void file_progress_window_destroyed(GtkWidget *widget, gpointer data) {
    (void)widget;
    FileProgressPanel *panel = data;
    panel->closing = TRUE;
    g_clear_handle_id(&panel->show_timer, g_source_remove);

    /* If the application closes the owner programmatically, return native
       views to their scheduler window before GTK tears down the overlay. */
    for (GList *entry = file_progress_rows, *next; entry; entry = next) {
        next = entry->next;
        FileProgressRow *row = entry->data;
        if (row->panel != panel || !row->fallback) continue;
        GtkWidget *view = g_object_ref(row->row);
        GtkWidget *fallback = row->fallback;
        g_signal_handlers_disconnect_by_func(view, file_progress_row_destroyed, row);
        gtk_container_remove(GTK_CONTAINER(panel->rows), view);
        gtk_box_pack_start(GTK_BOX(fallback), view, FALSE, TRUE, 0);
        gtk_widget_show(view);
        if (!gtk_widget_in_destruction(gtk_widget_get_toplevel(fallback)))
            gtk_widget_show(gtk_widget_get_toplevel(fallback));
        file_progress_remove_row(row);
        g_object_unref(view);
    }
}

static void file_progress_panel_free(gpointer data) {
    FileProgressPanel *panel = data;
    g_weak_ref_clear(&panel->previous_focus);
    g_free(panel);
}

static gboolean file_progress_show(gpointer data) {
    FileProgressPanel *panel = data;
    panel->show_timer = 0;
    panel->was_sensitive = gtk_widget_get_sensitive(panel->content);
    g_weak_ref_set(&panel->previous_focus, gtk_window_get_focus(panel->window));
    gtk_window_set_focus(panel->window, NULL);
    gtk_widget_set_sensitive(panel->content, FALSE);
    gtk_widget_show(panel->shade);
    return G_SOURCE_REMOVE;
}

static gboolean file_progress_delete_event(GtkWidget *widget, GdkEvent *event, gpointer data) {
    (void)widget;
    (void)event;
    return ((FileProgressPanel *)data)->active > 0;
}

static gboolean file_progress_key_event(GtkWidget *widget, GdkEventKey *event, gpointer data) {
    if (!file_progress_is_blocking(GTK_WINDOW(widget))) return FALSE;
    FileProgressPanel *panel = data;
    GtkWidget *focus = gtk_window_get_focus(panel->window);
    if (panel->interactive_row && focus && gtk_widget_is_ancestor(focus, panel->interactive_row) &&
        gtk_window_propagate_key_event(panel->window, event))
        return TRUE;
    if (event->keyval == GDK_KEY_Escape && panel->interactive_cancel &&
        gtk_widget_is_sensitive(panel->interactive_cancel)) {
        gtk_button_clicked(GTK_BUTTON(panel->interactive_cancel));
        return TRUE;
    }
    if (event->state & (GDK_CONTROL_MASK | GDK_MOD1_MASK | GDK_SUPER_MASK)) return TRUE;
    switch (event->keyval) {
    case GDK_KEY_Tab:
    case GDK_KEY_ISO_Left_Tab:
    case GDK_KEY_space:
    case GDK_KEY_Return:
    case GDK_KEY_KP_Enter:
    case GDK_KEY_Up:
    case GDK_KEY_Down:
        return FALSE;
    default:
        return TRUE;
    }
}

static void file_progress_toggle(GtkToggleButton *button, gpointer data) {
    FileProgressPanel *panel = data;
    gboolean expanded = gtk_toggle_button_get_active(button);
    gtk_widget_set_visible(panel->details, expanded);
    gtk_image_set_from_icon_name(GTK_IMAGE(panel->arrow_icon),
                                 expanded ? "pan-up-symbolic" : "pan-down-symbolic",
                                 GTK_ICON_SIZE_BUTTON);
}

static gboolean file_progress_card_position(GtkOverlay *overlay, GtkWidget *child,
                                            GtkAllocation *allocation, gpointer data) {
    FileProgressPanel *panel = data;
    if (child != panel->card) return FALSE;
    int width = gtk_widget_get_allocated_width(GTK_WIDGET(overlay));
    int height = gtk_widget_get_allocated_height(GTK_WIDGET(overlay));
    int natural_height;
    allocation->width = CLAMP(width - 20, 1, 420);
    gtk_widget_get_preferred_height_for_width(child, allocation->width, NULL, &natural_height);
    allocation->height = CLAMP(height - 20, 1, natural_height);
    allocation->x = (width - allocation->width) / 2;
    allocation->y = (height - allocation->height) / 2;
    return TRUE;
}

static FileProgressPanel *file_progress_get_panel(GtkWindow *window) {
    FileProgressPanel *panel = g_object_get_data(G_OBJECT(window), "thunar-file-progress");
    if (panel) return panel;
    GtkWidget *content = gtk_bin_get_child(GTK_BIN(window));
    if (!content || gtk_widget_in_destruction(GTK_WIDGET(window))) return NULL;

    panel = g_new0(FileProgressPanel, 1);
    panel->window = window;
    panel->content = content;
    g_weak_ref_init(&panel->previous_focus, NULL);
    g_object_set_data_full(G_OBJECT(window), "thunar-file-progress", panel, file_progress_panel_free);

    GtkWidget *overlay;
    if (GTK_IS_OVERLAY(content)) {
        overlay = content;
        panel->content = gtk_bin_get_child(GTK_BIN(overlay));
    } else {
        overlay = gtk_overlay_new();
        g_object_ref(content);
        gtk_container_remove(GTK_CONTAINER(window), content);
        gtk_container_add(GTK_CONTAINER(overlay), content);
        gtk_container_add(GTK_CONTAINER(window), overlay);
        g_object_unref(content);
    }

    panel->shade = gtk_overlay_new();
    GtkWidget *background = gtk_event_box_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(background), "file-operation-shade");
    gtk_container_add(GTK_CONTAINER(panel->shade), background);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), panel->shade);

    panel->card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(panel->card), "file-operation-card");
    gtk_overlay_add_overlay(GTK_OVERLAY(panel->shade), panel->card);
    g_signal_connect(panel->shade, "get-child-position", G_CALLBACK(file_progress_card_position), panel);

    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(header), "file-operation-header");
    GtkWidget *heading = panel->heading = gtk_label_new("File operations");
    gtk_label_set_xalign(GTK_LABEL(heading), 0);
    gtk_label_set_ellipsize(GTK_LABEL(heading), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(heading), "file-operation-title");
    gtk_box_pack_start(GTK_BOX(header), heading, TRUE, TRUE, 0);
    panel->arrow = gtk_toggle_button_new();
    panel->arrow_icon = gtk_image_new_from_icon_name("pan-down-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_container_add(GTK_CONTAINER(panel->arrow), panel->arrow_icon);
    gtk_widget_set_tooltip_text(panel->arrow, "Operations in other Thunar windows");
    gtk_box_pack_end(GTK_BOX(header), panel->arrow, FALSE, FALSE, 0);
    g_signal_connect(panel->arrow, "toggled", G_CALLBACK(file_progress_toggle), panel);
    gtk_box_pack_start(GTK_BOX(panel->card), header, FALSE, FALSE, 0);

    panel->rows = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_box_pack_start(GTK_BOX(panel->card), panel->rows, FALSE, FALSE, 0);
    panel->details = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(panel->details), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(panel->details), 48);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(panel->details), 150);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(panel->details), TRUE);
    panel->other = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_add(GTK_CONTAINER(panel->details), panel->other);
    gtk_box_pack_start(GTK_BOX(panel->card), panel->details, TRUE, TRUE, 0);

    gtk_widget_show_all(panel->shade);
    gtk_widget_hide(panel->arrow);
    gtk_widget_hide(panel->details);
    gtk_widget_hide(panel->shade);
    gtk_widget_set_no_show_all(panel->shade, TRUE);
    gtk_widget_set_no_show_all(panel->details, TRUE);
    gtk_widget_set_no_show_all(panel->arrow, TRUE);
    gtk_widget_show(overlay);

    g_signal_connect(window, "destroy", G_CALLBACK(file_progress_window_destroyed), panel);
    g_signal_connect(window, "delete-event", G_CALLBACK(file_progress_delete_event), panel);
    g_signal_connect(window, "key-press-event", G_CALLBACK(file_progress_key_event), panel);
    return panel;
}

static FileProgressRow *file_progress_add(GtkWindow *origin, GtkWidget *widget, GtkWidget *fallback,
                                  const char *title, GtkWidget *bar) {
    FileProgressPanel *panel = file_progress_get_panel(origin);
    if (!panel) return NULL;

    FileProgressRow *row = g_new0(FileProgressRow, 1);
    row->panel = panel;
    row->row = widget;
    row->fallback = fallback;
    if (fallback)
        g_object_add_weak_pointer(G_OBJECT(fallback), (gpointer *)&row->fallback);
    row->bar = bar;
    row->title = g_strdup(title);
    gtk_box_pack_start(GTK_BOX(panel->rows), widget, FALSE, FALSE, 0);
    g_signal_connect(widget, "destroy", G_CALLBACK(file_progress_row_destroyed), row);
    file_progress_rows = g_list_append(file_progress_rows, row);

    if (panel->active++ == 0)
        panel->show_timer = g_timeout_add(250, file_progress_show, panel);
    file_progress_update_lists();
    return row;
}

static gboolean file_progress_embed_native(GtkWindow *origin, GtkWidget *view, GtkWidget *fallback) {
    char *title;
    g_object_get(view, "title", &title, NULL);
    gboolean embedded = file_progress_add(origin, view, fallback, title,
                                           find_descendant_by_type(view, "GtkProgressBar")) != NULL;
    g_free(title);
    return embedded;
}

static void file_progress_install(void) {
    GtkCssProvider *file_progress_css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(file_progress_css,
        ".file-operation-shade { background-color: rgba(0,0,0,0.52); }"
        ".file-operation-card:not(.usb-format-panel) { background-color: #151515; color: #ededed;"
        " border: 1px solid #555; padding: 12px; }"
        ".file-operation-card:not(.usb-format-panel) label { color: #e6e6e6; }"
        ".file-operation-card:not(.usb-format-panel) .file-operation-title { font-weight: 600; }"
        ".file-operation-card progressbar trough { min-height: 5px; background: #323232; }"
        ".file-operation-card progressbar progress { min-height: 5px; background: #d8d8d8; }",
        -1, NULL);
    GdkScreen *screen = gdk_screen_get_default();
    if (screen)
        gtk_style_context_add_provider_for_screen(screen, GTK_STYLE_PROVIDER(file_progress_css),
                                                  GTK_STYLE_PROVIDER_PRIORITY_USER);
    g_clear_object(&file_progress_css);
    g_type_set_qdata(GTK_TYPE_WINDOW, g_quark_from_static_string("thunar-diskbar-embed-progress"),
                     file_progress_embed_native);
}
