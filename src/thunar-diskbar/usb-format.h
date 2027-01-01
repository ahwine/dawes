/* The USB format form lives in the owner's progress overlay. UDisks owns the
   destructive operation and authorization. No raw device is opened here. */

#define USB_GIB (G_GUINT64_CONSTANT(1024) * 1024 * 1024)
#define USB_MIB (1024u * 1024u)

typedef enum {
    USB_FAT32,
    USB_EXFAT,
    USB_NTFS,
    USB_FAT16,
    USB_FS_COUNT
} UsbFilesystem;

typedef struct {
    const char *name;
    const char *udisks_name;
    guint largest_cluster;
} UsbFormatType;

static const UsbFormatType usb_format_types[] = {
    [USB_FAT32] = {"FAT32", "vfat", 65536},
    [USB_EXFAT] = {"exFAT", "exfat", 32 * USB_MIB},
    [USB_NTFS]  = {"NTFS", "ntfs", 2 * USB_MIB},
    [USB_FAT16] = {"FAT (FAT16)", "vfat", 65536},
};

typedef struct {
    UDisksClient *client;
    UDisksObject *object;
    char *device;
    char *uuid;
    guint64 capacity;
    guint sector;
} UsbFormatTarget;

typedef struct {
    UsbFormatTarget *target;
    GtkWidget *row, *form, *filesystem, *cluster, *label, *quick, *compression;
    GtkWidget *status, *status_line, *spinner, *start, *cancel, *actions;
    char *display_name;
    gboolean supported[USB_FS_COUNT];
    gboolean confirming, running, closed, finished, wide;
    GApplication *application;
} UsbFormatUi;

typedef struct {
    UsbFormatUi *ui;
    UsbFilesystem type;
    guint cluster;
    char *label;
    gboolean quick, compression;
} UsbFormatRequest;

static gboolean usb_is_fat(UsbFilesystem type) {
    return type == USB_FAT32 || type == USB_FAT16;
}

static guint usb_logical_sector(const char *path, dev_t *device_number) {
    struct stat st;
    if (!path || stat(path, &st) != 0 || !S_ISBLK(st.st_mode)) return 0;

    struct udev *udev = udev_new();
    struct udev_device *block = udev ? udev_device_new_from_devnum(udev, 'b', st.st_rdev) : NULL;
    guint sector = 0;
    if (block && udev_device_get_parent_with_subsystem_devtype(block, "usb", "usb_device")) {
        const char *size = udev_device_get_sysattr_value(block, "queue/logical_block_size");
        struct udev_device *disk = udev_device_get_parent_with_subsystem_devtype(block, "block", "disk");
        if (!size && disk) size = udev_device_get_sysattr_value(disk, "queue/logical_block_size");
        if (size) sector = (guint)g_ascii_strtoull(size, NULL, 10);
    }
    if (block) udev_device_unref(block);
    if (udev) udev_unref(udev);
    if (device_number) *device_number = st.st_rdev;
    return sector == 512 || sector == 1024 || sector == 2048 || sector == 4096 ? sector : 0;
}

static gboolean usb_label_valid(UsbFilesystem type, const char *label) {
    if (label[0] == ' ' || (label[0] && label[strlen(label) - 1] == ' ')) return FALSE;
    glong units = 0;
    g_autofree gunichar2 *utf16 = g_utf8_to_utf16(label, -1, NULL, &units, NULL);
    if (!utf16 || units > (type == USB_NTFS ? 32 : 11)) return FALSE;
    const char *invalid = usb_is_fat(type) ? "\"*+,./:;<=>?[\\]|" : "\"*/:<>?\\|";
    for (const char *p = label; *p; ++p) {
        if ((guchar)*p < 0x20 || *p == 0x7f || strchr(invalid, *p) ||
            (usb_is_fat(type) && !g_ascii_isprint(*p)))
            return FALSE;
    }
    return TRUE;
}

static gboolean usb_cluster_valid(UsbFilesystem type, guint unit, guint sector, guint64 capacity) {
    if (!sector || unit < sector || unit > usb_format_types[type].largest_cluster ||
        unit % sector != 0 || (unit & (unit - 1)) != 0)
        return FALSE;

    if (type == USB_NTFS) return capacity >= 2 * USB_MIB && capacity / unit >= 64;
    if (type == USB_EXFAT) return capacity >= 2 * USB_MIB && capacity / unit >= 16;

    if (capacity / sector > G_MAXUINT32) return FALSE;
    /* Deduct boot/root space and both FATs before testing the minimum count. */
    guint entry_bytes = type == USB_FAT32 ? 4 : 2;
    guint reserved_sectors = type == USB_FAT32 ? 32 : 34;
    guint64 raw_clusters = capacity / unit;
    guint64 fat_bytes = ((raw_clusters + 2) * entry_bytes + sector - 1) / sector * sector;
    guint64 reserved_bytes = 2 * fat_bytes + (guint64)reserved_sectors * sector;
    if (capacity <= reserved_bytes) return FALSE;
    guint64 clusters = (capacity - reserved_bytes) / unit;
    return type == USB_FAT32 ? clusters >= 65525 && raw_clusters < 0x0ffffff5 :
                              clusters >= 4085 && raw_clusters <= 65524;
}

