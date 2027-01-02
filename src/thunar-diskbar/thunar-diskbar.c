/*
 * thunar-diskbar.c
 * Native GTK3 redesign module for Thunar 4.20:
 *  1. Sidebar (Image 1): uppercase muted PLACES / DEVICES headers, 16px symbolic icons,
 *     and 3-line device rows with right-aligned %, 20-segment sharp monochrome white/grey
 *     block bar, and used / total GB + free GB metadata.
 *  2. IconView Selection & Multi-select (Images 1, 2, 3): unified sharp 0px #f2f2f2
 *     selection tiles with dark #1a1a1a folder silhouette + white emblem, bold #111111
 *     label, and 12x12 top-left checkbox indicator.
 *  3. Contextual Selection Action Header Bar (Image 3): [ N SELECTED ] x | Rename F2 |
 *     Copy ^C | Cut ^X | Trash DEL, toggling seamlessly with normal GtkToolbar.
 *  4. Trash & Modals (Images 4 & 5):
 *     - Delete / Trash action: moves straight to Trash (no modal) with Dunst notification.
 *     - Shift + Delete: custom monochrome DELETE PERMANENTLY modal (Image 4) + recursive
 *       erasure in worker thread.
 *     - F2 / Rename button: custom monochrome RENAME modal (Image 5) with stem selection,
 *       parent/type/size metadata, and live conflict validation.
 */

#define _GNU_SOURCE
#include <gtk/gtk.h>
#include <gdk/gdkkeysyms.h>
#include <exo/exo.h>
#include <pango/pangocairo.h>
#include <thunarx/thunarx.h>
#include <libudev.h>
#include <udisks/udisks.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COL_IS_HEADER  0
#define COL_NAME       3
#define COL_TOOLTIP    4
#define COL_FILE       5
#define COL_DEVICE     8
#define COL_CAN_EJECT  10
#define COL_GROUP      11
#define COL_BUSY       12

#define DISK_GROUP_MASK (128u | 256u | 512u)
#define GIB_DIV         (1024.0 * 1024.0 * 1024.0)
#define DISK_LABEL_X 36
#define DISK_RIGHT_PAD 12
#define DISK_MIN_BAR_WIDTH 36
#define DISK_EJECT_MIN_TARGET_WIDTH 20
#define DISK_EJECT_TARGET_HEIGHT 24
#define DISK_TITLE_FONT "JetBrainsMono Nerd Font 9"
#define DISK_TITLE_Y 8

typedef struct {
    char     path[512];
    double   ratio;
    double   used_gb;
    double   total_gb;
    double   free_gb;
    gint64   ts_usec;
    gboolean valid;
} StatCacheEntry;

#define STAT_CACHE_SLOTS    16
#define STAT_CACHE_TTL_USEC (3 * G_USEC_PER_SEC)

typedef struct {
    GtkTreeView     *tv;
    GtkCellRenderer *header_cell;
    GtkCellRenderer *icon_cell;
    GtkCellRenderer *label_cell;
} DiskbarCtx;

typedef struct {
    GtkWindow *win;
    GtkWidget *toolbar;
    GtkWidget *paned;
    GtkWidget *notebook;
    gboolean   paned_synced;
} WinCtx;

static StatCacheEntry g_cache[STAT_CACHE_SLOTS];

typedef void (*CellRenderFn)(GtkCellRenderer*, cairo_t*, GtkWidget*, const GdkRectangle*, const GdkRectangle*, GtkCellRendererState);
typedef void (*MenuItemActivateFn)(GtkMenuItem*);
static CellRenderFn       g_orig_icon_render       = NULL;
static CellRenderFn       g_orig_text_render       = NULL;
static CellRenderFn       g_orig_sc_icon_render    = NULL;
static MenuItemActivateFn g_orig_menu_item_activate = NULL;
static MenuItemActivateFn g_orig_img_item_activate  = NULL;
static void open_rename_modal(WinCtx *wctx, ThunarxFileInfo *finfo);
static void open_perm_delete_modal(WinCtx *wctx, GList *files);
static void trash_files_async(WinCtx *wctx, GList *files);
static void check_native_dialog(GtkWidget *win);

/* =========================================================================
 * Helper: Notification via notify-send / Dunst
 * ========================================================================= */
static void send_dunst_notice(const char *icon_name, const char *summary, const char *body, gboolean urgent) {
    const char *argv[12];
    int n = 0;
    argv[n++] = "notify-send";
    argv[n++] = "-a";
    argv[n++] = "Thunar";
    argv[n++] = "-u";
    argv[n++] = urgent ? "critical" : "normal";
    argv[n++] = "-t";
    argv[n++] = "3200";
    if (icon_name && *icon_name) {
        argv[n++] = "-i";
        argv[n++] = icon_name;
    }
    argv[n++] = summary;
    argv[n++] = body ? body : "";
    argv[n] = NULL;
    g_spawn_async(NULL, (gchar **)argv, NULL,
                  G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
                  NULL, NULL, NULL, NULL);
}

static void apply_pointer_cursor(GtkWidget *w, gboolean sensitive) {
    GdkWindow *gw = gtk_widget_get_window(w);
    if (!gw) return;
    GdkDisplay *disp = gtk_widget_get_display(w);
    GdkCursor *cur = gdk_cursor_new_from_name(disp, sensitive ? "pointer" : "not-allowed");
    if (cur) {
        gdk_window_set_cursor(gw, cur);
        g_object_unref(cur);
    }
}

static void on_btn_realize_or_sensitive(GtkWidget *w, GParamSpec *pspec, gpointer user_data) {
    (void)pspec; (void)user_data;
    apply_pointer_cursor(w, gtk_widget_get_sensitive(w));
}

static void wire_control_affordance(GtkWidget *btn, const char *a11y_name) {
    if (a11y_name) {
        AtkObject *atk = gtk_widget_get_accessible(btn);
        if (atk) atk_object_set_name(atk, a11y_name);
    }
    g_signal_connect(btn, "realize", G_CALLBACK(on_btn_realize_or_sensitive), NULL);
    g_signal_connect(btn, "notify::sensitive", G_CALLBACK(on_btn_realize_or_sensitive), NULL);
}

/* =========================================================================
 * Helper: Disk Queries & Sidebar Drawing (Image 1)
 * ========================================================================= */
static gboolean is_disk_iter(GtkTreeModel *model, GtkTreeIter *iter) {
    gboolean is_hdr = TRUE;
    guint grp = 0;
    gtk_tree_model_get(model, iter,
                       COL_IS_HEADER, &is_hdr,
                       COL_GROUP, &grp,
                       -1);
    return (!is_hdr && (grp & DISK_GROUP_MASK) != 0);
}

static gboolean is_header_iter(GtkTreeModel *model, GtkTreeIter *iter) {
    gboolean is_hdr = FALSE;
    gtk_tree_model_get(model, iter, COL_IS_HEADER, &is_hdr, -1);
    return is_hdr;
}

static gboolean any_row_busy(GtkTreeModel *model) {
    GtkTreeIter iter;
    if (!model || !gtk_tree_model_get_iter_first(model, &iter)) return FALSE;
    if (gtk_tree_model_get_n_columns(model) <= COL_BUSY) return FALSE;
    do {
        gboolean busy = FALSE;
        gtk_tree_model_get(model, &iter, COL_BUSY, &busy, -1);
        if (busy) return TRUE;
    } while (gtk_tree_model_iter_next(model, &iter));
    return FALSE;
}

static gboolean query_path_stats(const char *path,
                                 double     *out_ratio,
                                 double     *out_used_gb,
                                 double     *out_total_gb,
                                 double     *out_free_gb) {
    if (!path || !*path) return FALSE;
    gint64 now = g_get_monotonic_time();

    int free_slot = 0;
    gint64 oldest = G_MAXINT64;
    for (int i = 0; i < STAT_CACHE_SLOTS; i++) {
        if (g_cache[i].valid && strcmp(g_cache[i].path, path) == 0) {
            if (now - g_cache[i].ts_usec < STAT_CACHE_TTL_USEC) {
                *out_ratio    = g_cache[i].ratio;
                *out_used_gb  = g_cache[i].used_gb;
                *out_total_gb = g_cache[i].total_gb;
                *out_free_gb  = g_cache[i].free_gb;
                return TRUE;
            }
            free_slot = i;
            break;
        }
        if (!g_cache[i].valid) {
            free_slot = i;
            oldest = 0;
        } else if (g_cache[i].ts_usec < oldest) {
            oldest = g_cache[i].ts_usec;
            free_slot = i;
        }
    }

    struct statvfs st;
    if (statvfs(path, &st) != 0 || st.f_blocks == 0) return FALSE;

    double total_b = (double)st.f_blocks * (double)st.f_frsize;
    double avail_b = (double)st.f_bavail * (double)st.f_frsize;
    if (total_b <= 0.0) return FALSE;

    double used_ratio = CLAMP((total_b - avail_b) / total_b, 0.0, 1.0);
    double t_gb = total_b / GIB_DIV;
    double a_gb = avail_b / GIB_DIV;
    double u_gb = MAX(0.0, t_gb - a_gb);

    g_strlcpy(g_cache[free_slot].path, path, sizeof(g_cache[free_slot].path));
    g_cache[free_slot].ratio    = used_ratio;
    g_cache[free_slot].used_gb  = u_gb;
    g_cache[free_slot].total_gb = t_gb;
    g_cache[free_slot].free_gb  = a_gb;
    g_cache[free_slot].ts_usec  = now;
    g_cache[free_slot].valid    = TRUE;

    *out_ratio    = used_ratio;
    *out_used_gb  = u_gb;
    *out_total_gb = t_gb;
    *out_free_gb  = a_gb;
    return TRUE;
}

static gboolean get_iter_disk_stats(GtkTreeModel *model,
                                    GtkTreeIter  *iter,
                                    double       *out_ratio,
                                    double       *out_used_gb,
                                    double       *out_total_gb,
                                    double       *out_free_gb,
                                    gboolean     *out_mounted) {
    *out_ratio = 0.0; *out_used_gb = 0.0; *out_total_gb = 0.0; *out_free_gb = 0.0;
    *out_mounted = FALSE;

    GObject *file_obj = NULL;
    gtk_tree_model_get(model, iter, COL_FILE, &file_obj, -1);

    gboolean ok = FALSE;
    if (file_obj && THUNARX_IS_FILE_INFO(file_obj)) {
        GFile *loc = thunarx_file_info_get_location(THUNARX_FILE_INFO(file_obj));
        if (loc) {
            char *local_path = g_file_get_path(loc);
            if (local_path) {
                if (query_path_stats(local_path, out_ratio, out_used_gb, out_total_gb, out_free_gb)) {
                    *out_mounted = TRUE;
                    ok = TRUE;
                }
                g_free(local_path);
            }
            g_object_unref(loc);
        }
    }
    if (file_obj) g_object_unref(file_obj);
    return ok;
}

static void disk_header_data_func(GtkCellLayout   *layout,
                                  GtkCellRenderer *cell,
                                  GtkTreeModel    *model,
                                  GtkTreeIter     *iter,
                                  gpointer         user_data) {
    (void)layout; (void)user_data;
    if (!is_header_iter(model, iter)) {
        g_object_set(cell, "markup", NULL, NULL);
        gtk_cell_renderer_set_fixed_size(cell, -1, -1);
        gtk_cell_renderer_set_padding(cell, 0, 0);
        return;
    }
    char *raw = NULL;
    gtk_tree_model_get(model, iter, COL_NAME, &raw, -1);
    if (!raw) return;
    char *up = g_utf8_strup(raw, -1);
    char *esc = g_markup_escape_text(up, -1);
    gboolean is_first = (g_ascii_strcasecmp(raw, "PLACES") == 0);
    char *mk = is_first
        ? g_strdup_printf(
            "<span foreground=\"#8f8f8f\" size=\"7600\" weight=\"normal\" letter_spacing=\"1300\">%s</span>",
            esc)
        : g_strdup_printf(
            "<span size=\"6000\">&#160;</span>\n<span foreground=\"#8f8f8f\" size=\"7600\" weight=\"normal\" letter_spacing=\"1300\">%s</span>",
            esc);
    g_object_set(cell, "markup", mk, NULL);
    gtk_cell_renderer_set_fixed_size(cell, -1, -1);
    gtk_cell_renderer_set_padding(cell, 10, 5);
    g_free(mk);
    g_free(esc);
    g_free(up);
    g_free(raw);
}

