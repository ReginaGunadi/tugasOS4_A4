#!/bin/bash
IMG_FILE="lab_disk.img"
MOUNT_DIR="/mnt/lab"

# Unmount direktori yang terhubung
if mountpoint -q "$MOUNT_DIR"; then
    sudo umount "$MOUNT_DIR"
    echo "Berhasil unmount dengan $MOUNT_DIR"
else
    echo "Sudah berhasil unmount"
fi

# Putus hubungan ke loop device
LOOP_DEV=$(losetup -j "$IMG_FILE" | cut -d: -f1 | head -n1) # Supaya yang diambil cuma nama devicenya aja 
if [ -n "$LOOP_DEV" ]; then
    sudo losetup -d "$LOOP_DEV"
    echo "Loop device dilepas: $LOOP_DEV"
else
    echo "Loop device sudah berhasil dilepas"
fi

# Menghapus file img yang dibuat
if [ -f "$IMG_FILE" ]; then
    rm -f "$IMG_FILE"
    echo "Menghapus image disk (64 MB)"
else
    echo "Sudah menghapus image disk (64 MB)"
fi