static guint usb_default_fat_cluster(UsbFilesystem type, guint sector, guint64 size) {
    guint preferred = type == USB_FAT16 ? sector :
                      size < 512 * USB_MIB ? sector :
                      size < 8 * USB_GIB ? 4096 :
                      size < 16 * USB_GIB ? 8192 :
                      size < 32 * USB_GIB ? 16384 : 32768;
    for (guint unit = MAX(preferred, sector); unit <= usb_format_types[type].largest_cluster; unit *= 2)
        if (usb_cluster_valid(type, unit, sector, size)) return unit;
    for (guint unit = sector; unit < preferred; unit *= 2)
        if (usb_cluster_valid(type, unit, sector, size)) return unit;
    return 0;
}

static void usb_format_target_free(UsbFormatTarget *target) {
    g_clear_object(&target->object);
    g_clear_object(&target->client);
    g_free(target->device);
    g_free(target->uuid);
    g_free(target);
}

static gboolean usb_has_system_mount(UDisksObject *object) {
    g_autoptr(UDisksFilesystem) filesystem = udisks_object_get_filesystem(object);
    g_auto(GStrv) paths = filesystem ? udisks_filesystem_dup_mount_points(filesystem) : NULL;
    const char *system_dirs[] = {"/", "/home", "/boot", "/usr", "/var", "/run", "/tmp", "/opt", NULL};
    for (guint i = 0; paths && paths[i]; ++i)
        for (guint j = 0; system_dirs[j]; ++j)
            if (g_str_equal(paths[i], system_dirs[j]) || g_str_has_prefix(paths[i], "/boot/"))
                return TRUE;
    return FALSE;
}

static gboolean usb_target_matches(UsbFormatTarget *target) {
    dev_t node;
    if (usb_logical_sector(target->device, &node) != target->sector) return FALSE;
    g_autoptr(UDisksBlock) block = udisks_client_get_block_for_dev(target->client, node);
    if (!block || g_dbus_interface_get_object(G_DBUS_INTERFACE(block)) != G_DBUS_OBJECT(target->object))
        return FALSE;

    g_autofree char *uuid = udisks_block_dup_id_uuid(block);
    g_autofree char *usage = udisks_block_dup_id_usage(block);
    g_autofree char *crypto = udisks_block_dup_crypto_backing_device(block);
    g_autoptr(UDisksPartitionTable) table = udisks_object_get_partition_table(target->object);
    g_autoptr(UDisksPartition) partition = udisks_object_get_partition(target->object);
    g_autoptr(UDisksDrive) drive = udisks_client_get_drive_for_block(target->client, block);
    g_autofree char *bus = drive ? udisks_drive_dup_connection_bus(drive) : NULL;

    return g_strcmp0(bus, "usb") == 0 && !udisks_block_get_hint_system(block) &&
           !udisks_block_get_read_only(block) && !table &&
           (!partition || udisks_partition_get_offset(partition) > 0) &&
           udisks_block_get_size(block) == target->capacity &&
           g_strcmp0(crypto, "/") == 0 && g_strcmp0(usage, "filesystem") == 0 &&
           g_strcmp0(uuid, target->uuid) == 0 && !usb_has_system_mount(target->object);
}

static UsbFormatTarget *usb_format_target_new(GVolume *volume) {
    g_autoptr(GVolumeMonitor) monitor = g_volume_monitor_get();
    GList *volumes = g_volume_monitor_get_volumes(monitor);
    gboolean connected = g_list_find(volumes, volume) != NULL;
    g_list_free_full(volumes, g_object_unref);
    if (!connected) return NULL;

    UsbFormatTarget *target = g_new0(UsbFormatTarget, 1);
    target->device = g_volume_get_identifier(volume, G_VOLUME_IDENTIFIER_KIND_UNIX_DEVICE);
    dev_t node;
    target->sector = usb_logical_sector(target->device, &node);
    if (target->sector) target->client = udisks_client_new_sync(NULL, NULL);
    g_autoptr(UDisksBlock) block = target->client ? udisks_client_get_block_for_dev(target->client, node) : NULL;
    if (block) {
        target->object = UDISKS_OBJECT(g_dbus_interface_dup_object(G_DBUS_INTERFACE(block)));
        target->capacity = udisks_block_get_size(block);
        target->uuid = udisks_block_dup_id_uuid(block);
        if (target->object && usb_target_matches(target)) return target;
    }
    usb_format_target_free(target);
    return NULL;
}