static void disk_icon_align_func(GtkCellLayout   *layout,
                                 GtkCellRenderer *cell,
                                 GtkTreeModel    *model,
                                 GtkTreeIter     *iter,
                                 gpointer         user_data) {
    (void)layout; (void)user_data;
    if (is_disk_iter(model, iter)) {
        gtk_cell_renderer_set_fixed_size(cell, 22, 64);
        gtk_cell_renderer_set_alignment(cell, 0.50f, 0.0f);
        gtk_cell_renderer_set_padding(cell, 2, 4);
    } else {
        gtk_cell_renderer_set_fixed_size(cell, 20, 26);
        gtk_cell_renderer_set_alignment(cell, 0.50f, 0.50f);
        gtk_cell_renderer_set_padding(cell, 2, 0);
    }
}

static void disk_label_data_func(GtkCellLayout   *layout,
                                 GtkCellRenderer *cell,
                                 GtkTreeModel    *model,
                                 GtkTreeIter     *iter,
                                 gpointer         user_data) {
    (void)layout; (void)user_data;
    if (is_disk_iter(model, iter)) {
        double ratio = 0.0, used_gb = 0.0, total_gb = 0.0, free_gb = 0.0;
        gboolean mounted = FALSE;
        get_iter_disk_stats(model, iter, &ratio, &used_gb, &total_gb, &free_gb, &mounted);
        /* Reserve generous vertical breathing room matching Gambar 2 (~72px 1-line, ~82px 2-line wrap) */
        int row_h = (mounted && (used_gb >= 100.0 || total_gb >= 100.0 || free_gb >= 100.0)) ? 80 : 72;
        gtk_cell_renderer_set_fixed_size(cell, -1, row_h);
        gtk_cell_renderer_set_alignment(cell, 0.0f, 0.0f);
        gtk_cell_renderer_set_padding(cell, 2, 2);
        /* Empty markup: title, icon, bar, and stats are all drawn in one pixel-aligned Cairo pass */
        g_object_set(cell, "ellipsize", PANGO_ELLIPSIZE_NONE, "markup", "", NULL);
    } else if (!is_header_iter(model, iter)) {
        /* Enforce uniform 28px cell height (~32px row) across ALL Places rows with crisp 8.5pt label */
        char *raw = NULL;
        gtk_tree_model_get(model, iter, COL_NAME, &raw, -1);
        char *esc = g_markup_escape_text(raw ? raw : "", -1);
        char *mk = g_strdup_printf("<span size=\"8500\">%s</span>", esc);
        g_free(raw);
        g_free(esc);
        gtk_cell_renderer_set_fixed_size(cell, -1, 28);
        gtk_cell_renderer_set_alignment(cell, 0.0f, 0.50f);
        gtk_cell_renderer_set_padding(cell, 2, 2);
        g_object_set(cell, "markup", mk, "ellipsize", PANGO_ELLIPSIZE_NONE, NULL);
        g_free(mk);
    } else {
        gtk_cell_renderer_set_fixed_size(cell, -1, -1);
        g_object_set(cell, "markup", NULL, NULL);
    }
}

static void notify_all_rows(GtkTreeModel *model) {
    GtkTreeIter iter;
    if (!model || !gtk_tree_model_get_iter_first(model, &iter)) return;
    do {
        GtkTreePath *path = gtk_tree_model_get_path(model, &iter);
        if (path) {
            gtk_tree_model_row_changed(model, path, &iter);
            gtk_tree_path_free(path);
        }
    } while (gtk_tree_model_iter_next(model, &iter));
}

static void my_shortcuts_icon_render(GtkCellRenderer      *cell,
                                     cairo_t              *cr,
                                     GtkWidget            *widget,
                                     const GdkRectangle   *background_area,
                                     const GdkRectangle   *cell_area,
                                     GtkCellRendererState  flags) {
    if (!g_orig_sc_icon_render) return;
    if (widget && strcmp(G_OBJECT_TYPE_NAME(widget), "ThunarShortcutsView") == 0 &&
        background_area && background_area->height >= 50) {
        /* Suppress stock icon render on disk rows; Cairo draws the exact Gambar 2 horizontal [ ▬ ▪ ] icon */
        return;
    }
    g_orig_sc_icon_render(cell, cr, widget, background_area, cell_area, flags);
}

static void draw_pango_text(cairo_t    *cr,
                            GtkWidget  *w,
                            const char *text,
                            const char *font_str,
                            double      r,
                            double      g,
                            double      b,
                            int         x,
                            int         y,
                            gboolean    right_align,
                            int         right_x,
                            int         max_width) {
    PangoLayout *lo = gtk_widget_create_pango_layout(w, text);
    PangoFontDescription *fd = pango_font_description_from_string(font_str);
    pango_layout_set_font_description(lo, fd);
    if (max_width > 0) {
        pango_layout_set_width(lo, max_width * PANGO_SCALE);
        pango_layout_set_ellipsize(lo, PANGO_ELLIPSIZE_END);
    }
    int tw = 0, th = 0;
    pango_layout_get_pixel_size(lo, &tw, &th);
    int draw_x = right_align ? (right_x - tw) : x;
    cairo_save(cr);
    cairo_set_source_rgb(cr, r, g, b);
    cairo_move_to(cr, draw_x, y);
    pango_cairo_show_layout(cr, lo);
    cairo_restore(cr);
    pango_font_description_free(fd);
    g_object_unref(lo);
}

static gboolean disk_inline_eject(GtkTreeViewColumn *col) {
    return gtk_get_locale_direction() == GTK_TEXT_DIR_LTR &&
           gtk_tree_view_column_get_width(col) >= DISK_LABEL_X + DISK_RIGHT_PAD + DISK_MIN_BAR_WIDTH;
}

static void disk_eject_data_func(GtkCellLayout *layout, GtkCellRenderer *cell,
                                 GtkTreeModel *model, GtkTreeIter *iter, gpointer data) {
    (void)layout;
    gboolean can_eject = FALSE;
    gtk_tree_model_get(model, iter, COL_CAN_EJECT, &can_eject, -1);
    gtk_cell_renderer_set_visible(cell, can_eject &&
        !(is_disk_iter(model, iter) && disk_inline_eject(GTK_TREE_VIEW_COLUMN(data))));
}

static int disk_title_width(int bar_width, gboolean show_percentage) {
    return bar_width - (show_percentage ? 38 : 0);
}

typedef struct {
    GdkRectangle target;
    GdkRectangle glyph;
    int name_width;
} DiskEjectLayout;

static DiskEjectLayout disk_eject_layout(GtkWidget *widget, const char *name,
                                        int x, int row_y, int title_width) {
    PangoLayout *layout = gtk_widget_create_pango_layout(widget, name ? name : "");
    PangoFontDescription *font = pango_font_description_from_string(DISK_TITLE_FONT);
    pango_layout_set_font_description(layout, font);
    int width;
    pango_layout_get_pixel_size(layout, &width, NULL);

    /* Use the capital height of the title font so descenders in individual
       device names don't shift the icon and scaling keeps both aligned. */
    PangoRectangle cap;
    pango_layout_set_text(layout, "H", 1);
    pango_layout_get_pixel_extents(layout, &cap, NULL);
    pango_font_description_free(font);
    g_object_unref(layout);

    int height = MAX(cap.height, 1);
    int icon_width = (height * 11 + 5) / 10;
    int gap = (height * 3 + 2) / 4;
    int target_width = MAX(DISK_EJECT_MIN_TARGET_WIDTH, gap + icon_width + 3);
    int name_width = MAX(1, title_width - target_width);
    int end = x + MIN(width, name_width);
    return (DiskEjectLayout) {
        .target = { end, row_y + 3, target_width, DISK_EJECT_TARGET_HEIGHT },
        .glyph = { end + gap, row_y + DISK_TITLE_Y + cap.y, icon_width, height },
        .name_width = name_width,
    };
}

static int disk_spinner_width(void) {
    int width = 16;
    gtk_icon_size_lookup(GTK_ICON_SIZE_MENU, &width, NULL);
    return width + 6;
}

static void draw_disk_eject(cairo_t *cr, const GdkRectangle *glyph, double color) {
    int x = glyph->x;
    int y = glyph->y;
    int bar_height = MAX(1, (glyph->height + 2) / 5);
    int bar_y = y + glyph->height - bar_height;
    int triangle_base = bar_y - bar_height;
    cairo_save(cr);
    cairo_set_source_rgb(cr, color, color, color);
    cairo_move_to(cr, x, triangle_base);
    cairo_line_to(cr, x + glyph->width / 2.0, y);
    cairo_line_to(cr, x + glyph->width, triangle_base);
    cairo_close_path(cr);
    cairo_rectangle(cr, x, bar_y, glyph->width, bar_height);
    cairo_fill(cr);
    cairo_restore(cr);
}

static gboolean on_disk_eject_press(GtkWidget *widget, GdkEventButton *event, gpointer data) {
    GtkTreeView *view = GTK_TREE_VIEW(widget);
    GtkTreeViewColumn *column = data;
    GtkTreePath *path = NULL;
    if (event->button != GDK_BUTTON_PRIMARY || event->type != GDK_BUTTON_PRESS ||
        event->window != gtk_tree_view_get_bin_window(view) || !disk_inline_eject(column) ||
        !gtk_tree_view_get_path_at_pos(view, event->x, event->y, &path, NULL, NULL, NULL))
        return FALSE;

    GtkTreeModel *model = gtk_tree_view_get_model(view);
    GtkTreeIter iter;
    GdkRectangle row;
    gtk_tree_view_get_background_area(view, path, column, &row);
    gboolean is_disk = gtk_tree_model_get_iter(model, &iter, path) && is_disk_iter(model, &iter);
    gtk_tree_path_free(path);
    if (!is_disk || row.height < 50) return FALSE;

    gboolean can_eject = FALSE, busy = FALSE;
    g_autofree char *name = NULL;
    gtk_tree_model_get(model, &iter, COL_CAN_EJECT, &can_eject,
                       COL_BUSY, &busy, COL_NAME, &name, -1);
    if (!can_eject) return FALSE;

    int bar_x = row.x + DISK_LABEL_X;
    int bar_width = row.width - DISK_RIGHT_PAD - DISK_LABEL_X;
    gboolean mounted = FALSE;
    double ratio, used, total, free_gb;
    get_iter_disk_stats(model, &iter, &ratio, &used, &total, &free_gb, &mounted);
    int title_width = disk_title_width(bar_width, mounted && bar_width >= 76);
    const GdkRectangle area = disk_eject_layout(widget, name, bar_x, row.y, title_width).target;

    /* Thunar starts its normal eject action on release after a press in the
       trailing hit zone. Send it the corresponding press from the inline icon. */
    int native_zone_start = gtk_tree_view_column_get_width(column) - disk_spinner_width() - 10;
    double translated_x;
    if (!busy && event->x >= area.x && event->x < area.x + area.width &&
        event->y >= area.y && event->y < area.y + area.height)
        translated_x = row.x + row.width - 4;
    else if (event->x >= native_zone_start)
        translated_x = bar_x;
    else
        return FALSE;

    GdkEvent *translated = gdk_event_copy((GdkEvent *)event);
    translated->button.x = translated_x;
    GTK_WIDGET_GET_CLASS(widget)->button_press_event(widget, &translated->button);
    gdk_event_free(translated);
    return TRUE;
}

