#include <gtk/gtk.h>
#include <math.h>

enum {
    TRAIL_DURATION_US = 175000,
    TRAIL_MAX_WIDTH = 96
};

static GtkWidget *trail_entry;
static void (*entry_snapshot)(GtkWidget *, GtkSnapshot *);
static guint frame_id;
static gint64 moved_at;
static int cursor_position = -1;
static gboolean clipboard_query;
static float cursor_x;
static float tail_origin;

static void reset_trail(GtkWidget *entry) {
    if (frame_id != 0) {
        gtk_widget_remove_tick_callback(entry, frame_id);
        frame_id = 0;
    }
    moved_at = 0;
    cursor_position = -1;
}

static void forget_entry(GtkWidget *entry) {
    reset_trail(entry);
    clipboard_query = FALSE;
    trail_entry = NULL;
}

static void on_query_changed(GtkEditable *editable, gpointer data) {
    (void)data;
    const char *query = gtk_editable_get_text(editable);
    gboolean was_clipboard = clipboard_query;
    clipboard_query = g_str_equal(query, "clip") || g_str_has_prefix(query, "clip ");

    /* Clipboard search rebuilds and lays out results on each text edit.
       Start the next frame with the current cursor as its baseline. */
    if (clipboard_query || was_clipboard)
        reset_trail(GTK_WIDGET(editable));
}

static gboolean advance_trail(GtkWidget *entry, GdkFrameClock *clock, gpointer data) {
    (void)clock;
    (void)data;
    gtk_widget_queue_draw(entry);
    if (g_get_monotonic_time() - moved_at < TRAIL_DURATION_US)
        return G_SOURCE_CONTINUE;
    frame_id = 0;
    return G_SOURCE_REMOVE;
}

static void snapshot_trail(GtkWidget *entry, GtkSnapshot *snapshot) {
    entry_snapshot(entry, snapshot);
    if (entry != trail_entry)
        return;

    GtkEditable *editable = gtk_editable_get_delegate(GTK_EDITABLE(entry));
    if (!GTK_IS_TEXT(editable))
        return;
    GtkWidget *text = GTK_WIDGET(editable);
    if (!gtk_widget_has_focus(text) && !gtk_widget_has_focus(entry)) {
        reset_trail(entry);
        return;
    }

    int position = gtk_editable_get_position(editable);
    graphene_rect_t caret;
    gtk_text_compute_cursor_extents(GTK_TEXT(text), position, &caret, NULL);
    graphene_rect_t clip;
    if (!gtk_widget_compute_bounds(text, entry, &clip) || caret.size.height <= 0)
        return;

    float x = CLAMP(clip.origin.x + caret.origin.x,
                    clip.origin.x, clip.origin.x + clip.size.width);
    gint64 now = g_get_monotonic_time();
    float remaining = CLAMP(1.0f - (now - moved_at) / (float)TRAIL_DURATION_US, 0.0f, 1.0f);
    float tail = cursor_x + (tail_origin - cursor_x) * remaining * remaining;
    if (position != cursor_position && cursor_position >= 0 && fabsf(x - cursor_x) >= 1.0f) {
        tail_origin = CLAMP(tail, x - TRAIL_MAX_WIDTH, x + TRAIL_MAX_WIDTH);
        tail = tail_origin;
        moved_at = now;
        remaining = 1.0f;
        if (frame_id == 0)
            frame_id = gtk_widget_add_tick_callback(entry, advance_trail, NULL, NULL);
    } else if (x != cursor_x && position == cursor_position) {
        /* Entry scrolling can move the text without moving the insertion point. */
        tail_origin += x - cursor_x;
        tail += x - cursor_x;
    }
    cursor_x = x;
    cursor_position = position;

    float width = fabsf(x - tail);
    if (remaining <= 0 || width < 1.0f)
        return;

    float height = MIN(caret.size.height, clip.size.height) * 0.72f;
    float y = clip.origin.y + caret.origin.y + (caret.size.height - height) * 0.5f;
    graphene_rect_t bounds = GRAPHENE_RECT_INIT(MIN(x, tail), y, width, height);
    graphene_point_t start = GRAPHENE_POINT_INIT(tail, y);
    graphene_point_t end = GRAPHENE_POINT_INIT(x, y);
    GskColorStop stops[] = {
        {0.0f, {1.0f, 1.0f, 1.0f, 0.0f}},
        {1.0f, {1.0f, 1.0f, 1.0f, 0.46f * remaining}}
    };

    gtk_snapshot_push_clip(snapshot, &clip);
    gtk_snapshot_append_linear_gradient(snapshot, &bounds, &start, &end, stops, G_N_ELEMENTS(stops));
    gtk_snapshot_pop(snapshot);
}

void zunder_trail_attach(GtkWidget *entry) {
    GtkWidgetClass *entry_class = GTK_WIDGET_GET_CLASS(entry);
    if (!entry_snapshot) {
        entry_snapshot = entry_class->snapshot;
        entry_class->snapshot = snapshot_trail;
    }
    trail_entry = entry;
    g_signal_connect(entry, "changed", G_CALLBACK(on_query_changed), NULL);
    g_signal_connect(entry, "unmap", G_CALLBACK(reset_trail), NULL);
    g_signal_connect(entry, "destroy", G_CALLBACK(forget_entry), NULL);
}