static gboolean usb_can_format(UsbFormatTarget *target, UsbFilesystem type) {
    g_autoptr(GVariant) available = NULL;
    UDisksManager *manager = udisks_client_get_manager(target->client);
    if (!manager || !udisks_manager_call_can_format_sync(manager, usb_format_types[type].udisks_name,
                                                         &available, NULL, NULL))
        return FALSE;
    gboolean enabled;
    g_variant_get_child(available, 0, "b", &enabled);
    return enabled;
}

static GVariant *usb_format_options(UsbFormatTarget *target, UsbFormatRequest *request) {
    GVariantBuilder options;
    g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
    if (*request->label)
        g_variant_builder_add(&options, "{sv}", "label", g_variant_new_string(request->label));
    if (!request->quick)
        g_variant_builder_add(&options, "{sv}", "erase", g_variant_new_string("zero"));
    g_autoptr(UDisksPartition) partition = udisks_object_get_partition(target->object);
    if (partition)
        g_variant_builder_add(&options, "{sv}", "update-partition-type", g_variant_new_boolean(TRUE));

    const char *args[6] = {0};
    guint argc = 0;
    guint unit = request->cluster;
    g_autofree char *unit_text = NULL;
    if (usb_is_fat(request->type)) {
        args[argc++] = "-F";
        args[argc++] = request->type == USB_FAT16 ? "16" : "32";
        if (!unit)
            unit = usb_default_fat_cluster(request->type, target->sector, target->capacity);
        unit_text = g_strdup_printf("%u", unit / target->sector);
        args[argc++] = "-s";
        args[argc++] = unit_text;
    } else if (unit) {
        unit_text = g_strdup_printf("%u", unit);
        args[argc++] = "-c";
        args[argc++] = unit_text;
    }
    if (request->compression) args[argc++] = "-C";
    if (argc)
        g_variant_builder_add(&options, "{sv}", "mkfs-args", g_variant_new_strv(args, argc));
    return g_variant_builder_end(&options);
}

static GHashTable *usb_formats_running;

static gboolean usb_filesystem_mounted(UDisksFilesystem *filesystem) {
    g_auto(GStrv) paths = filesystem ? udisks_filesystem_dup_mount_points(filesystem) : NULL;
    return paths && paths[0];
}

static void usb_format_run(GTask *task, UsbFormatTarget *target, UsbFormatRequest *request) {
    g_autoptr(GError) error = NULL;
    if (!usb_target_matches(request->ui->target) || !usb_target_matches(target) ||
        !usb_can_format(target, request->type)) {
        g_task_return_new_error(task, G_IO_ERROR, G_IO_ERROR_FAILED,
                                "The device or formatting support has changed. Reopen Format from the sidebar.");
        return;
    }
    g_autoptr(UDisksFilesystem) filesystem = udisks_object_get_filesystem(target->object);
    gboolean mounted = usb_filesystem_mounted(filesystem);
    if (mounted && !udisks_filesystem_call_unmount_sync(filesystem, g_variant_new_array(G_VARIANT_TYPE("{sv}"), NULL, 0),
                                                        NULL, &error)) {
        g_dbus_error_strip_remote_error(error);
        g_task_return_new_error(task, G_IO_ERROR, G_IO_ERROR_BUSY,
                                "Could not unmount the volume. Close any files open on the device. %s", error->message);
        return;
    }

    udisks_client_settle(target->client);
    g_clear_object(&filesystem);
    filesystem = udisks_object_get_filesystem(target->object);
    if (!usb_target_matches(target) || usb_filesystem_mounted(filesystem)) {
        g_task_return_new_error(task, G_IO_ERROR, G_IO_ERROR_BUSY,
                                "The volume changed or was mounted again. Formatting stopped before writing.");
        return;
    }

    g_autoptr(UDisksBlock) block = udisks_object_get_block(target->object);
    if (!block) {
        g_task_return_new_error(task, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "The USB device was disconnected.");
        return;
    }
    const UsbFormatType *type = &usb_format_types[request->type];
    g_autoptr(GVariant) reply = g_dbus_proxy_call_sync(G_DBUS_PROXY(block), "Format",
        g_variant_new("(s@a{sv})", type->udisks_name, usb_format_options(target, request)),
        G_DBUS_CALL_FLAGS_ALLOW_INTERACTIVE_AUTHORIZATION, G_MAXINT, NULL, &error);
    udisks_client_settle(target->client);
    g_autoptr(UDisksObject) current = udisks_client_get_object(target->client,
                                             g_dbus_object_get_object_path(G_DBUS_OBJECT(target->object)));
    gboolean same_object = current == target->object;
    g_autofree char *detected = same_object ? udisks_block_dup_id_type(block) : NULL;
    g_autofree char *version = same_object ? udisks_block_dup_id_version(block) : NULL;
    gboolean valid = g_strcmp0(detected, type->udisks_name) == 0 &&
                     (!usb_is_fat(request->type) ||
                      g_strcmp0(version, request->type == USB_FAT32 ? "FAT32" : "FAT16") == 0);
    if (!reply) {
        g_autofree char *new_uuid = same_object ? udisks_block_dup_id_uuid(block) : NULL;
        g_dbus_error_strip_remote_error(error);
        g_task_return_new_error(task, G_IO_ERROR, G_IO_ERROR_FAILED, "%s %s",
            valid && g_strcmp0(new_uuid, target->uuid) != 0 ?
                "The new file system was detected, but UDisks reported an error." :
                "Formatting did not complete successfully.", error->message);
        return;
    }
    if (!valid) {
        g_task_return_new_error(task, G_IO_ERROR, G_IO_ERROR_FAILED,
                                "The command finished, but the new file system could not be verified.");
        return;
    }

    g_clear_object(&filesystem);
    filesystem = udisks_object_get_filesystem(target->object);
    if (mounted && filesystem && !usb_filesystem_mounted(filesystem)) {
        if (!udisks_filesystem_call_mount_sync(filesystem, g_variant_new_array(G_VARIANT_TYPE("{sv}"), NULL, 0),
                                               NULL, NULL, &error)) {
            udisks_client_settle(target->client);
            if (!usb_filesystem_mounted(filesystem)) {
                g_dbus_error_strip_remote_error(error);
                g_task_return_pointer(task, g_strdup_printf("Formatted as %s. The volume could not be mounted. %s",
                                                           type->name, error->message), g_free);
                return;
            }
        }
    }
    g_task_return_pointer(task, g_strdup_printf("Formatted as %s.", type->name), g_free);
}