static gboolean on_shortcuts_view_draw_after(GtkWidget *widget, cairo_t *cr, gpointer user_data) {
    GtkTreeView *tv = GTK_TREE_VIEW(widget);
    GtkTreeModel *model = gtk_tree_view_get_model(tv);
    if (!model || gtk_tree_view_get_n_columns(tv) == 0) return FALSE;

    GtkTreeViewColumn *col = gtk_tree_view_get_column(tv, 0);
    DiskbarCtx *dctx = (DiskbarCtx *)user_data;
    if (!col || !dctx || !dctx->label_cell) return FALSE;

    GtkTreeSelection *sel = gtk_tree_view_get_selection(tv);

    GtkTreeIter iter;
    if (gtk_tree_model_get_iter_first(model, &iter)) {
        int dumped = 0;
        const char *dump_env = g_getenv("THUNAR_DISKBAR_DUMP");
        FILE *dumpf = dump_env ? fopen(dump_env, "w") : NULL;

        do {
            if (!is_disk_iter(model, &iter)) continue;

            GtkTreePath *path = gtk_tree_model_get_path(model, &iter);
            GdkRectangle bg_area = {0};
            gtk_tree_view_get_background_area(tv, path, col, &bg_area);

            int wx = 0, wy = 0;
            gtk_tree_view_convert_bin_window_to_widget_coords(tv, bg_area.x, bg_area.y, &wx, &wy);

            if (wy + bg_area.height > 0 && wy < gtk_widget_get_allocated_height(widget)) {
                double ratio = 0.0, used_gb = 0.0, total_gb = 0.0, free_gb = 0.0;
                gboolean mounted = FALSE;
                get_iter_disk_stats(model, &iter, &ratio, &used_gb, &total_gb, &free_gb, &mounted);

                char *raw_name = NULL;
                gboolean can_eject = FALSE, busy = FALSE;
                gtk_tree_model_get(model, &iter, COL_NAME, &raw_name,
                                   COL_CAN_EJECT, &can_eject, COL_BUSY, &busy, -1);

                gboolean row_sel = sel ? gtk_tree_selection_iter_is_selected(sel, &iter) : FALSE;
                gboolean inline_eject = can_eject && disk_inline_eject(col);
                int action_width = can_eject && !inline_eject ? disk_spinner_width() + 4 : 0;
                if (busy) action_width += disk_spinner_width();
                int right_edge = wx + bg_area.width - DISK_RIGHT_PAD - action_width;
                int bar_x = wx + DISK_LABEL_X;
                int bar_w = right_edge - bar_x;

                if (bar_w >= DISK_MIN_BAR_WIDTH && bg_area.height >= 50) {
                    /* 1. Crisp 14x10 horizontal [ ▬ ▪ ] drive enclosure icon (Gambar 2 exact silhouette) */
                    int ix = wx + 11;
                    int iy = wy + 10;
                    int iw = 14, ih = 10;
                    double ic = row_sel ? 0.067 : 0.784; /* #111111 selected / #c8c8c8 normal */

                    cairo_save(cr);
                    cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
                    cairo_set_source_rgb(cr, ic, ic, ic);
                    /* Crisp 1px integer walls */
                    cairo_rectangle(cr, ix, iy, iw, 1);
                    cairo_rectangle(cr, ix, iy + ih - 1, iw, 1);
                    cairo_rectangle(cr, ix, iy, 1, ih);
                    cairo_rectangle(cr, ix + iw - 1, iy, 1, ih);
                    /* Bottom-left horizontal slot bar (5x2) + bottom-right LED dot (2x2) */
                    cairo_rectangle(cr, ix + 2, iy + 5, 5, 2);
                    cairo_rectangle(cr, ix + 9, iy + 5, 2, 2);
                    cairo_fill(cr);
                    cairo_restore(cr);

                    /* 2. Line 1: left disk title ("File System" / "Data Disk") + right percentage ("34%") */
                    double nr = row_sel ? 0.067 : 0.902; /* #111111 selected / #e6e6e6 normal */
                    gboolean show_percentage = mounted && bar_w >= 76;
                    int name_width = disk_title_width(bar_w, show_percentage);
                    if (show_percentage) {
                        char pct_str[16];
                        int pct = (int)llround(ratio * 100.0);
                        g_snprintf(pct_str, sizeof(pct_str), "%d%%", pct);
                        double pr = row_sel ? 0.067 : 0.545;
                        draw_pango_text(cr, widget, pct_str, "JetBrainsMono Nerd Font 8.5",
                                        pr, pr, pr, 0, wy + 9, TRUE, right_edge, 0);
                    }
                    if (inline_eject && !busy) {
                        DiskEjectLayout eject = disk_eject_layout(widget, raw_name, bar_x, wy, name_width);
                        name_width = eject.name_width;
                        draw_disk_eject(cr, &eject.glyph, nr);
                    }
                    draw_pango_text(cr, widget, raw_name ? raw_name : "", DISK_TITLE_FONT,
                                    nr, nr, nr, bar_x, wy + DISK_TITLE_Y, FALSE, 0, name_width);

                    /* Shorter rows use fewer blocks to keep the gaps legible. */
                    const int n_segs = CLAMP((bar_w + 2) / 5, 2, 20);
                    int seg_w = (bar_w - (n_segs - 1) * 2) / n_segs;
                    int seg_h = 6;
                    int bar_y = wy + 29;
                    /* Match the first nonzero value in the one-decimal usage label. */
                    int filled = mounted && used_gb >= 0.05
                        ? CLAMP((int)llround(ratio * n_segs), 1, n_segs) : 0;

                    cairo_save(cr);
                    cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
                    for (int s = 0; s < n_segs; s++) {
                        int sx = bar_x + (int)llround((double)s * (double)(bar_w - seg_w) / (double)(n_segs - 1));
                        if (s < filled) {
                            if (row_sel) cairo_set_source_rgb(cr, 0.067, 0.067, 0.067);
                            else         cairo_set_source_rgb(cr, 0.941, 0.941, 0.941);
                        } else {
                            if (row_sel) cairo_set_source_rgb(cr, 0.720, 0.720, 0.720);
                            else         cairo_set_source_rgb(cr, 0.165, 0.165, 0.165);
                        }
                        cairo_rectangle(cr, sx, bar_y, seg_w, seg_h);
                        cairo_fill(cr);
                    }
                    cairo_restore(cr);

                    /* 4. Line 3: generous 8px gap below bar; single-line when wide enough, 2-column flex wrap like Gambar 2 when tight */
                    double tr = row_sel ? 0.200 : 0.545;
                    int stats_y = wy + 42;
                    if (mounted) {
                        char used_str[48], free_str[48];
                        g_snprintf(used_str, sizeof(used_str), "%.1f / %.1f GB", used_gb, total_gb);
                        g_snprintf(free_str, sizeof(free_str), "%.1f GB free", free_gb);

                        PangoLayout *lo_u = gtk_widget_create_pango_layout(widget, used_str);
                        PangoLayout *lo_f = gtk_widget_create_pango_layout(widget, free_str);
                        PangoFontDescription *sfd = pango_font_description_from_string("JetBrainsMono Nerd Font 7.4");
                        pango_layout_set_font_description(lo_u, sfd);
                        pango_layout_set_font_description(lo_f, sfd);

                        int uw = 0, uh = 0, fw = 0, fh = 0;
                        pango_layout_get_pixel_size(lo_u, &uw, &uh);
                        pango_layout_get_pixel_size(lo_f, &fw, &fh);

                        cairo_save(cr);
                        cairo_set_source_rgb(cr, tr, tr, tr);
                        if (uw + 6 + fw <= bar_w) {
                            cairo_move_to(cr, bar_x, stats_y);
                            pango_cairo_show_layout(cr, lo_u);
                            cairo_move_to(cr, right_edge - fw, stats_y);
                            pango_cairo_show_layout(cr, lo_f);
                        } else {
                            int left_col_w = ((bar_w - 8) * 56) / 100;
                            int right_col_w = bar_w - 8 - left_col_w;
                            pango_layout_set_width(lo_u, left_col_w * PANGO_SCALE);
                            pango_layout_set_wrap(lo_u, PANGO_WRAP_WORD_CHAR);
                            pango_layout_set_ellipsize(lo_u, PANGO_ELLIPSIZE_END);
                            pango_layout_set_height(lo_u, -2);
                            pango_layout_set_width(lo_f, right_col_w * PANGO_SCALE);
                            pango_layout_set_wrap(lo_f, PANGO_WRAP_WORD_CHAR);
                            pango_layout_set_ellipsize(lo_f, PANGO_ELLIPSIZE_END);
                            pango_layout_set_height(lo_f, -2);

                            cairo_move_to(cr, bar_x, stats_y);
                            pango_cairo_show_layout(cr, lo_u);
                            cairo_move_to(cr, bar_x + left_col_w + 8, stats_y);
                            pango_cairo_show_layout(cr, lo_f);
                        }
                        cairo_restore(cr);

                        pango_font_description_free(sfd);
                        g_object_unref(lo_u);
                        g_object_unref(lo_f);
                    } else {
                        draw_pango_text(cr, widget, "Unmounted", "JetBrainsMono Nerd Font 7.8",
                                        tr, tr, tr, bar_x, stats_y, FALSE, 0, bar_w);
                    }

                    if (dumpf) {
                        fprintf(dumpf,
                                "DRAWN disk=%s ratio=%.3f used=%.1f total=%.1f free=%.1f bar=(%d,%d,%d,%d) row_h=%d\n",
                                raw_name ? raw_name : "", ratio, used_gb, total_gb, free_gb,
                                bar_x, bar_y, bar_w, seg_h, bg_area.height);
                        dumped++;
                    }
                }
                g_free(raw_name);
            }
            gtk_tree_path_free(path);
        } while (gtk_tree_model_iter_next(model, &iter));

        if (dumpf) {
            fflush(dumpf);
            fclose(dumpf);
            if (dumped > 0) g_unsetenv("THUNAR_DISKBAR_DUMP");
        }
    }

    return FALSE;
}

static void attach_to_shortcuts_view(GtkWidget *w) {
    if (g_object_get_data(G_OBJECT(w), "thunar-diskbar-attached")) return;

    GtkTreeView *tv = GTK_TREE_VIEW(w);
    GtkTreeModel *model = gtk_tree_view_get_model(tv);
    if (!model || gtk_tree_view_get_n_columns(tv) == 0) return;
    if (any_row_busy(model)) return;

    GtkTreeViewColumn *col = gtk_tree_view_get_column(tv, 0);
    GList *cells = gtk_cell_layout_get_cells(GTK_CELL_LAYOUT(col));
    GtkCellRenderer *header_cell = g_list_nth_data(cells, 0);
    GtkCellRenderer *icon_cell   = g_list_nth_data(cells, 2);
    GtkCellRenderer *label_cell  = g_list_nth_data(cells, 3);
    /* The custom disk row owns its eject glyph. Keep the native renderer for
       layouts where the inline label has no room. */
    for (GList *it = cells; it; it = it->next) {
        GtkCellRenderer *renderer = it->data;
        g_autofree char *icon = NULL;
        if (GTK_IS_CELL_RENDERER_PIXBUF(renderer))
            g_object_get(renderer, "icon-name", &icon, NULL);
        if (GTK_IS_CELL_RENDERER_SPINNER(renderer) || g_strcmp0(icon, "media-eject-symbolic") == 0) {
            gtk_cell_renderer_set_alignment(renderer, 0.5f, 0.0f);
            gtk_cell_renderer_set_padding(renderer, 0, 7);
        }
        if (g_strcmp0(icon, "media-eject-symbolic") == 0)
            gtk_cell_layout_set_cell_data_func(GTK_CELL_LAYOUT(col), renderer,
                                               disk_eject_data_func, col, NULL);
    }
    g_list_free(cells);
    if (!label_cell || !GTK_IS_CELL_RENDERER_TEXT(label_cell)) return;

    DiskbarCtx *dctx = g_new0(DiskbarCtx, 1);
    dctx->tv          = tv;
    dctx->header_cell = header_cell;
    dctx->icon_cell   = icon_cell;
    dctx->label_cell  = label_cell;

    g_object_set_data_full(G_OBJECT(w), "thunar-diskbar-attached", dctx, g_free);

    if (header_cell && GTK_IS_CELL_RENDERER_TEXT(header_cell)) {
        gtk_cell_layout_set_cell_data_func(GTK_CELL_LAYOUT(col), header_cell, disk_header_data_func, dctx, NULL);
    }
    if (icon_cell) {
        GtkCellRendererClass *iklass = GTK_CELL_RENDERER_GET_CLASS(icon_cell);
        if (iklass->render != my_shortcuts_icon_render) {
            g_orig_sc_icon_render = iklass->render;
            iklass->render = my_shortcuts_icon_render;
        }
        gtk_cell_layout_set_cell_data_func(GTK_CELL_LAYOUT(col), icon_cell, disk_icon_align_func, dctx, NULL);
    }
    gtk_cell_layout_set_cell_data_func(GTK_CELL_LAYOUT(col), label_cell, disk_label_data_func, dctx, NULL);

    g_signal_connect(w, "button-press-event", G_CALLBACK(on_disk_eject_press), col);
    g_signal_connect_after(w, "draw", G_CALLBACK(on_shortcuts_view_draw_after), dctx);
    notify_all_rows(model);
    gtk_tree_view_column_queue_resize(col);
    gtk_tree_view_columns_autosize(tv);
    gtk_widget_queue_resize(w);
    gtk_widget_queue_draw(w);
}

/* =========================================================================
 * Main ExoIconView Unified Square Selected-Tile Rendering (Images 1, 2, 3)
 * ========================================================================= */
