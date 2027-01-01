#include "thunar-diskbar.c"

static void test_cluster_geometry(void) {
    const guint64 capacity = 16 * USB_GIB;
    g_assert_true(usb_cluster_valid(USB_FAT32, 4096, 512, capacity));
    g_assert_false(usb_cluster_valid(USB_FAT32, 4096, 512, 128 * USB_MIB));
    g_assert_false(usb_cluster_valid(USB_FAT16, 32768, 512, capacity));
    g_assert_true(usb_cluster_valid(USB_FAT16, 4096, 512, 64 * USB_MIB));
    g_assert_false(usb_cluster_valid(USB_NTFS, 512, 4096, capacity));
    g_assert_true(usb_cluster_valid(USB_NTFS, 2 * USB_MIB, 512, capacity));
    g_assert_true(usb_cluster_valid(USB_FAT32, 65536, 512, capacity));
    g_assert_false(usb_cluster_valid(USB_EXFAT, 6000, 512, capacity));
    g_assert_true(usb_cluster_valid(USB_EXFAT, 32 * USB_MIB, 4096, capacity));
    guint unit = usb_default_fat_cluster(USB_FAT32, 512, capacity);
    g_assert_true(usb_cluster_valid(USB_FAT32, unit, 512, capacity));
}

static void test_volume_labels(void) {
    g_assert_true(usb_label_valid(USB_FAT32, "BUDI 2027"));
    g_assert_true(usb_label_valid(USB_NTFS, ""));
    g_assert_true(usb_label_valid(USB_EXFAT, "Aksara日本"));
    g_assert_false(usb_label_valid(USB_FAT16, "日本"));
    g_assert_false(usb_label_valid(USB_FAT32, "DRIVE/FILES"));
    g_assert_false(usb_label_valid(USB_FAT32, "DUA BELAS KB"));
    g_assert_false(usb_label_valid(USB_EXFAT, "BUDI       "));
}

static void test_udisks_arguments(void) {
    g_autoptr(UDisksObjectSkeleton) object = udisks_object_skeleton_new("/org/freedesktop/UDisks2/Test");
    UsbFormatTarget target = {.object = UDISKS_OBJECT(object), .sector = 512, .capacity = 16 * USB_GIB};
    UsbFormatUi ui = {.target = &target};
    UsbFormatRequest req = {.ui = &ui, .type = USB_FAT32, .cluster = 4096, .label = "BUDI", .quick = TRUE};
    g_autoptr(GVariant) options = g_variant_ref_sink(usb_format_options(&target, &req));
    g_auto(GStrv) args = NULL;
    g_assert_true(g_variant_lookup(options, "mkfs-args", "^as", &args));
    const char *const fat_args[] = {"-F", "32", "-s", "8", NULL};
    g_assert_true(g_strv_equal((const char *const *)args, fat_args));
    const char *value;
    g_assert_false(g_variant_lookup(options, "erase", "&s", &value));

    g_clear_pointer(&options, g_variant_unref);
    g_clear_pointer(&args, g_strfreev);
    req.type = USB_NTFS;
    req.quick = FALSE;
    req.compression = TRUE;
    options = g_variant_ref_sink(usb_format_options(&target, &req));
    g_assert_true(g_variant_lookup(options, "mkfs-args", "^as", &args));
    const char *const ntfs_args[] = {"-c", "4096", "-C", NULL};
    g_assert_true(g_strv_equal((const char *const *)args, ntfs_args));
    g_assert_true(g_variant_lookup(options, "erase", "&s", &value));
    g_assert_cmpstr(value, ==, "zero");
}

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/format/cluster-geometry", test_cluster_geometry);
    g_test_add_func("/format/volume-labels", test_volume_labels);
    g_test_add_func("/format/udisks-arguments", test_udisks_arguments);
    return g_test_run();
}