static void usb_format_worker(GTask *task, gpointer widget, gpointer data, GCancellable *unused) {
    (void)widget;
    (void)unused;
    UsbFormatRequest *request = data;
    UsbFormatTarget target = *request->ui->target;
    const char *path = g_dbus_object_get_object_path(G_DBUS_OBJECT(target.object));
    g_autoptr(GError) error = NULL;

    /* Keep UDisks signal delivery and settle() on the worker's context. */
    g_autoptr(GMainContext) context = g_main_context_new();
    g_main_context_push_thread_default(context);
    target.client = udisks_client_new_sync(NULL, &error);
    target.object = target.client ? udisks_client_get_object(target.client, path) : NULL;
    if (target.object)
        usb_format_run(task, &target, request);
    else if (error)
        g_task_return_error(task, g_steal_pointer(&error));
    else
        g_task_return_new_error(task, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "The USB device is unavailable.");

    g_clear_object(&target.object);
    g_clear_object(&target.client);
    g_main_context_pop_thread_default(context);
}

static void usb_format_ui_free(gpointer data) {
    UsbFormatUi *ui = data;
    usb_format_target_free(ui->target);
    g_free(ui->display_name);
    g_free(ui);
}

static void usb_format_request_free(gpointer data) {
    UsbFormatRequest *request = data;
    g_free(request->label);
    g_free(request);
}

static void usb_format_status(UsbFormatUi *ui, const char *message) {
    gtk_label_set_text(GTK_LABEL(ui->status), message);
    gtk_widget_set_visible(ui->status_line, *message != '\0' || ui->running);
}

static void usb_format_finished(GObject *row, GAsyncResult *result, gpointer data) {
    (void)row;
    UsbFormatUi *ui = data;
    g_autoptr(GError) error = NULL;
    g_autofree char *message = g_task_propagate_pointer(G_TASK(result), &error);
    g_hash_table_remove(usb_formats_running, ui->target->device);
    ui->running = FALSE;
    ui->finished = TRUE;
    if (!ui->closed) {
        gtk_spinner_stop(GTK_SPINNER(ui->spinner));
        gtk_widget_hide(ui->spinner);
        usb_format_status(ui, error ? error->message : message);
        gtk_widget_hide(ui->start);
        gtk_button_set_label(GTK_BUTTON(ui->cancel), "Close");
        gtk_widget_set_sensitive(ui->cancel, TRUE);
        gtk_widget_grab_focus(ui->cancel);
    }
    if (ui->application) g_application_release(ui->application);
}