static void my_icon_render(GtkCellRenderer      *cell,
                           cairo_t              *cr,
                           GtkWidget            *widget,
                           const GdkRectangle   *background_area,
                           const GdkRectangle   *cell_area,
                           GtkCellRendererState  flags) {
    if (!g_orig_icon_render) return;

    gboolean is_exo = widget && strcmp(G_OBJECT_TYPE_NAME(widget), "ExoIconView") == 0;
    if (!is_exo || !(flags & GTK_CELL_RENDERER_SELECTED)) {
        g_orig_icon_render(cell, cr, widget, background_area, cell_area, flags);
        return;
    }

    /* Unified sharp 0px #f2f2f2 square tile covering icon + top-left checkbox + bottom label bridge */
    int tile_w = MAX(background_area->width, 96);
    int tile_x = background_area->x + (background_area->width - tile_w) / 2;
    int tile_y = background_area->y;
    int tile_h = background_area->height + 6;

    cairo_save(cr);
    cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
    cairo_set_source_rgb(cr, 0.949, 0.949, 0.949); /* #f2f2f2 */
    cairo_rectangle(cr, tile_x, tile_y, tile_w, tile_h);
    cairo_fill(cr);
    cairo_restore(cr);

    int cw = MAX(1, cell_area->width);
    int ch = MAX(1, cell_area->height);

    cairo_surface_t *img = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, cw, ch);
    cairo_t *icr = cairo_create(img);
    GdkRectangle local_bg   = { 0, 0, cw, ch };
    GdkRectangle local_cell = { 0, 0, cw, ch };
    g_orig_icon_render(cell, icr, widget, &local_bg, &local_cell,
                       (GtkCellRendererState)(flags & ~GTK_CELL_RENDERER_SELECTED));
    cairo_destroy(icr);

    cairo_surface_flush(img);
    int stride = cairo_image_surface_get_stride(img);
    unsigned char *data = cairo_image_surface_get_data(img);

    for (int y = 0; y < ch; y++) {
        uint32_t *row = (uint32_t *)(data + y * stride);
        for (int x = 0; x < cw; x++) {
            uint32_t px = row[x];
            uint32_t a = (px >> 24) & 0xff;
            if (a == 0) continue;
            uint32_t r = (px >> 16) & 0xff;
            uint32_t g = (px >> 8)  & 0xff;
            uint32_t b =  px        & 0xff;
            uint32_t ur = MIN(255u, (r * 255u) / a);
            uint32_t ug = MIN(255u, (g * 255u) / a);
            uint32_t ub = MIN(255u, (b * 255u) / a);
            uint32_t mx = MAX(ur, MAX(ug, ub));
            uint32_t mn = MIN(ur, MIN(ug, ub));
            if ((mx - mn) < 28) {
                uint32_t lum = (ur * 30 + ug * 59 + ub * 11) / 100;
                uint32_t nv;
                if (lum >= 240) {
                    /* Preserve bright white emblem / document highlights against dark silhouette */
                    nv = 242;
                } else if (lum < 68) {
                    /* Dark folder inner emblem -> crisp #f2f2f2 on #1a1a1a body */
                    nv = 242;
                } else if (lum < 122) {
                    /* Folder tab -> #5c5c5c */
                    nv = 92;
                } else if (lum < 192) {
                    /* Folder front body -> #1a1a1a */
                    nv = 26;
                } else {
                    /* Light paper edge -> #707070 */
                    nv = 112;
                }
                uint32_t pr = (nv * a) / 255u;
                row[x] = (a << 24) | (pr << 16) | (pr << 8) | pr;
            }
        }
    }
    cairo_surface_mark_dirty(img);

    cairo_save(cr);
    cairo_set_source_surface(cr, img, cell_area->x, cell_area->y);
    cairo_paint(cr);
    cairo_surface_destroy(img);
    cairo_restore(cr);
}

static void my_text_render(GtkCellRenderer      *cell,
                           cairo_t              *cr,
                           GtkWidget            *widget,
                           const GdkRectangle   *background_area,
                           const GdkRectangle   *cell_area,
                           GtkCellRendererState  flags) {
    if (!g_orig_text_render) return;
    gboolean is_exo = widget && strcmp(G_OBJECT_TYPE_NAME(widget), "ExoIconView") == 0;
    if (is_exo && (flags & GTK_CELL_RENDERER_SELECTED)) {
        /* Draw sharp 0px #f2f2f2 label block seamlessly matching icon tile width (NO rounded pill!) */
        int tile_w = MAX(background_area->width, 96);
        int tile_x = background_area->x + (background_area->width - tile_w) / 2;
        cairo_save(cr);
        cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
        cairo_set_source_rgb(cr, 0.949, 0.949, 0.949); /* #f2f2f2 */
        cairo_rectangle(cr, tile_x, background_area->y - 2, tile_w, background_area->height + 6);
        cairo_fill(cr);
        cairo_restore(cr);

        GdkRGBA dark = { 0.067, 0.067, 0.067, 1.0 };
        g_object_set(cell, "foreground-rgba", &dark, "weight", PANGO_WEIGHT_BOLD, NULL);
        /* Pass unselected flags so ExoIconView does NOT paint its built-in rounded selection pill */
        g_orig_text_render(cell, cr, widget, background_area, cell_area,
                           (GtkCellRendererState)(flags & ~GTK_CELL_RENDERER_SELECTED));
        g_object_set(cell, "foreground-set", FALSE, "weight-set", FALSE, NULL);
        return;
    }
    g_orig_text_render(cell, cr, widget, background_area, cell_area, flags);
}

static void hook_exo_icon_view_renderers(GtkWidget *exo) {
    if (g_object_get_data(G_OBJECT(exo), "thunar-exo-hooked")) return;
    int aw = gtk_widget_get_allocated_width(exo);
    int ah = gtk_widget_get_allocated_height(exo);
    if (aw < 20 || ah < 20) return;

    GtkTreeModel *m = exo_icon_view_get_model(EXO_ICON_VIEW(exo));
    if (!m) return;
    GtkTreeIter it;
    if (!gtk_tree_model_get_iter_first(m, &it)) return;

    for (int y = 4; y < MIN(ah, 260) && (!g_orig_icon_render || !g_orig_text_render); y += 6) {
        for (int x = 4; x < MIN(aw, 260) && (!g_orig_icon_render || !g_orig_text_render); x += 6) {
            GtkTreePath *p = NULL;
            GtkCellRenderer *c = NULL;
            if (exo_icon_view_get_item_at_pos(EXO_ICON_VIEW(exo), x, y, &p, &c)) {
                if (c) {
                    const char *tn = G_OBJECT_TYPE_NAME(c);
                    GtkCellRendererClass *klass = GTK_CELL_RENDERER_GET_CLASS(c);
                    if (strcmp(tn, "ThunarIconRenderer") == 0) {
                        if (g_object_class_find_property(G_OBJECT_GET_CLASS(c), "follow-state")) {
                            g_object_set(c, "follow-state", FALSE, NULL);
                        }
                        if (klass->render != my_icon_render) {
                            g_orig_icon_render = klass->render;
                            klass->render = my_icon_render;
                        }
                    } else if (strcmp(tn, "ThunarTextRenderer") == 0 && klass->render != my_text_render) {
                        g_orig_text_render = klass->render;
                        klass->render = my_text_render;
                    }
                }
                if (p) gtk_tree_path_free(p);
            }
        }
    }

    if (g_orig_icon_render || g_orig_text_render) {
        g_object_set_data(G_OBJECT(exo), "thunar-exo-hooked", GINT_TO_POINTER(1));
        gtk_widget_queue_draw(exo);
    }
}

/* =========================================================================
 * Helper: Active Selection Query & Native Clipboard Copy / Cut
 * ========================================================================= */
static GtkWidget *find_descendant_by_type(GtkWidget *root, const char *type_name) {
    if (!root) return NULL;
    if (strcmp(G_OBJECT_TYPE_NAME(root), type_name) == 0) return root;
    if (GTK_IS_CONTAINER(root)) {
        GList *ch = gtk_container_get_children(GTK_CONTAINER(root));
        for (GList *l = ch; l; l = l->next) {
            GtkWidget *found = find_descendant_by_type(GTK_WIDGET(l->data), type_name);
            if (found) {
                g_list_free(ch);
                return found;
            }
        }
        g_list_free(ch);
    }
    return NULL;
}

static GtkWidget *get_active_standard_view(WinCtx *wctx) {
    if (!wctx || !wctx->notebook || !GTK_IS_NOTEBOOK(wctx->notebook)) return NULL;
    int pg = gtk_notebook_get_current_page(GTK_NOTEBOOK(wctx->notebook));
    if (pg < 0) return NULL;
    return gtk_notebook_get_nth_page(GTK_NOTEBOOK(wctx->notebook), pg);
}

static GList *get_selected_files_copy(WinCtx *wctx) {
    GtkWidget *sv = get_active_standard_view(wctx);
    if (!sv) return NULL;
    GList *files = NULL;
    if (g_object_class_find_property(G_OBJECT_GET_CLASS(sv), "selected-files")) {
        g_object_get(sv, "selected-files", &files, NULL);
    }
    if (!files) return NULL;
    return thunarx_file_info_list_copy(files);
}

#include "clipboard-image.h"
#include "file-progress.h"
#include "usb-format.h"

/* =========================================================================
 * Trash (No Modal -> Dunst Notice) & Permanent Delete Worker Threads
 * ========================================================================= */
typedef struct {
    GList    *gfiles;
    char     *first_name;
    int       count;
    gboolean  permanent;
    gboolean  all_dirs;
    gboolean  all_files;
    GtkWidget *progress;
    GCancellable *cancellable;
} FileOpJob;

static gboolean delete_recursive_sync(GFile *file, GCancellable *cancellable, GError **error) {
    GFileInfo *info = g_file_query_info(file, G_FILE_ATTRIBUTE_STANDARD_TYPE,
                                        G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, cancellable, error);
    if (!info) return FALSE;
    GFileType ft = g_file_info_get_file_type(info);
    g_object_unref(info);

    if (ft == G_FILE_TYPE_DIRECTORY) {
        GFileEnumerator *en = g_file_enumerate_children(file, G_FILE_ATTRIBUTE_STANDARD_NAME,
                                                        G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, cancellable, error);
        if (!en) return FALSE;
        GFileInfo *ci = NULL;
        while ((ci = g_file_enumerator_next_file(en, cancellable, error)) != NULL) {
            GFile *child = g_file_get_child(file, g_file_info_get_name(ci));
            gboolean ok = delete_recursive_sync(child, cancellable, error);
            g_object_unref(child);
            g_object_unref(ci);
            if (!ok) {
                g_object_unref(en);
                return FALSE;
            }
        }
        g_object_unref(en);
        if (error && *error) return FALSE;
    }
    return g_file_delete(file, cancellable, error);
}

typedef struct {
    gboolean  permanent;
    int       done_cnt;
    int       fail_cnt;
    char     *first_name;
    char     *err_msg;
    gboolean  all_dirs;
    GtkWidget *progress;
} FileOpResult;

static gboolean on_file_op_finished_idle(gpointer data) {
    FileOpResult *res = (FileOpResult *)data;
    if (res->progress) {
        gtk_widget_destroy(res->progress);
        g_object_unref(res->progress);
    }
    if (res->fail_cnt > 0) {
        char body[256];
        g_snprintf(body, sizeof(body), "%d item failed: %s", res->fail_cnt,
                   res->err_msg ? res->err_msg : "Permission or I/O error");
        send_dunst_notice("dialog-error-symbolic",
                          res->permanent ? "Permanent Delete Failed" : "Move to Trash Failed",
                          body, TRUE);
    } else if (res->done_cnt > 0) {
        char body[256];
        if (res->done_cnt == 1) {
            g_snprintf(body, sizeof(body),
                       res->permanent ? "'%s' permanently erased" : "'%s' moved to Trash",
                       res->first_name ? res->first_name : "Item");
        } else {
            const char *noun = res->all_dirs ? "folders" : "items";
            g_snprintf(body, sizeof(body),
                       res->permanent ? "%d %s permanently erased" : "%d %s moved to Trash",
                       res->done_cnt, noun);
        }
        send_dunst_notice("user-trash-symbolic",
                          res->permanent ? "Deleted Permanently" : "Moved to Trash",
                          body, FALSE);
    }
    g_free(res->first_name);
    g_free(res->err_msg);
    g_free(res);
    return G_SOURCE_REMOVE;
}

