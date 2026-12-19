#!/bin/bash
cd /opt/Linuwu-Sense || exit 1

for kernel_dir in /usr/lib/modules/*; do
    if [ -d "$kernel_dir/build" ]; then
        kver=$(basename "$kernel_dir")
        echo "--> Building linuwu_sense module for kernel: $kver"
        make -C "$kernel_dir/build" M=/opt/Linuwu-Sense clean
        if grep -q "CONFIG_CC_IS_CLANG=y" "$kernel_dir/build/.config" 2>/dev/null; then
            make -C "$kernel_dir/build" M=/opt/Linuwu-Sense LLVM=1 modules
        else
            make -C "$kernel_dir/build" M=/opt/Linuwu-Sense modules
        fi
        install -d "$kernel_dir/kernel/drivers/platform/x86"
        install -m 644 /opt/Linuwu-Sense/src/linuwu_sense.ko "$kernel_dir/kernel/drivers/platform/x86/"
        depmod -a "$kver"
    fi
done

modprobe linuwu_sense 2>/dev/null || true
systemctl restart damx-daemon.service 2>/dev/null || true