static UsbFilesystem usb_selected_filesystem(UsbFormatUi *ui) {
    const char *id = gtk_combo_box_get_active_id(GTK_COMBO_BOX(ui->filesystem));
    return id ? (UsbFilesystem)g_ascii_strtoull(id, NULL, 10) : USB_FS_COUNT;
}

static guint usb_selected_cluster(UsbFormatUi *ui) {
    const char *id = gtk_combo_box_get_active_id(GTK_COMBO_BOX(ui->cluster));
    return id ? (guint)g_ascii_strtoull(id, NULL, 10) : 0u;
}

static void usb_format_refresh(UsbFormatUi *ui) {
    UsbFilesystem type = usb_selected_filesystem(ui);
    guint unit = usb_selected_cluster(ui);
    gboolean label_ok = type < USB_FS_COUNT &&
        usb_label_valid(type, gtk_entry_get_text(GTK_ENTRY(ui->label)));
    gboolean show_compression = type == USB_NTFS && (!unit || unit <= 4096) && ui->target->sector <= 4096;
    GtkWidget *compression_row = gtk_widget_get_parent(ui->compression);
    gtk_widget_set_visible(compression_row, show_compression);
    gtk_widget_set_sensitive(ui->start, label_ok);
    usb_format_status(ui, type >= USB_FS_COUNT ?
                       "No supported file system is available for this volume size." : !label_ok ?
                       (usb_is_fat(type) ? "Use up to 11 ASCII characters for a FAT label. Avoid reserved punctuation." :
                        type == USB_EXFAT ? "Use up to 11 UTF-16 code units for an exFAT label. Avoid reserved punctuation." :
                        "Use up to 32 UTF-16 code units for an NTFS label. Avoid reserved punctuation.") : "");
}

static void usb_format_value_changed(GtkWidget *widget, gpointer data) {
    (void)widget;
    usb_format_refresh(data);
}

static void usb_format_filesystem_changed(GtkComboBox *combo, gpointer data) {
    (void)combo;
    UsbFormatUi *ui = data;
    UsbFilesystem type = usb_selected_filesystem(ui);
    gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(ui->cluster));
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(ui->cluster), "0", "Default size");
    if (type < USB_FS_COUNT) {
        UsbFormatTarget *target = ui->target;
        for (guint unit = target->sector; unit <= usb_format_types[type].largest_cluster; unit *= 2) {
            if (!usb_cluster_valid(type, unit, target->sector, target->capacity)) continue;
            g_autofree char *id = g_strdup_printf("%u", unit);
            g_autofree char *name = unit >= USB_MIB ? g_strdup_printf("%u MiB", unit / USB_MIB) :
                                    unit >= 1024 ? g_strdup_printf("%u KiB", unit / 1024) :
                                    g_strdup_printf("%u byte", unit);
            gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(ui->cluster), id, name);
        }
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(ui->cluster), 0);
    usb_format_refresh(ui);
}

static void usb_format_reset(GtkButton *button, gpointer data) {
    (void)button;
    UsbFormatUi *ui = data;
    g_autoptr(UDisksBlock) block = udisks_object_get_block(ui->target->object);
    if (!block) {
        gtk_widget_set_sensitive(ui->start, FALSE);
        usb_format_status(ui, "The USB device was disconnected.");
        return;
    }
    const char *id = udisks_block_get_id_type(block);
    const char *version = udisks_block_get_id_version(block);
    UsbFilesystem preferred = g_strcmp0(id, "ntfs") == 0 ? USB_NTFS :
                              g_strcmp0(id, "vfat") == 0 && g_strcmp0(version, "FAT16") == 0 ? USB_FAT16 :
                              g_strcmp0(id, "vfat") == 0 ? USB_FAT32 : USB_EXFAT;
    if (!ui->supported[preferred] && ui->supported[USB_EXFAT]) preferred = USB_EXFAT;
    char fs_id[8];
    g_snprintf(fs_id, sizeof fs_id, "%d", preferred);
    if (!ui->supported[preferred] || !gtk_combo_box_set_active_id(GTK_COMBO_BOX(ui->filesystem), fs_id))
        gtk_combo_box_set_active(GTK_COMBO_BOX(ui->filesystem), 0);

    gtk_combo_box_set_active(GTK_COMBO_BOX(ui->cluster), 0);
    gtk_switch_set_active(GTK_SWITCH(ui->quick), TRUE);
    gtk_switch_set_active(GTK_SWITCH(ui->compression), FALSE);
    UsbFilesystem type = usb_selected_filesystem(ui);
    const char *label = udisks_block_get_id_label(block);
    gtk_entry_set_text(GTK_ENTRY(ui->label), label && type < USB_FS_COUNT && usb_label_valid(type, label) ? label : "");
    usb_format_refresh(ui);
}