static gpointer file_op_worker(gpointer data) {
    FileOpJob *job = (FileOpJob *)data;
    FileOpResult *res = g_new0(FileOpResult, 1);
    res->permanent  = job->permanent;
    res->all_dirs   = job->all_dirs;
    res->first_name = g_strdup(job->first_name);
    res->progress = job->progress;

    for (GList *l = job->gfiles; l; l = l->next) {
        GFile *gf = G_FILE(l->data);
        GError *err = NULL;
        gboolean ok = job->permanent
            ? delete_recursive_sync(gf, job->cancellable, &err)
            : g_file_trash(gf, job->cancellable, &err);
        if (g_error_matches(err, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
            g_clear_error(&err);
            break;
        }
        if (ok) {
            res->done_cnt++;
        } else {
            res->fail_cnt++;
            if (!res->err_msg && err) res->err_msg = g_strdup(err->message);
            if (err) g_error_free(err);
        }
    }

    g_list_free_full(job->gfiles, g_object_unref);
    g_free(job->first_name);
    g_object_unref(job->cancellable);
    g_free(job);
    g_idle_add(on_file_op_finished_idle, res);
    return NULL;
}

static gboolean is_inside_trash(GList *files) {
    if (!files) return FALSE;
    ThunarxFileInfo *fi = THUNARX_FILE_INFO(files->data);
    char *uri = thunarx_file_info_get_uri(fi);
    gboolean in_trash = (uri && g_str_has_prefix(uri, "trash:///"));
    g_free(uri);
    return in_trash;
}

static void cancel_file_op(GtkButton *button, gpointer data) {
    (void)data;
    g_cancellable_cancel(g_object_get_data(G_OBJECT(button), "thunar-delete-cancellable"));
    gtk_widget_set_sensitive(GTK_WIDGET(button), FALSE);
}

static gboolean pulse_file_op(gpointer data) {
    gtk_progress_bar_pulse(GTK_PROGRESS_BAR(data));
    return G_SOURCE_CONTINUE;
}

static void start_file_op(GtkWindow *owner, GList *files, gboolean permanent) {
    if (!files) return;
    FileOpJob *job = g_new0(FileOpJob, 1);
    job->permanent = permanent;
    job->all_dirs  = TRUE;
    job->all_files = TRUE;

    for (GList *l = files; l; l = l->next) {
        ThunarxFileInfo *fi = THUNARX_FILE_INFO(l->data);
        GFile *loc = thunarx_file_info_get_location(fi);
        if (!loc) continue;
        if (!job->first_name) job->first_name = thunarx_file_info_get_name(fi);
        if (thunarx_file_info_is_directory(fi)) job->all_files = FALSE;
        else job->all_dirs = FALSE;
        job->gfiles = g_list_append(job->gfiles, loc);
        job->count++;
    }
    if (job->count == 0) {
        g_free(job->first_name);
        g_free(job);
        return;
    }
    job->cancellable = g_cancellable_new();
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget *summary = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    const char *title = permanent ? "Deleting permanently" : "Moving to Trash";
    char *message = job->count == 1 ? g_strdup_printf("%s · %s", title, job->first_name)
                                    : g_strdup_printf("%s · %d items", title, job->count);
    GtkWidget *label = gtk_label_new(message);
    gtk_label_set_xalign(GTK_LABEL(label), 0);
    gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(summary), label, TRUE, TRUE, 0);
    GtkWidget *cancel = gtk_button_new_from_icon_name("media-playback-stop-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(cancel, "Cancel operation");
    g_object_set_data_full(G_OBJECT(cancel), "thunar-delete-cancellable",
                           g_object_ref(job->cancellable), g_object_unref);
    g_signal_connect(cancel, "clicked", G_CALLBACK(cancel_file_op), NULL);
    gtk_box_pack_end(GTK_BOX(summary), cancel, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), summary, FALSE, FALSE, 0);
    GtkWidget *bar = gtk_progress_bar_new();
    gtk_box_pack_start(GTK_BOX(row), bar, FALSE, FALSE, 0);
    g_object_ref_sink(row);
    FileProgressRow *progress = file_progress_add(owner, row, NULL, message, bar);
    if (progress) {
        job->progress = row;
        progress->pulse_timer = g_timeout_add(100, pulse_file_op, bar);
        gtk_widget_show_all(row);
    } else {
        gtk_widget_destroy(row);
        g_object_unref(row);
    }
    g_free(message);
    GThread *th = g_thread_new("thunar-fileop", file_op_worker, job);
    g_thread_unref(th);
}

static void trash_files_async(WinCtx *wctx, GList *files) {
    if (!files) return;
    if (is_inside_trash(files)) {
        open_perm_delete_modal(wctx, files);
        return;
    }
    start_file_op(wctx->win, files, FALSE);
}

/* =========================================================================
 * Custom Modal Dialog 1: DELETE PERMANENTLY (Image 4)
 * ========================================================================= */
typedef struct {
    GtkWidget *modal;
    GList     *files;
} PermDelCtx;

static void on_command_modal_destroy(GtkWidget *modal, GtkWindow *owner) {
    if (g_object_get_data(G_OBJECT(owner), "thunar-command-modal") == modal)
        g_object_set_data(G_OBJECT(owner), "thunar-command-modal", NULL);
}

static gboolean command_modal_is_open(GtkWindow *owner) {
    return g_object_get_data(G_OBJECT(owner), "thunar-command-modal") != NULL;
}

static void configure_command_modal(GtkWindow *modal, GtkWindow *owner) {
    gtk_window_set_transient_for(modal, owner);
    gtk_window_set_destroy_with_parent(modal, TRUE);
    gtk_window_group_add_window(gtk_window_get_group(owner), modal);
    gtk_window_set_modal(modal, TRUE);
    g_object_set_data(G_OBJECT(owner), "thunar-command-modal", modal);
    g_signal_connect_object(modal, "destroy", G_CALLBACK(on_command_modal_destroy), owner, 0);
}

static void on_perm_del_destroy(GtkWidget *w, gpointer data) {
    (void)w;
    PermDelCtx *ctx = (PermDelCtx *)data;
    if (ctx->files) thunarx_file_info_list_free(ctx->files);
    g_free(ctx);
}

static void on_perm_del_cancel(GtkWidget *w, gpointer data) {
    (void)w;
    PermDelCtx *ctx = (PermDelCtx *)data;
    gtk_widget_destroy(ctx->modal);
}

static void on_perm_del_confirm(GtkWidget *w, gpointer data) {
    (void)w;
    PermDelCtx *ctx = (PermDelCtx *)data;
    GList *files = ctx->files;
    ctx->files = NULL;
    GtkWindow *owner = gtk_window_get_transient_for(GTK_WINDOW(ctx->modal));
    start_file_op(owner, files, TRUE);
    gtk_widget_destroy(ctx->modal);
    thunarx_file_info_list_free(files);
}

static gboolean on_perm_del_key(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    PermDelCtx *ctx = (PermDelCtx *)data;
    if (ev->keyval == GDK_KEY_Escape) {
        on_perm_del_cancel(NULL, ctx);
        return TRUE;
    }
    if (ev->keyval == GDK_KEY_Return || ev->keyval == GDK_KEY_KP_Enter) {
        on_perm_del_confirm(NULL, ctx);
        return TRUE;
    }
    return FALSE;
}

static void open_perm_delete_modal(WinCtx *wctx, GList *files) {
    if (!wctx || !files || command_modal_is_open(wctx->win) || file_progress_is_blocking(wctx->win)) return;

    PermDelCtx *ctx = g_new0(PermDelCtx, 1);
    ctx->files = thunarx_file_info_list_copy(files);

    int count = 0;
    gboolean all_dirs = TRUE, all_files = TRUE;
    for (GList *l = ctx->files; l; l = l->next) {
        count++;
        if (thunarx_file_info_is_directory(THUNARX_FILE_INFO(l->data))) all_files = FALSE;
        else all_dirs = FALSE;
    }

    GtkWidget *modal = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    ctx->modal = modal;
    gtk_window_set_title(GTK_WINDOW(modal), "Delete Permanently");
    configure_command_modal(GTK_WINDOW(modal), wctx->win);
    gtk_window_set_resizable(GTK_WINDOW(modal), FALSE);
    gtk_window_set_decorated(GTK_WINDOW(modal), FALSE);
    gtk_window_set_position(GTK_WINDOW(modal), GTK_WIN_POS_CENTER_ON_PARENT);
    gtk_widget_set_size_request(modal, 380, -1);
    gtk_style_context_add_class(gtk_widget_get_style_context(modal), "thunar-custom-modal");

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(modal), root);

    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(hdr), "tcm-header");
    GtkWidget *hico = gtk_image_new_from_icon_name("user-trash-symbolic", GTK_ICON_SIZE_MENU);
    GtkWidget *htitle = gtk_label_new("DELETE PERMANENTLY");
    gtk_widget_set_halign(htitle, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(htitle), "tcm-title");
    GtkWidget *hesc = gtk_button_new_with_label("ESC");
    gtk_style_context_add_class(gtk_widget_get_style_context(hesc), "tcm-esc");
    gtk_widget_set_can_focus(hesc, FALSE);
    wire_control_affordance(hesc, "Cancel permanent deletion");
    gtk_box_pack_start(GTK_BOX(hdr), hico, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hdr), htitle, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(hdr), hesc, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), hdr, FALSE, FALSE, 0);

    GtkWidget *body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_style_context_add_class(gtk_widget_get_style_context(body), "tcm-body");

    char summary[256];
    const char *noun = (count == 1)
        ? (all_dirs ? "folder" : "file")
        : (all_dirs ? "folders" : (all_files ? "files" : "items"));
    g_snprintf(summary, sizeof(summary), "%d %s will be permanently deleted.", count, noun);
    GtkWidget *msg = gtk_label_new(summary);
    gtk_widget_set_halign(msg, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(msg), "tcm-msg");
    gtk_box_pack_start(GTK_BOX(body), msg, FALSE, FALSE, 0);

    GtkWidget *list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(list_box), "tcm-list-frame");

    int shown = 0;
    for (GList *l = ctx->files; l && shown < 7; l = l->next, shown++) {
        ThunarxFileInfo *fi = THUNARX_FILE_INFO(l->data);
        char *nm = thunarx_file_info_get_name(fi);
        gboolean is_dir = thunarx_file_info_is_directory(fi);
        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        GtkWidget *rico = gtk_image_new_from_icon_name(is_dir ? "folder-symbolic" : "text-x-generic-symbolic", GTK_ICON_SIZE_MENU);
        GtkWidget *rlbl = gtk_label_new(nm ? nm : "");
        gtk_label_set_ellipsize(GTK_LABEL(rlbl), PANGO_ELLIPSIZE_MIDDLE);
        gtk_label_set_max_width_chars(GTK_LABEL(rlbl), 38);
        gtk_widget_set_halign(rlbl, GTK_ALIGN_START);
        gtk_style_context_add_class(gtk_widget_get_style_context(rlbl), "tcm-list-item");
        gtk_box_pack_start(GTK_BOX(row), rico, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(row), rlbl, TRUE, TRUE, 0);
        gtk_box_pack_start(GTK_BOX(list_box), row, FALSE, FALSE, 0);
        g_free(nm);
    }
    if (count > 7) {
        char more[64];
        g_snprintf(more, sizeof(more), "+%d more items...", count - 7);
        GtkWidget *mlbl = gtk_label_new(more);
        gtk_widget_set_halign(mlbl, GTK_ALIGN_START);
        gtk_style_context_add_class(gtk_widget_get_style_context(mlbl), "tcm-sub");
        gtk_box_pack_start(GTK_BOX(list_box), mlbl, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(body), list_box, FALSE, FALSE, 0);

    GtkWidget *sub = gtk_label_new("Permanent deletion bypasses Trash and cannot be undone.");
    gtk_widget_set_halign(sub, GTK_ALIGN_START);
    gtk_label_set_line_wrap(GTK_LABEL(sub), TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(sub), "tcm-sub");
    gtk_box_pack_start(GTK_BOX(body), sub, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), body, FALSE, FALSE, 0);

    GtkWidget *ftr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(ftr), "tcm-footer");
    GtkWidget *kcap = gtk_label_new("ENTER");
    gtk_style_context_add_class(gtk_widget_get_style_context(kcap), "tcm-keycap");
    GtkWidget *khint = gtk_label_new("Confirm");
    gtk_style_context_add_class(gtk_widget_get_style_context(khint), "tcm-hint");

    GtkWidget *cancel_btn = gtk_button_new_with_label("Cancel");
    gtk_style_context_add_class(gtk_widget_get_style_context(cancel_btn), "tcm-cancel");
    wire_control_affordance(cancel_btn, "Cancel");

    GtkWidget *del_btn = gtk_button_new_with_label("Delete Permanently");
    gtk_style_context_add_class(gtk_widget_get_style_context(del_btn), "tcm-primary");
    wire_control_affordance(del_btn, "Delete Permanently");

    gtk_box_pack_start(GTK_BOX(ftr), kcap, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ftr), khint, FALSE, FALSE, 4);
    gtk_box_pack_end(GTK_BOX(ftr), del_btn, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(ftr), cancel_btn, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(root), ftr, FALSE, FALSE, 0);

    g_signal_connect(hesc, "clicked", G_CALLBACK(on_perm_del_cancel), ctx);
    g_signal_connect(cancel_btn, "clicked", G_CALLBACK(on_perm_del_cancel), ctx);
    g_signal_connect(del_btn, "clicked", G_CALLBACK(on_perm_del_confirm), ctx);
    g_signal_connect(modal, "key-press-event", G_CALLBACK(on_perm_del_key), ctx);
    g_signal_connect(modal, "destroy", G_CALLBACK(on_perm_del_destroy), ctx);

    gtk_widget_show_all(modal);
    gtk_widget_grab_focus(del_btn);
}

/* =========================================================================
 * Custom Modal Dialog 2: RENAME (Image 5)
 * ========================================================================= */
