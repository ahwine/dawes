/* Headless regression checks for the image paste implementation. */
#include "thunar-diskbar.c"
#include <glib/gstdio.h>

static GdkPixbuf *test_image(guint32 rgba) {
    GdkPixbuf *image = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, 3, 2);
    gdk_pixbuf_fill(image, rgba);
    return image;
}

static void test_formats(void) {
    GdkAtom image[] = {gdk_atom_intern_static_string("image/png")};
    GdkAtom text[] = {gdk_atom_intern_static_string("UTF8_STRING")};
    GdkAtom file_and_image[] = {image[0], gdk_atom_intern_static_string("text/uri-list")};
    GdkAtom cut_and_image[] = {image[0], gdk_atom_intern_static_string("x-special/gnome-copied-files")};
    g_assert_true(clipboard_targets_are_image(image, G_N_ELEMENTS(image)));
    g_assert_false(clipboard_targets_are_image(text, G_N_ELEMENTS(text)));
    g_assert_false(clipboard_targets_are_image(file_and_image, G_N_ELEMENTS(file_and_image)));
    g_assert_false(clipboard_targets_are_image(cut_and_image, G_N_ELEMENTS(cut_and_image)));
    g_assert_false(clipboard_targets_are_image(NULL, -1));
    g_assert_false(clipboard_targets_are_image(NULL, 0));
}

static void test_save_and_collision(void) {
    GError *error = NULL;
    gchar *path = g_dir_make_tmp("thunar-image-test-XXXXXX", &error);
    g_assert_no_error(error);
    GFile *directory = g_file_new_for_path(path);
    GdkPixbuf *first = test_image(0x12345678);
    GdkPixbuf *second = test_image(0xabcdef12);
    GFile *a = save_clipboard_image(directory, first, &error);
    g_assert_no_error(error);
    GFile *b = save_clipboard_image(directory, second, &error);
    g_assert_no_error(error);
    g_assert_nonnull(a);
    g_assert_nonnull(b);
    g_assert_false(g_file_equal(a, b));
    GFile *files[] = {a, b};
    GdkPixbuf *images[] = {first, second};
    for (guint i = 0; i < G_N_ELEMENTS(files); i++) {
        gchar *filename = g_file_get_path(files[i]);
        g_assert_true(g_str_has_suffix(filename, ".png"));
        png_image decoder = {0};
        decoder.version = PNG_IMAGE_VERSION;
        g_assert_true(png_image_begin_read_from_file(&decoder, filename));
        g_assert_cmpuint(decoder.width, ==, 3);
        g_assert_cmpuint(decoder.height, ==, 2);
        g_assert_true((decoder.format & PNG_FORMAT_FLAG_ALPHA) != 0);
        decoder.format = PNG_FORMAT_RGBA;
        guint8 pixels[24];
        g_assert_true(png_image_finish_read(&decoder, NULL, pixels, 0, NULL));
        g_assert_cmpmem(pixels, 12,
                       gdk_pixbuf_get_pixels(images[i]), 12);
        g_assert_true(g_file_delete(files[i], NULL, &error));
        g_assert_no_error(error);
        png_image_free(&decoder);
        g_free(filename);
        g_object_unref(files[i]);
        g_object_unref(images[i]);
    }
    g_object_unref(directory);
    g_assert_cmpint(g_rmdir(path), ==, 0);
    g_free(path);
}

static gpointer concurrent_save(gpointer data) {
    GError *error = NULL;
    GdkPixbuf *image = test_image(0x123456ff);
    GFile *file = save_clipboard_image(data, image, &error);
    g_assert_no_error(error);
    g_assert_nonnull(file);
    g_object_unref(image);
    return file;
}

static void test_concurrent_pastes(void) {
    GError *error = NULL;
    gchar *path = g_dir_make_tmp("thunar-concurrent-test-XXXXXX", &error);
    g_assert_no_error(error);
    GFile *directory = g_file_new_for_path(path);
    GThread *threads[12];
    GFile *files[G_N_ELEMENTS(threads)];
    GHashTable *paths = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    for (guint i = 0; i < G_N_ELEMENTS(threads); i++)
        threads[i] = g_thread_new("paste-test", concurrent_save, directory);
    for (guint i = 0; i < G_N_ELEMENTS(threads); i++) {
        files[i] = g_thread_join(threads[i]);
        g_assert_true(g_hash_table_add(paths, g_file_get_path(files[i])));
    }
    for (guint i = 0; i < G_N_ELEMENTS(threads); i++) {
        g_assert_true(g_file_delete(files[i], NULL, &error));
        g_assert_no_error(error);
        g_object_unref(files[i]);
    }
    g_hash_table_unref(paths);
    g_object_unref(directory);
    g_assert_cmpint(g_rmdir(path), ==, 0);
    g_free(path);
}

static void test_failed_save(void) {
    GError *error = NULL;
    gchar *path = g_dir_make_tmp("thunar-failure-test-XXXXXX", &error);
    g_assert_no_error(error);
    GFile *directory = g_file_new_for_path(path);
    GdkPixbuf *image = test_image(0x123456ff);
    g_assert_cmpint(g_chmod(path, 0500), ==, 0);
    g_assert_null(save_clipboard_image(directory, image, &error));
    g_assert_error(error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED);
    g_clear_error(&error);
    g_assert_cmpint(g_chmod(path, 0700), ==, 0);
    GDir *dir = g_dir_open(path, 0, &error);
    g_assert_no_error(error);
    g_assert_null(g_dir_read_name(dir));
    g_dir_close(dir);
    g_assert_cmpint(g_rmdir(path), ==, 0);
    g_assert_null(save_clipboard_image(directory, image, &error));
    g_assert_error(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND);
    g_clear_error(&error);
    g_object_unref(image);
    g_object_unref(directory);
    g_free(path);
}

static void test_gtk_hook_contract(void) {
    g_type_class_ref(GTK_TYPE_MENU_ITEM);
    GSignalQuery query;
    g_signal_query(g_signal_lookup("activate", GTK_TYPE_MENU_ITEM), &query);
    g_assert_true((query.signal_flags & G_SIGNAL_RUN_FIRST) != 0);
    const char *signals[] = {"map", "realize"};
    for (guint i = 0; i < G_N_ELEMENTS(signals); i++) {
        g_signal_query(g_signal_lookup(signals[i], GTK_TYPE_WIDGET), &query);
        g_assert_cmpuint(query.signal_id, !=, 0);
        g_assert_false((query.signal_flags & G_SIGNAL_NO_HOOKS) != 0);
    }
}

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/clipboard/format-priority", test_formats);
    g_test_add_func("/clipboard/png-and-unique-names", test_save_and_collision);
    g_test_add_func("/clipboard/concurrent-pastes", test_concurrent_pastes);
    g_test_add_func("/clipboard/save-failure", test_failed_save);
    g_test_add_func("/clipboard/gtk-hook-contract", test_gtk_hook_contract);
    return g_test_run();
}