static void usb_format_cancel(GtkButton *button, gpointer data) {
    (void)button;
    UsbFormatUi *ui = data;
    if (ui->running) return;
    if (!ui->confirming || ui->finished) {
        gtk_widget_destroy(ui->row);
        return;
    }
    ui->confirming = FALSE;
    gtk_widget_set_sensitive(ui->form, TRUE);
    gtk_button_set_label(GTK_BUTTON(ui->start), "Continue");
    gtk_button_set_label(GTK_BUTTON(ui->cancel), "Cancel");
    usb_format_refresh(ui);
}

static void usb_format_start(GtkButton *button, gpointer data) {
    UsbFormatUi *ui = data;
    if (ui->running || ui->finished) return;
    UsbFilesystem type = usb_selected_filesystem(ui);
    const char *label = gtk_entry_get_text(GTK_ENTRY(ui->label));
    guint unit = usb_selected_cluster(ui);
    if (type >= USB_FS_COUNT || !ui->supported[type] || !usb_label_valid(type, label) ||
        (unit && !usb_cluster_valid(type, unit, ui->target->sector, ui->target->capacity)))
        return;

    if (!ui->confirming) {
        ui->confirming = TRUE;
        gtk_widget_set_sensitive(ui->form, FALSE);
        gtk_button_set_label(button, "Format");
        gtk_button_set_label(GTK_BUTTON(ui->cancel), "Back");
        g_autofree char *warning = g_strdup_printf("Formatting %s (%s) will erase all data on the volume.",
                                                    ui->display_name, ui->target->device);
        usb_format_status(ui, warning);
        gtk_widget_grab_focus(ui->cancel);
        return;
    }

    if (!usb_formats_running)
        usb_formats_running = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    if (g_hash_table_contains(usb_formats_running, ui->target->device)) {
        usb_format_status(ui, "This device is already being formatted in another window.");
        return;
    }
    g_hash_table_add(usb_formats_running, g_strdup(ui->target->device));
    ui->running = TRUE;
    gtk_widget_set_sensitive(GTK_WIDGET(button), FALSE);
    gtk_widget_set_sensitive(ui->cancel, FALSE);
    gtk_widget_show(ui->spinner);
    gtk_spinner_start(GTK_SPINNER(ui->spinner));
    usb_format_status(ui, "Formatting the volume. Keep the device connected.");

    UsbFormatRequest *request = g_new0(UsbFormatRequest, 1);
    request->ui = ui;
    request->type = type;
    request->cluster = unit;
    request->label = usb_is_fat(type) ? g_ascii_strup(label, -1) : g_strdup(label);
    request->quick = gtk_switch_get_active(GTK_SWITCH(ui->quick));
    request->compression = gtk_widget_is_visible(ui->compression) &&
                           gtk_switch_get_active(GTK_SWITCH(ui->compression));
    ui->application = g_application_get_default();
    if (ui->application) g_application_hold(ui->application);
    g_autoptr(GTask) task = g_task_new(G_OBJECT(ui->row), NULL, usb_format_finished, ui);
    g_task_set_task_data(task, request, usb_format_request_free);
    g_task_run_in_thread(task, usb_format_worker);
}

static GtkWidget *usb_format_append_field(GtkBox *form, const char *name,
                                         GtkWidget *control, gboolean toggle) {
    GtkWidget *label = gtk_label_new_with_mnemonic(name);
    gtk_label_set_xalign(GTK_LABEL(label), 0);
    gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
    gtk_label_set_mnemonic_widget(GTK_LABEL(label), control);
    gtk_style_context_add_class(gtk_widget_get_style_context(label), "usb-format-key");
    GtkWidget *field = gtk_box_new(toggle ? GTK_ORIENTATION_HORIZONTAL : GTK_ORIENTATION_VERTICAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(field), "usb-format-field");
    if (!toggle) g_object_set_data(G_OBJECT(field), "usb-format-field-key", label);
    if (toggle) gtk_widget_set_valign(control, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(field), label, toggle, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(field), control, !toggle, TRUE, 0);
    gtk_box_pack_start(form, field, FALSE, FALSE, 0);
    return field;
}

static void usb_format_resize(GtkWidget *widget, GtkAllocation *allocation, gpointer data) {
    (void)widget;
    UsbFormatUi *ui = data;
    gboolean wide = allocation->width >= 345;
    if (wide == ui->wide) return;
    ui->wide = wide;

    GList *fields = gtk_container_get_children(GTK_CONTAINER(ui->form));
    for (GList *it = fields; it; it = it->next) {
        GtkWidget *field = it->data;
        GtkWidget *label = g_object_get_data(G_OBJECT(field), "usb-format-field-key");
        if (!label) continue;
        gtk_widget_set_size_request(label, wide ? 141 : -1, -1);
        gtk_orientable_set_orientation(GTK_ORIENTABLE(field),
                                       wide ? GTK_ORIENTATION_HORIZONTAL : GTK_ORIENTATION_VERTICAL);
    }
    g_list_free(fields);
    gtk_orientable_set_orientation(GTK_ORIENTABLE(ui->actions),
                                   wide ? GTK_ORIENTATION_HORIZONTAL : GTK_ORIENTATION_VERTICAL);
}