typedef struct {
    GtkWidget       *modal;
    GtkWidget       *entry;
    GtkWidget       *err_lbl;
    GtkWidget       *rename_btn;
    ThunarxFileInfo *finfo;
    GFile           *gfile;
    GFile           *parent;
    char            *orig_name;
} RenameCtx;

static void format_human_size(goffset bytes, gboolean is_dir, char *buf, size_t sz) {
    if (is_dir) { g_snprintf(buf, sz, "folder"); return; }
    if (bytes < 1024) g_snprintf(buf, sz, "%ld B", (long)bytes);
    else if (bytes < 1024 * 1024) g_snprintf(buf, sz, "%.1f KiB", (double)bytes / 1024.0);
    else if (bytes < 1024LL * 1024 * 1024) g_snprintf(buf, sz, "%.1f MiB", (double)bytes / (1024.0 * 1024.0));
    else g_snprintf(buf, sz, "%.1f GiB", (double)bytes / GIB_DIV);
}

static void on_rename_destroy(GtkWidget *w, gpointer data) {
    (void)w;
    RenameCtx *ctx = (RenameCtx *)data;
    if (ctx->finfo) g_object_unref(ctx->finfo);
    if (ctx->gfile) g_object_unref(ctx->gfile);
    if (ctx->parent) g_object_unref(ctx->parent);
    g_free(ctx->orig_name);
    g_free(ctx);
}

static void on_rename_cancel(GtkWidget *w, gpointer data) {
    (void)w;
    RenameCtx *ctx = (RenameCtx *)data;
    gtk_widget_destroy(ctx->modal);
}

static void validate_rename_input(RenameCtx *ctx) {
    const char *txt = gtk_entry_get_text(GTK_ENTRY(ctx->entry));
    const char *err = NULL;
    gboolean can_submit = TRUE;

    if (!txt || !*txt) {
        err = "Name cannot be empty.";
        can_submit = FALSE;
    } else if (strchr(txt, '/') != NULL) {
        err = "Name cannot contain '/'.";
        can_submit = FALSE;
    } else if (strcmp(txt, ".") == 0 || strcmp(txt, "..") == 0) {
        err = "Reserved directory name.";
        can_submit = FALSE;
    } else if (ctx->orig_name && strcmp(txt, ctx->orig_name) != 0 && ctx->parent) {
        GFile *cand = g_file_get_child(ctx->parent, txt);
        if (cand) {
            if (g_file_query_exists(cand, NULL)) {
                err = "An item with that name already exists.";
                can_submit = FALSE;
            }
            g_object_unref(cand);
        }
    }

    if (err) {
        gtk_label_set_text(GTK_LABEL(ctx->err_lbl), err);
        gtk_widget_show(ctx->err_lbl);
    } else {
        gtk_widget_hide(ctx->err_lbl);
    }
    gtk_widget_set_sensitive(ctx->rename_btn, can_submit);
}

static void on_rename_entry_changed(GtkEditable *ed, gpointer data) {
    (void)ed;
    validate_rename_input((RenameCtx *)data);
}

static void on_rename_commit(GtkWidget *w, gpointer data) {
    (void)w;
    RenameCtx *ctx = (RenameCtx *)data;
    const char *new_name = gtk_entry_get_text(GTK_ENTRY(ctx->entry));
    if (!new_name || !*new_name) return;
    if (ctx->orig_name && strcmp(new_name, ctx->orig_name) == 0) {
        gtk_widget_destroy(ctx->modal);
        return;
    }

    GError *err = NULL;
    GFile *new_gf = g_file_set_display_name(ctx->gfile, new_name, NULL, &err);
    if (new_gf) {
        thunarx_file_info_renamed(ctx->finfo);
        g_object_unref(new_gf);
        gtk_widget_destroy(ctx->modal);
    } else {
        gtk_label_set_text(GTK_LABEL(ctx->err_lbl), err ? err->message : "Rename failed.");
        gtk_widget_show(ctx->err_lbl);
        if (err) g_error_free(err);
    }
}

static gboolean on_rename_key(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    RenameCtx *ctx = (RenameCtx *)data;
    if (ev->keyval == GDK_KEY_Escape) {
        on_rename_cancel(NULL, ctx);
        return TRUE;
    }
    return FALSE;
}

static void open_rename_modal(WinCtx *wctx, ThunarxFileInfo *finfo) {
    if (!wctx || !finfo || command_modal_is_open(wctx->win) || file_progress_is_blocking(wctx->win)) return;
    GFile *gf = thunarx_file_info_get_location(finfo);
    if (!gf) return;

    RenameCtx *ctx = g_new0(RenameCtx, 1);
    ctx->finfo     = g_object_ref(finfo);
    ctx->gfile     = gf;
    ctx->parent    = g_file_get_parent(gf);
    ctx->orig_name = thunarx_file_info_get_name(finfo);

    gboolean is_dir = thunarx_file_info_is_directory(finfo);
    char parent_disp[128] = "Home";
    if (ctx->parent) {
        char *pb = g_file_get_basename(ctx->parent);
        if (pb) {
            g_strlcpy(parent_disp, strcmp(pb, "/") == 0 ? "/" : pb, sizeof(parent_disp));
            g_free(pb);
        }
    }

    char ext_str[32] = "folder";
    if (!is_dir && ctx->orig_name) {
        const char *dot = strrchr(ctx->orig_name, '.');
        if (dot && dot != ctx->orig_name && dot[1] != '\0') g_strlcpy(ext_str, dot + 1, sizeof(ext_str));
        else g_strlcpy(ext_str, "file", sizeof(ext_str));
    }

    char size_str[48] = "folder";
    if (!is_dir) {
        GFileInfo *fi = g_file_query_info(gf, G_FILE_ATTRIBUTE_STANDARD_SIZE,
                                          G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL, NULL);
        if (fi) {
            format_human_size(g_file_info_get_size(fi), FALSE, size_str, sizeof(size_str));
            g_object_unref(fi);
        } else {
            g_strlcpy(size_str, "file", sizeof(size_str));
        }
    }

    GtkWidget *modal = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    ctx->modal = modal;
    gtk_window_set_title(GTK_WINDOW(modal), "Rename");
    configure_command_modal(GTK_WINDOW(modal), wctx->win);
    gtk_window_set_resizable(GTK_WINDOW(modal), FALSE);
    gtk_window_set_decorated(GTK_WINDOW(modal), FALSE);
    gtk_window_set_position(GTK_WINDOW(modal), GTK_WIN_POS_CENTER_ON_PARENT);
    gtk_widget_set_size_request(modal, 396, -1);
    gtk_style_context_add_class(gtk_widget_get_style_context(modal), "thunar-custom-modal");

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(modal), root);

    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(hdr), "tcm-header");
    GtkWidget *hico = gtk_image_new_from_icon_name("document-edit-symbolic", GTK_ICON_SIZE_MENU);
    GtkWidget *htitle = gtk_label_new("RENAME");
    gtk_widget_set_halign(htitle, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(htitle), "tcm-title");
    GtkWidget *hesc = gtk_button_new_with_label("ESC");
    gtk_style_context_add_class(gtk_widget_get_style_context(hesc), "tcm-esc");
    gtk_widget_set_can_focus(hesc, FALSE);
    wire_control_affordance(hesc, "Cancel rename");
    gtk_box_pack_start(GTK_BOX(hdr), hico, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hdr), htitle, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(hdr), hesc, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), hdr, FALSE, FALSE, 0);

    GtkWidget *body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(body), "tcm-body");

    GtkWidget *flbl = gtk_label_new("NAME");
    gtk_widget_set_halign(flbl, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(flbl), "tcm-field-label");
    gtk_box_pack_start(GTK_BOX(body), flbl, FALSE, FALSE, 0);

    GtkWidget *entry = gtk_entry_new();
    ctx->entry = entry;
    gtk_entry_set_text(GTK_ENTRY(entry), ctx->orig_name ? ctx->orig_name : "");
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(entry), "tcm-entry");
    gtk_box_pack_start(GTK_BOX(body), entry, FALSE, FALSE, 2);

    char meta[256];
    if (is_dir) g_snprintf(meta, sizeof(meta), "%s  \xc2\xb7  folder", parent_disp);
    else        g_snprintf(meta, sizeof(meta), "%s  \xc2\xb7  %s  \xc2\xb7  %s", parent_disp, ext_str, size_str);
    GtkWidget *mlbl = gtk_label_new(meta);
    gtk_widget_set_halign(mlbl, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(mlbl), "tcm-sub");
    gtk_box_pack_start(GTK_BOX(body), mlbl, FALSE, FALSE, 2);

    GtkWidget *elbl = gtk_label_new("");
    ctx->err_lbl = elbl;
    gtk_widget_set_halign(elbl, GTK_ALIGN_START);
    gtk_widget_set_no_show_all(elbl, TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(elbl), "tcm-error");
    gtk_box_pack_start(GTK_BOX(body), elbl, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(root), body, FALSE, FALSE, 0);

    GtkWidget *ftr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(ftr), "tcm-footer");
    GtkWidget *kcap = gtk_label_new("ENTER");
    gtk_style_context_add_class(gtk_widget_get_style_context(kcap), "tcm-keycap");
    GtkWidget *khint = gtk_label_new("Rename");
    gtk_style_context_add_class(gtk_widget_get_style_context(khint), "tcm-hint");

    GtkWidget *cancel_btn = gtk_button_new_with_label("Cancel");
    gtk_style_context_add_class(gtk_widget_get_style_context(cancel_btn), "tcm-cancel");
    wire_control_affordance(cancel_btn, "Cancel");

    GtkWidget *ok_btn = gtk_button_new_with_label("Rename");
    ctx->rename_btn = ok_btn;
    gtk_style_context_add_class(gtk_widget_get_style_context(ok_btn), "tcm-primary");
    wire_control_affordance(ok_btn, "Confirm Rename");

    gtk_box_pack_start(GTK_BOX(ftr), kcap, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ftr), khint, FALSE, FALSE, 4);
    gtk_box_pack_end(GTK_BOX(ftr), ok_btn, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(ftr), cancel_btn, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(root), ftr, FALSE, FALSE, 0);

    g_signal_connect(hesc, "clicked", G_CALLBACK(on_rename_cancel), ctx);
    g_signal_connect(cancel_btn, "clicked", G_CALLBACK(on_rename_cancel), ctx);
    g_signal_connect(ok_btn, "clicked", G_CALLBACK(on_rename_commit), ctx);
    g_signal_connect(entry, "activate", G_CALLBACK(on_rename_commit), ctx);
    g_signal_connect(entry, "changed", G_CALLBACK(on_rename_entry_changed), ctx);
    g_signal_connect(modal, "key-press-event", G_CALLBACK(on_rename_key), ctx);
    g_signal_connect(modal, "destroy", G_CALLBACK(on_rename_destroy), ctx);

    gtk_widget_show_all(modal);
    gtk_widget_grab_focus(entry);

    if (ctx->orig_name) {
        const char *dot = !is_dir ? strrchr(ctx->orig_name, '.') : NULL;
        gint end_pos = (dot && dot != ctx->orig_name)
            ? (gint)g_utf8_strlen(ctx->orig_name, (gssize)(dot - ctx->orig_name))
            : -1;
        gtk_editable_select_region(GTK_EDITABLE(entry), 0, end_pos);
    }
}

/* =========================================================================
 * Context Menu (RMB) Intercept for Rename... -> Custom Brutalist Modal
 * ========================================================================= */
typedef struct {
    GtkWindow       *win;
    ThunarxFileInfo *finfo;
} DeferredRenameReq;

static gboolean on_deferred_rename_idle(gpointer data) {
    DeferredRenameReq *req = (DeferredRenameReq *)data;
    if (req->win && GTK_IS_WINDOW(req->win) && req->finfo) {
        WinCtx *wctx = g_object_get_data(G_OBJECT(req->win), "thunar-wctx");
        if (wctx) {
            open_rename_modal(wctx, req->finfo);
        }
    }
    if (req->win) g_object_unref(req->win);
    if (req->finfo) g_object_unref(req->finfo);
    g_free(req);
    return G_SOURCE_REMOVE;
}

static WinCtx *resolve_window_for_menu_item(GtkMenuItem *mi) {
    GtkWidget *menu = gtk_widget_get_ancestor(GTK_WIDGET(mi), GTK_TYPE_MENU);
    if (menu && GTK_IS_MENU(menu)) {
        GtkWidget *attach = gtk_menu_get_attach_widget(GTK_MENU(menu));
        if (attach) {
            if (strcmp(G_OBJECT_TYPE_NAME(attach), "ThunarShortcutsView") == 0) {
                return NULL;
            }
            GtkWidget *top = gtk_widget_get_toplevel(attach);
            if (top && strcmp(G_OBJECT_TYPE_NAME(top), "ThunarWindow") == 0) {
                return g_object_get_data(G_OBJECT(top), "thunar-wctx");
            }
        }
    }

    WinCtx *fallback = NULL;
    GList *toplevels = gtk_window_list_toplevels();
    for (GList *l = toplevels; l; l = l->next) {
        GtkWidget *w = GTK_WIDGET(l->data);
        if (strcmp(G_OBJECT_TYPE_NAME(w), "ThunarWindow") != 0 || !gtk_widget_get_visible(w)) {
            continue;
        }
        WinCtx *ctx = g_object_get_data(G_OBJECT(w), "thunar-wctx");
        if (!ctx) continue;
        if (gtk_window_is_active(GTK_WINDOW(w))) {
            fallback = ctx;
            break;
        }
        if (!fallback) fallback = ctx;
    }
    g_list_free(toplevels);
    return fallback;
}

