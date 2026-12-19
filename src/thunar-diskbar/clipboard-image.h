/* Clipboard images are materialized only on Paste, in the chosen directory.
 * File/URI clipboard formats keep using Thunar's native copy/cut operations. */
#include <png.h>

typedef struct {
    GFile *directory;
    GdkPixbuf *image;
} ImagePaste;

static void image_paste_free(gpointer data) {
    ImagePaste *paste = data;
    g_clear_object(&paste->directory);
    g_clear_object(&paste->image);
    g_free(paste);
}

static gboolean clipboard_targets_are_image(GdkAtom *targets, gint count) {
    if (!targets || count <= 0) return FALSE;
    for (gint i = 0; i < count; i++) {
        if (targets[i] == gdk_atom_intern_static_string("text/uri-list") ||
            targets[i] == gdk_atom_intern_static_string("x-special/gnome-copied-files"))
            return FALSE;
    }
    return gtk_targets_include_image(targets, count, FALSE);
}

static gboolean clipboard_has_image(GtkClipboard *clipboard) {
    GdkAtom *targets = NULL;
    gint count = 0;
    gboolean image = gtk_clipboard_wait_for_targets(clipboard, &targets, &count) &&
                     clipboard_targets_are_image(targets, count);
    g_free(targets);
    return image;
}

/* G_FILE_CREATE_NONE reserves a new name exclusively, including on GVfs.
 * Never use replace_contents here: repeated pastes must not overwrite files. */
static GFile *save_clipboard_image(GFile *directory, GdkPixbuf *image, GError **error) {
    /* Encode the already decoded clipboard pixels directly. No external image
     * loader or D-Bus service is needed for writing a PNG. */
    png_image encoder = {0};
    encoder.version = PNG_IMAGE_VERSION;
    encoder.width = gdk_pixbuf_get_width(image);
    encoder.height = gdk_pixbuf_get_height(image);
    encoder.format = gdk_pixbuf_get_has_alpha(image) ? PNG_FORMAT_RGBA : PNG_FORMAT_RGB;
    png_alloc_size_t length = 0;
    if (!png_image_write_to_memory(&encoder, NULL, &length, FALSE,
                                   gdk_pixbuf_read_pixels(image), gdk_pixbuf_get_rowstride(image), NULL)) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "Could not encode PNG: %s", encoder.message);
        png_image_free(&encoder);
        return NULL;
    }
    guint8 *png = g_malloc(length);
    if (!png_image_write_to_memory(&encoder, png, &length, FALSE,
                                   gdk_pixbuf_read_pixels(image), gdk_pixbuf_get_rowstride(image), NULL)) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "Could not encode PNG: %s", encoder.message);
        png_image_free(&encoder);
        g_free(png);
        return NULL;
    }
    png_image_free(&encoder);

    GDateTime *now = g_date_time_new_now_local();
    gchar *stamp = g_date_time_format(now, "%Y-%m-%d_%H-%M-%S");
    g_date_time_unref(now);
    GFile *result = NULL;
    for (guint suffix = 0; suffix < 10000; suffix++) {
        gchar *name = suffix == 0
            ? g_strdup_printf("Screenshot_%s.png", stamp)
            : g_strdup_printf("Screenshot_%s_%u.png", stamp, suffix);
        GFile *file = g_file_get_child(directory, name);
        g_free(name);
        GError *local_error = NULL;
        GFileOutputStream *stream = g_file_create(file, G_FILE_CREATE_NONE, NULL, &local_error);
        if (!stream) {
            g_object_unref(file);
            if (g_error_matches(local_error, G_IO_ERROR, G_IO_ERROR_EXISTS)) {
                g_clear_error(&local_error);
                continue;
            }
            g_propagate_error(error, local_error);
            break;
        }
        gboolean written = g_output_stream_write_all(G_OUTPUT_STREAM(stream), png, length,
                                                      NULL, NULL, &local_error);
        gboolean closed = g_output_stream_close(G_OUTPUT_STREAM(stream), NULL,
                                                written ? &local_error : NULL);
        g_object_unref(stream);
        if (written && closed) {
            result = file;
        } else {
            g_file_delete(file, NULL, NULL);
            g_object_unref(file);
            g_propagate_error(error, local_error);
        }
        break;
    }
    if (!result && error && !*error)
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_EXISTS,
                            "Could not find an unused screenshot filename.");
    g_free(stamp);
    g_free(png);
    return result;
}