static void usb_format_row_closed(GtkWidget *row, gpointer data) {
    (void)row;
    ((UsbFormatUi *)data)->closed = TRUE;
}

static void open_usb_format_panel(GtkMenuItem *item, GtkWindow *owner) {
    FileProgressPanel *panel = file_progress_get_panel(owner);
    if (!panel || panel->active) return;
    GVolume *volume = g_object_get_data(G_OBJECT(item), "thunar-format-volume");
    UsbFormatTarget *target = usb_format_target_new(volume);
    if (!target) {
        send_dunst_notice("dialog-error-symbolic", "USB volume unavailable",
                          "Select a connected, writable USB volume from the sidebar.", FALSE);
        return;
    }

    UsbFormatUi *ui = g_new0(UsbFormatUi, 1);
    ui->target = target;
    ui->display_name = g_volume_get_name(volume);
    ui->row = gtk_box_new(GTK_ORIENTATION_VERTICAL, 9);
    g_object_set_data_full(G_OBJECT(ui->row), "thunar-usb-format", ui, usb_format_ui_free);
    g_signal_connect(ui->row, "destroy", G_CALLBACK(usb_format_row_closed), ui);

    g_autofree char *capacity = g_format_size_full(target->capacity, G_FORMAT_SIZE_IEC_UNITS);
    GtkWidget *device_card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(device_card), "usb-format-device");
    GtkWidget *device_labels = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
    GtkWidget *device_label = gtk_label_new(ui->display_name);
    gtk_label_set_xalign(GTK_LABEL(device_label), 0);
    gtk_label_set_ellipsize(GTK_LABEL(device_label), PANGO_ELLIPSIZE_END);
    gtk_widget_set_tooltip_text(device_label, ui->display_name);
    gtk_style_context_add_class(gtk_widget_get_style_context(device_label), "usb-format-device-name");
    gtk_box_pack_start(GTK_BOX(device_labels), device_label, FALSE, FALSE, 0);
    GtkWidget *device_path = gtk_label_new(target->device);
    gtk_label_set_xalign(GTK_LABEL(device_path), 0);
    gtk_label_set_ellipsize(GTK_LABEL(device_path), PANGO_ELLIPSIZE_MIDDLE);
    gtk_style_context_add_class(gtk_widget_get_style_context(device_path), "usb-format-meta");
    gtk_box_pack_start(GTK_BOX(device_labels), device_path, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(device_card), device_labels, TRUE, TRUE, 0);
    GtkWidget *device_size = gtk_label_new(capacity);
    gtk_widget_set_valign(device_size, GTK_ALIGN_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(device_size), "usb-format-capacity");
    gtk_box_pack_end(GTK_BOX(device_card), device_size, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ui->row), device_card, FALSE, FALSE, 0);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), 48);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroll), 305);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), TRUE);
    gtk_box_pack_start(GTK_BOX(ui->row), scroll, TRUE, TRUE, 0);
    ui->form = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(ui->form), "usb-format-fields");
    gtk_container_add(GTK_CONTAINER(scroll), ui->form);

    ui->filesystem = gtk_combo_box_text_new();
    gboolean have_vfat = usb_can_format(target, USB_FAT32);
    for (UsbFilesystem type = USB_FAT32; type < USB_FS_COUNT; ++type) {
        gboolean has_geometry = usb_is_fat(type) ?
            usb_default_fat_cluster(type, target->sector, target->capacity) != 0 :
            usb_cluster_valid(type, target->sector, target->sector, target->capacity);
        ui->supported[type] = has_geometry && (usb_is_fat(type) ? have_vfat : usb_can_format(target, type));
        if (ui->supported[type]) {
            char id[8];
            g_snprintf(id, sizeof id, "%d", type);
            gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(ui->filesystem), id, usb_format_types[type].name);
        }
    }
    usb_format_append_field(GTK_BOX(ui->form), "_File system", ui->filesystem, FALSE);
    ui->cluster = gtk_combo_box_text_new();
    usb_format_append_field(GTK_BOX(ui->form), "Allocation _unit size", ui->cluster, FALSE);
    ui->label = gtk_entry_new();
    gtk_entry_set_max_length(GTK_ENTRY(ui->label), 32);
    usb_format_append_field(GTK_BOX(ui->form), "Volume _label", ui->label, FALSE);
    ui->quick = gtk_switch_new();
    gtk_widget_set_tooltip_text(ui->quick, "Turn off to write zeros to the whole volume before formatting.");
    usb_format_append_field(GTK_BOX(ui->form), "_Quick format", ui->quick, TRUE);
    ui->compression = gtk_switch_new();
    usb_format_append_field(GTK_BOX(ui->form), "NTFS _compression", ui->compression, TRUE);

    GtkWidget *footer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget *status_line = ui->status_line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    ui->spinner = gtk_spinner_new();
    gtk_widget_set_valign(ui->spinner, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(status_line), ui->spinner, FALSE, FALSE, 0);
    ui->status = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(ui->status), 0);
    gtk_label_set_line_wrap(GTK_LABEL(ui->status), TRUE);
    gtk_label_set_line_wrap_mode(GTK_LABEL(ui->status), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(ui->status), 44);
    gtk_box_pack_start(GTK_BOX(status_line), ui->status, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(footer), status_line, FALSE, FALSE, 0);
    ui->actions = gtk_box_new(GTK_ORIENTATION_VERTICAL, 7);
    GtkWidget *reset = gtk_button_new_with_label("Restore defaults");
    gtk_widget_set_halign(reset, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(ui->actions), reset, FALSE, FALSE, 0);
    GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 7);
    gtk_widget_set_halign(actions, GTK_ALIGN_END);
    ui->cancel = gtk_button_new_with_label("Cancel");
    ui->start = gtk_button_new_with_label("Continue");
    gtk_style_context_add_class(gtk_widget_get_style_context(ui->start), "usb-format-primary");
    gtk_box_pack_start(GTK_BOX(actions), ui->cancel, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(actions), ui->start, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(ui->actions), actions, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(footer), ui->actions, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ui->row), footer, FALSE, FALSE, 0);
    g_signal_connect(ui->filesystem, "changed", G_CALLBACK(usb_format_filesystem_changed), ui);
    g_signal_connect(ui->cluster, "changed", G_CALLBACK(usb_format_value_changed), ui);
    g_signal_connect(ui->label, "changed", G_CALLBACK(usb_format_value_changed), ui);
    g_signal_connect(reset, "clicked", G_CALLBACK(usb_format_reset), ui);
    g_signal_connect(ui->cancel, "clicked", G_CALLBACK(usb_format_cancel), ui);
    g_signal_connect(ui->start, "clicked", G_CALLBACK(usb_format_start), ui);
    g_signal_connect(ui->row, "size-allocate", G_CALLBACK(usb_format_resize), ui);

    gtk_widget_show_all(ui->row);
    gtk_widget_hide(ui->spinner);
    usb_format_reset(NULL, ui);
    FileProgressRow *added = file_progress_add(owner, ui->row, NULL, "Format volume", NULL);
    if (!added) {
        g_object_ref_sink(ui->row);
        gtk_widget_destroy(ui->row);
        g_object_unref(ui->row);
        return;
    }

    panel->interactive_row = ui->row;
    panel->interactive_cancel = ui->cancel;
    gtk_box_set_child_packing(GTK_BOX(panel->card), panel->rows, TRUE, TRUE, 0, GTK_PACK_START);
    gtk_box_set_child_packing(GTK_BOX(panel->rows), ui->row, TRUE, TRUE, 0, GTK_PACK_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(panel->card), "usb-format-panel");
    gtk_label_set_text(GTK_LABEL(panel->heading), "FORMAT VOLUME");
    g_clear_handle_id(&panel->show_timer, g_source_remove);
    file_progress_show(panel);
    gtk_widget_grab_focus(ui->filesystem);
}

static void add_usb_format_menu_item(GtkWindow *owner, GtkMenuShell *menu, GObject *device) {
    g_autoptr(GObject) backend = NULL;
    g_object_get(device, "device", &backend, NULL);
    if (!G_IS_VOLUME(backend)) return;

    g_autofree char *path = g_volume_get_identifier(G_VOLUME(backend), G_VOLUME_IDENTIFIER_KIND_UNIX_DEVICE);
    if (!usb_logical_sector(path, NULL)) return;

    GtkWidget *item = gtk_menu_item_new_with_label("Format…");
    g_object_set_data_full(G_OBJECT(item), "thunar-format-volume",
                           g_object_ref(backend), g_object_unref);
    g_signal_connect_object(item, "activate", G_CALLBACK(open_usb_format_panel), owner, 0);
    gtk_menu_shell_append(menu, gtk_separator_menu_item_new());
    gtk_menu_shell_append(menu, item);
}