static const char *get_menu_item_label_text(GtkMenuItem *mi) {
    const char *lbl = gtk_menu_item_get_label(mi);
    if (lbl && *lbl) return lbl;
    GtkWidget *child = gtk_bin_get_child(GTK_BIN(mi));
    if (child && GTK_IS_LABEL(child)) {
        return gtk_label_get_text(GTK_LABEL(child));
    }
    if (child && GTK_IS_CONTAINER(child)) {
        GtkWidget *inner_lbl = find_descendant_by_type(child, "GtkAccelLabel");
        if (!inner_lbl) inner_lbl = find_descendant_by_type(child, "GtkLabel");
        if (inner_lbl && GTK_IS_LABEL(inner_lbl)) {
            return gtk_label_get_text(GTK_LABEL(inner_lbl));
        }
    }
    return NULL;
}

static gboolean is_single_file_rename_item(GtkMenuItem *mi) {
    const char *lbl = get_menu_item_label_text(mi);
    if (!lbl) return FALSE;
    if (strcmp(lbl, "_Rename...") != 0 && strcmp(lbl, "Rename...") != 0) {
        return FALSE;
    }
    char *tt = gtk_widget_get_tooltip_text(GTK_WIDGET(mi));
    gboolean ok = TRUE;
    if (tt && *tt) {
        /* Exclude bulk multi-file rename ("Rename the selected files") or bookmark rename */
        ok = (strstr(tt, "selected file") != NULL && strstr(tt, "selected files") == NULL);
    }
    g_free(tt);
    return ok;
}

/* Keep the native menu entries and shortcuts; only extend image-only paste. */
static gboolean is_image_paste_item(GtkMenuItem *mi, gboolean *into_folder) {
    const char *label = get_menu_item_label_text(mi);
    if (!label) return FALSE;
    *into_folder = strcmp(label, "_Paste Into Folder") == 0 ||
                   strcmp(label, "Paste Into Folder") == 0;
    return *into_folder || strcmp(label, "_Paste") == 0 || strcmp(label, "Paste") == 0;
}

static void enable_image_paste_items(GtkWidget *menu) {
    if (!GTK_IS_CONTAINER(menu)) return;
    GList *children = gtk_container_get_children(GTK_CONTAINER(menu));
    for (GList *l = children; l; l = l->next) {
        GtkWidget *item = l->data;
        gboolean into_folder = FALSE;
        if (!GTK_IS_MENU_ITEM(item) || !is_image_paste_item(GTK_MENU_ITEM(item), &into_folder))
            continue;
        WinCtx *wctx = resolve_window_for_menu_item(GTK_MENU_ITEM(item));
        GFile *directory = wctx ? image_paste_directory(wctx, into_folder) : NULL;
        if (directory) {
            gtk_widget_set_sensitive(item, TRUE);
            g_object_unref(directory);
        }
    }
    g_list_free(children);
}

static void image_menu_targets_received(GtkClipboard *clipboard, GdkAtom *targets,
                                        gint count, gpointer data) {
    (void)clipboard;
    GtkWidget *menu = data;
    if (!gtk_widget_in_destruction(menu) && gtk_widget_get_mapped(menu) &&
        clipboard_targets_are_image(targets, count))
        enable_image_paste_items(menu);
    g_object_unref(menu);
}

static gboolean on_menu_map(GSignalInvocationHint *hint, guint count,
                            const GValue *values, gpointer data) {
    (void)hint; (void)data;
    if (count > 0) {
        GtkWidget *widget = g_value_get_object(&values[0]);
        if (GTK_IS_MENU(widget)) {
            GtkClipboard *clipboard = gtk_clipboard_get_for_display(
                gtk_widget_get_display(widget), GDK_SELECTION_CLIPBOARD);
            gtk_clipboard_request_targets(clipboard, image_menu_targets_received, g_object_ref(widget));
        }
    }
    return TRUE;
}

/* ThunarLocationButtons always reserves a fixed slider gap on the left while the
 * home folder acts as fake root, even when the left slider is disabled. Shift the
 * breadcrumb buttons into that gap so the first crumb sits flush against the frame. */
typedef struct {
    GtkWidget *crumbs[64];
    int n_crumbs;
    int min_x;
    GtkWidget *others[8];
    int n_others;
} PathBarScan;

static void pathbar_scan_child(GtkWidget *child, gpointer data) {
    PathBarScan *scan = data;
    gboolean is_crumb = g_strcmp0(G_OBJECT_TYPE_NAME(child), "ThunarLocationButton") == 0;
    /* Sliders stay child-hidden after we collapse them once, so only crumbs need child_visible */
    if (!gtk_widget_get_visible(child) || (is_crumb && !gtk_widget_get_child_visible(child)))
        return;
    GtkAllocation a;
    gtk_widget_get_allocation(child, &a);
    if (a.width <= 1 || a.x < 0)
        return;
    if (is_crumb) {
        if (scan->n_crumbs < 64)
            scan->crumbs[scan->n_crumbs++] = child;
        if (scan->min_x < 0 || a.x < scan->min_x)
            scan->min_x = a.x;
    } else if (scan->n_others < 8) {
        scan->others[scan->n_others++] = child;
    }
}

static void on_pathbar_size_allocate_after(GtkWidget *bar, GdkRectangle *alloc, gpointer data) {
    (void)data;
    PathBarScan scan = { .n_crumbs = 0, .min_x = -1, .n_others = 0 };
    gtk_container_forall(GTK_CONTAINER(bar), pathbar_scan_child, &scan);
    if (scan.n_crumbs == 0)
        return;

    /* Classify the internal GtkButtons: left slider, right slider, and the edit filler */
    GtkWidget *left_slider = NULL, *right_slider = NULL, *filler = NULL;
    int filler_w = 0, right_x = -1;
    for (int i = 0; i < scan.n_others; i++) {
        GtkAllocation a;
        gtk_widget_get_allocation(scan.others[i], &a);
        if (a.x < scan.min_x) {
            left_slider = scan.others[i];
        } else if (a.width > filler_w) {
            filler = scan.others[i];
            filler_w = a.width;
        }
    }
    for (int i = 0; i < scan.n_others; i++) {
        GtkAllocation a;
        gtk_widget_get_allocation(scan.others[i], &a);
        if (scan.others[i] != left_slider && scan.others[i] != filler && a.x > right_x) {
            right_slider = scan.others[i];
            right_x = a.x;
        }
    }
    /* Only collapse the sliders when the path fits (spare filler space = no real overflow) */
    if (!filler || filler_w <= 0)
        return;

    GtkStyleContext *sc = gtk_widget_get_style_context(bar);
    GtkBorder border, padding;
    gtk_style_context_get_border(sc, gtk_style_context_get_state(sc), &border);
    gtk_style_context_get_padding(sc, gtk_style_context_get_state(sc), &padding);
    int target_x = alloc->x + border.left + padding.left;
    int offset = scan.min_x - target_x;
    if (offset < 0)
        offset = 0;

    if (left_slider)
        gtk_widget_set_child_visible(left_slider, FALSE);
    for (int i = 0; i < scan.n_crumbs && offset > 0; i++) {
        GtkAllocation a;
        gtk_widget_get_allocation(scan.crumbs[i], &a);
        a.x -= offset;
        gtk_widget_size_allocate(scan.crumbs[i], &a);
    }

    GtkAllocation fa;
    gtk_widget_get_allocation(filler, &fa);
    fa.x -= offset;
    fa.width += offset;
    if (right_slider && !gtk_widget_get_sensitive(right_slider)) {
        GtkAllocation ra;
        gtk_widget_get_allocation(right_slider, &ra);
        gtk_widget_set_child_visible(right_slider, FALSE);
        fa.width = (ra.x + ra.width) - fa.x;
    }
    gtk_widget_size_allocate(filler, &fa);
}

static gboolean on_dialog_realize(GSignalInvocationHint *hint, guint count,
                                  const GValue *values, gpointer data) {
    (void)hint; (void)data;
    if (count > 0) {
        GtkWidget *widget = g_value_get_object(&values[0]);
        if (GTK_IS_DIALOG(widget)) {
            GtkWindow *window = GTK_WINDOW(widget);
            GtkWindow *parent = gtk_window_get_transient_for(window);
            if (parent && gtk_window_has_group(parent))
                gtk_window_group_add_window(gtk_window_get_group(parent), window);
            check_native_dialog(widget);
        } else if (GTK_IS_CONTAINER(widget) &&
                   g_strcmp0(G_OBJECT_TYPE_NAME(widget), "ThunarLocationButtons") == 0 &&
                   !g_object_get_data(G_OBJECT(widget), "hypr-flush-crumbs")) {
            g_object_set_data(G_OBJECT(widget), "hypr-flush-crumbs", GINT_TO_POINTER(1));
            g_signal_connect_after(widget, "size-allocate", G_CALLBACK(on_pathbar_size_allocate_after), NULL);
            gtk_widget_queue_resize(widget);
        }
    }
    return TRUE;
}

static void handle_menu_item_activate(GtkMenuItem *mi, MenuItemActivateFn orig_fn) {
    gboolean into_folder = FALSE;
    WinCtx *wctx = resolve_window_for_menu_item(mi);
    if (wctx && !file_progress_is_blocking(wctx->win) && !command_modal_is_open(wctx->win) &&
        is_image_paste_item(mi, &into_folder) && try_paste_image(wctx, into_folder)) {
        g_signal_stop_emission_by_name(mi, "activate");
        return;
    }
    if (is_single_file_rename_item(mi)) {
        if (wctx) {
            GList *files = get_selected_files_copy(wctx);
            if (files && g_list_length(files) == 1) {
                GtkWidget *parent = gtk_widget_get_parent(GTK_WIDGET(mi));
                if (parent && GTK_IS_MENU_SHELL(parent)) {
                    gtk_menu_shell_deactivate(GTK_MENU_SHELL(parent));
                }
                DeferredRenameReq *req = g_new0(DeferredRenameReq, 1);
                req->win   = GTK_WINDOW(g_object_ref(wctx->win));
                req->finfo = g_object_ref(THUNARX_FILE_INFO(files->data));
                thunarx_file_info_list_free(files);
                g_signal_stop_emission_by_name(mi, "activate");
                g_idle_add(on_deferred_rename_idle, req);
                return;
            }
            if (files) thunarx_file_info_list_free(files);
        }
    }
    if (orig_fn) orig_fn(mi);
}

static void hooked_menu_item_activate(GtkMenuItem *mi) {
    handle_menu_item_activate(mi, g_orig_menu_item_activate);
}

static void hooked_img_menu_item_activate(GtkMenuItem *mi) {
    handle_menu_item_activate(mi, g_orig_img_item_activate);
}

static void install_menu_rename_hook(void) {
    GtkMenuItemClass *mi_klass = GTK_MENU_ITEM_CLASS(g_type_class_ref(GTK_TYPE_MENU_ITEM));
    if (mi_klass && mi_klass->activate != hooked_menu_item_activate) {
        g_orig_menu_item_activate = mi_klass->activate;
        mi_klass->activate = hooked_menu_item_activate;
    }

    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    GType img_type = gtk_image_menu_item_get_type();
    G_GNUC_END_IGNORE_DEPRECATIONS
    GtkMenuItemClass *img_klass = GTK_MENU_ITEM_CLASS(g_type_class_ref(img_type));
    if (img_klass && img_klass->activate != hooked_img_menu_item_activate) {
        /* Avoid infinite chaining if subclass inherited our already-patched base pointer */
        g_orig_img_item_activate = (img_klass->activate == hooked_menu_item_activate)
            ? g_orig_menu_item_activate
            : img_klass->activate;
        img_klass->activate = hooked_img_menu_item_activate;
    }
}

/* =========================================================================
 * Keyboard Intercept (Trash / Permanent Delete / Rename Modals) & Seam Sync
 * ========================================================================= */