static void image_paste_worker(GTask *task, gpointer source, gpointer data, GCancellable *cancel) {
    (void)source; (void)cancel;
    ImagePaste *paste = data;
    GError *error = NULL;
    GFile *file = save_clipboard_image(paste->directory, paste->image, &error);
    if (file) g_task_return_pointer(task, file, g_object_unref);
    else g_task_return_error(task, error);
}

static void image_paste_done(GObject *source, GAsyncResult *result, gpointer data) {
    (void)source; (void)data;
    GError *error = NULL;
    GFile *file = g_task_propagate_pointer(G_TASK(result), &error);
    if (file) {
        gchar *name = g_file_get_basename(file);
        send_dunst_notice("image-x-generic-symbolic", "Screenshot pasted", name, FALSE);
        g_free(name);
        g_object_unref(file);
    } else {
        send_dunst_notice("dialog-error-symbolic", "Could not paste image", error->message, TRUE);
        g_error_free(error);
    }
}

static void clipboard_image_received(GtkClipboard *clipboard, GdkPixbuf *image, gpointer data) {
    (void)clipboard;
    ImagePaste *paste = data;
    if (!image) {
        send_dunst_notice("dialog-error-symbolic", "Could not paste image",
                          "The clipboard image is no longer available. Copy it again and retry.", TRUE);
        image_paste_free(paste);
        return;
    }
    paste->image = g_object_ref(image);
    GTask *task = g_task_new(NULL, NULL, image_paste_done, NULL);
    g_task_set_task_data(task, paste, image_paste_free);
    g_task_run_in_thread(task, image_paste_worker);
    g_object_unref(task);
}

static GFile *image_paste_directory(WinCtx *wctx, gboolean into_folder) {
    if (into_folder) {
        GList *files = get_selected_files_copy(wctx);
        GFile *directory = NULL;
        if (files && !files->next && thunarx_file_info_is_directory(files->data))
            directory = thunarx_file_info_get_location(files->data);
        if (files) thunarx_file_info_list_free(files);
        return directory;
    }
    GtkWidget *view = get_active_standard_view(wctx);
    if (!view || !g_object_class_find_property(G_OBJECT_GET_CLASS(view), "current-directory"))
        return NULL;
    ThunarxFileInfo *info = NULL;
    g_object_get(view, "current-directory", &info, NULL);
    if (!info) return NULL;
    GFile *directory = thunarx_file_info_get_location(info);
    g_object_unref(info);
    return directory;
}

static gboolean try_paste_image(WinCtx *wctx, gboolean into_folder) {
    if (!wctx) return FALSE;
    /* Snapshot the destination before the clipboard wait's nested main loop:
     * tabs and even the originating window can change while an owner replies. */
    GFile *directory = image_paste_directory(wctx, into_folder);
    if (!directory) return FALSE;
    GtkClipboard *clipboard = gtk_clipboard_get_for_display(
        gtk_widget_get_display(GTK_WIDGET(wctx->win)), GDK_SELECTION_CLIPBOARD);
    if (!clipboard_has_image(clipboard)) {
        g_object_unref(directory);
        return FALSE;
    }
    ImagePaste *paste = g_new0(ImagePaste, 1);
    paste->directory = directory;
    gtk_clipboard_request_image(clipboard, clipboard_image_received, paste);
    return TRUE;
}