static gboolean on_window_key_press(GtkWidget *widget, GdkEventKey *ev, gpointer data) {
    (void)widget;
    WinCtx *wctx = (WinCtx *)data;
    if (command_modal_is_open(wctx->win) || file_progress_is_blocking(wctx->win)) return FALSE;

    GtkWidget *focus = gtk_window_get_focus(wctx->win);
    if (focus && (GTK_IS_EDITABLE(focus) || GTK_IS_TEXT_VIEW(focus))) {
        return FALSE;
    }

    guint state = ev->state & gtk_accelerator_get_default_mod_mask();

    if (((gdk_keyval_to_lower(ev->keyval) == GDK_KEY_v && state == GDK_CONTROL_MASK) ||
         ((ev->keyval == GDK_KEY_Insert || ev->keyval == GDK_KEY_KP_Insert) && state == GDK_SHIFT_MASK)) &&
        try_paste_image(wctx, FALSE))
        return TRUE;

    if (focus && strcmp(G_OBJECT_TYPE_NAME(focus), "ThunarShortcutsView") == 0)
        return FALSE;

    if ((ev->keyval == GDK_KEY_Delete || ev->keyval == GDK_KEY_KP_Delete) &&
        (state & GDK_SHIFT_MASK) && !(state & GDK_CONTROL_MASK)) {
        GList *files = get_selected_files_copy(wctx);
        if (files) {
            open_perm_delete_modal(wctx, files);
            thunarx_file_info_list_free(files);
            return TRUE;
        }
        return FALSE;
    }

    if ((ev->keyval == GDK_KEY_Delete || ev->keyval == GDK_KEY_KP_Delete) &&
        !(state & (GDK_SHIFT_MASK | GDK_CONTROL_MASK | GDK_MOD1_MASK))) {
        GList *files = get_selected_files_copy(wctx);
        if (files) {
            trash_files_async(wctx, files);
            thunarx_file_info_list_free(files);
            return TRUE;
        }
        return FALSE;
    }

    if (ev->keyval == GDK_KEY_F2 && !(state & (GDK_SHIFT_MASK | GDK_CONTROL_MASK | GDK_MOD1_MASK))) {
        GList *files = get_selected_files_copy(wctx);
        if (files && g_list_length(files) == 1) {
            open_rename_modal(wctx, THUNARX_FILE_INFO(files->data));
            thunarx_file_info_list_free(files);
            return TRUE;
        }
        if (files) thunarx_file_info_list_free(files);
    }

    return FALSE;
}

static void on_win_ctx_free(gpointer data) {
    WinCtx *wctx = (WinCtx *)data;
    g_free(wctx);
}

static void sync_paned_to_path_entry(WinCtx *wctx) {
    if (!wctx || !wctx->toolbar || !wctx->paned || wctx->paned_synced) return;
    GtkWidget *entry = find_descendant_by_type(wctx->toolbar, "ThunarPathEntry");
    if (!entry) entry = find_descendant_by_type(wctx->toolbar, "ThunarLocationButtons");
    if (!entry || !gtk_widget_get_visible(entry) || !gtk_widget_get_realized(entry)) return;

    int ex = 0, ey = 0;
    if (gtk_widget_translate_coordinates(entry, GTK_WIDGET(wctx->win), 0, 0, &ex, &ey) && ex >= 180 && ex <= 360) {
        /* Align vertical sidebar paned separator with the exact left border of the address entry box (Gambar 2) */
        gtk_paned_set_position(GTK_PANED(wctx->paned), ex - 1);
        wctx->paned_synced = TRUE;
    }
}

static void on_toolbar_size_allocate(GtkWidget *w, GtkAllocation *alloc, gpointer data) {
    (void)w; (void)alloc;
    sync_paned_to_path_entry((WinCtx *)data);
}

static void attach_to_thunar_window(GtkWidget *win) {
    if (g_object_get_data(G_OBJECT(win), "thunar-wctx")) return;

    GtkWidget *tb    = find_descendant_by_type(win, "GtkToolbar");
    GtkWidget *nb    = find_descendant_by_type(win, "GtkNotebook");
    GtkWidget *paned = find_descendant_by_type(win, "GtkPaned");
    if (!tb || !nb) return;

    WinCtx *wctx = g_new0(WinCtx, 1);
    wctx->win      = GTK_WINDOW(win);
    wctx->toolbar  = tb;
    wctx->paned    = paned;
    wctx->notebook = nb;

    g_object_set_data_full(G_OBJECT(win), "thunar-wctx", wctx, on_win_ctx_free);

    if (GTK_IS_OVERLAY(gtk_bin_get_child(GTK_BIN(win))))
        file_progress_get_panel(GTK_WINDOW(win));
    g_signal_connect(win, "key-press-event", G_CALLBACK(on_window_key_press), wctx);
    if (paned) {
        g_signal_connect(tb, "size-allocate", G_CALLBACK(on_toolbar_size_allocate), wctx);
        sync_paned_to_path_entry(wctx);
    }

    /* Strip horizontal margin on ThunarStatusbar so bottom border meets paned separator cleanly with zero box gap */
    GtkWidget *sb = find_descendant_by_type(win, "ThunarStatusbar");
    if (sb) {
        gtk_widget_set_margin_start(sb, 0);
        gtk_widget_set_margin_end(sb, 0);
    }
}

static void close_native_dialog(GtkButton *button, gpointer data) {
    (void)button;
    gtk_window_close(GTK_WINDOW(data));
}

static void check_native_dialog(GtkWidget *win) {
    if (!GTK_IS_DIALOG(win)) return;
    if (g_object_get_data(G_OBJECT(win), "thunar-dlg-checked")) return;
    g_object_set_data(G_OBJECT(win), "thunar-dlg-checked", GINT_TO_POINTER(1));

    GtkStyleContext *style = gtk_widget_get_style_context(win);
    gtk_style_context_add_class(style, "thunar-custom-modal");
    gtk_style_context_add_class(style, "thunar-native-modal");

    /* Leave specialized preferences/properties layouts intact, with the same
     * scoped typography and controls. Simple native dialogs get our header. */
    if (!GTK_IS_MESSAGE_DIALOG(win) && strcmp(G_OBJECT_TYPE_NAME(win), "GtkDialog") != 0)
        return;

    gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
    gtk_window_set_position(GTK_WINDOW(win), GTK_WIN_POS_CENTER_ON_PARENT);
    gtk_widget_set_size_request(win, 420, -1);
    GtkWidget *titlebar = gtk_window_get_titlebar(GTK_WINDOW(win));
    if (titlebar) {
        gtk_widget_set_no_show_all(titlebar, TRUE);
        gtk_widget_hide(titlebar);
    }
    gtk_container_set_border_width(GTK_CONTAINER(win), 0);
    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(win));
    gtk_container_set_border_width(GTK_CONTAINER(content), 0);
    gtk_box_set_spacing(GTK_BOX(content), 0);

    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(header), "tcm-header");
    const gchar *title = gtk_window_get_title(GTK_WINDOW(win));
    gchar *uppercase = g_utf8_strup(title && *title ? title : "Attention", -1);
    GtkWidget *label = gtk_label_new(uppercase);
    g_free(uppercase);
    gtk_widget_set_halign(label, GTK_ALIGN_START);
    gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(label), "tcm-title");
    GtkWidget *escape = gtk_button_new_with_label("ESC");
    gtk_style_context_add_class(gtk_widget_get_style_context(escape), "tcm-esc");
    gtk_widget_set_can_focus(escape, FALSE);
    wire_control_affordance(escape, "Close dialog");
    g_signal_connect(escape, "clicked", G_CALLBACK(close_native_dialog), win);
    gtk_box_pack_start(GTK_BOX(header), label, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(header), escape, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(content), header, FALSE, FALSE, 0);
    gtk_box_reorder_child(GTK_BOX(content), header, 0);
    gtk_widget_show_all(header);

    if (GTK_IS_MESSAGE_DIALOG(win)) {
        GtkWidget *body = gtk_message_dialog_get_message_area(GTK_MESSAGE_DIALOG(win));
        GtkWidget *body_row = gtk_widget_get_parent(body);
        if (GTK_IS_CONTAINER(body_row))
            gtk_container_set_border_width(GTK_CONTAINER(body_row), 0);
        GtkWidget *image = NULL;
        g_object_get(win, "image", &image, NULL);
        if (image) {
            gtk_widget_set_no_show_all(image, TRUE);
            gtk_widget_hide(image);
            g_object_unref(image);
        }
        gtk_style_context_add_class(gtk_widget_get_style_context(body), "tcm-body");
        gtk_container_set_border_width(GTK_CONTAINER(body), 0);
        GList *labels = gtk_container_get_children(GTK_CONTAINER(body));
        for (GList *l = labels; l; l = l->next) {
            if (!GTK_IS_LABEL(l->data)) continue;
            gtk_label_set_xalign(GTK_LABEL(l->data), 0.0);
            gtk_label_set_line_wrap(GTK_LABEL(l->data), TRUE);
            gtk_label_set_max_width_chars(GTK_LABEL(l->data), 56);
            gtk_style_context_add_class(gtk_widget_get_style_context(l->data),
                                         l == labels ? "tcm-msg" : "tcm-sub");
        }
        g_list_free(labels);
    }

    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    GtkWidget *actions = gtk_dialog_get_action_area(GTK_DIALOG(win));
    G_GNUC_END_IGNORE_DEPRECATIONS
    gtk_style_context_add_class(gtk_widget_get_style_context(actions), "tcm-footer");
    gtk_container_set_border_width(GTK_CONTAINER(actions), 0);
    gtk_button_box_set_layout(GTK_BUTTON_BOX(actions), GTK_BUTTONBOX_END);
    GList *buttons = gtk_container_get_children(GTK_CONTAINER(actions));
    for (GList *l = buttons; l; l = l->next) {
        if (!GTK_IS_BUTTON(l->data)) continue;
        GtkWidget *button = l->data;
        gtk_style_context_add_class(gtk_widget_get_style_context(button),
                                     !buttons->next || gtk_widget_has_default(button)
                                     ? "tcm-primary" : "tcm-cancel");
        wire_control_affordance(button, NULL);
    }
    g_list_free(buttons);
}

/* =========================================================================
 * Periodic & Initial Widget Tree Discovery (0% idle overhead)
 * ========================================================================= */
static void scan_widget_tree(GtkWidget *w) {
    if (!w) return;
    const char *tn = G_OBJECT_TYPE_NAME(w);
    if (strcmp(tn, "ThunarShortcutsView") == 0 && GTK_IS_TREE_VIEW(w)) {
        attach_to_shortcuts_view(w);
        return;
    }
    if (strcmp(tn, "ExoIconView") == 0) {
        hook_exo_icon_view_renderers(w);
        return;
    }
    if (GTK_IS_CONTAINER(w)) {
        GList *children = gtk_container_get_children(GTK_CONTAINER(w));
        for (GList *l = children; l; l = l->next) {
            scan_widget_tree(GTK_WIDGET(l->data));
        }
        g_list_free(children);
    }
}

static gboolean scan_thunar_windows(gpointer user_data) {
    (void)user_data;
    GList *toplevels = gtk_window_list_toplevels();
    for (GList *l = toplevels; l; l = l->next) {
        GtkWidget *win = GTK_WIDGET(l->data);
        const char *tn = G_OBJECT_TYPE_NAME(win);
        if (strcmp(tn, "ThunarWindow") == 0) {
            attach_to_thunar_window(win);
            scan_widget_tree(win);
            WinCtx *wctx = g_object_get_data(G_OBJECT(win), "thunar-wctx");
            if (wctx) sync_paned_to_path_entry(wctx);
        } else {
            check_native_dialog(win);
        }
    }
    g_list_free(toplevels);
    return G_SOURCE_CONTINUE;
}

static gboolean scan_thunar_windows_initial(gpointer user_data) {
    (void)scan_thunar_windows(user_data);
    return G_SOURCE_REMOVE;
}

G_MODULE_EXPORT void gtk_module_init(gint *argc, gchar ***argv) {
    (void)argc;
    (void)argv;
    const char *prg = g_get_prgname();
    if (!prg || g_ascii_strncasecmp(prg, "thunar", 6) != 0) {
        return;
    }
    install_menu_rename_hook();
    file_progress_install();
    g_type_set_qdata(GTK_TYPE_WINDOW, g_quark_from_static_string("thunar-diskbar-usb-format-menu"),
                     add_usb_format_menu_item);
    g_type_class_ref(GTK_TYPE_WIDGET);
    guint map_signal = g_signal_lookup("map", GTK_TYPE_WIDGET);
    guint realize_signal = g_signal_lookup("realize", GTK_TYPE_WIDGET);
    if (map_signal) g_signal_add_emission_hook(map_signal, 0, on_menu_map, NULL, NULL);
    if (realize_signal) g_signal_add_emission_hook(realize_signal, 0, on_dialog_realize, NULL, NULL);
    g_timeout_add(160, scan_thunar_windows_initial, NULL);
    g_timeout_add(500, scan_thunar_windows, NULL);
}
