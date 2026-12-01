#!/bin/bash
IMG_FILE="lab_disk.img"
MOUNT_DIR="/mnt/lab"

# Buat berkas image disk kosong 64 MB (cek dulu apakah file tidak ada)
if [ ! -f "$IMG_FILE" ]; then
    dd if=/dev/zero of=$IMG_FILE bs=1M count=64
    echo "Membuat berkas image disk kosong (64 MB)"
else 
    echo "Berkas image disk kosong (64 MB) sudah dibuat"
fi

# Hubungkan ke loop device (cek dulu apakah ekstrak loop_dev kosong)
LOOP_DEV=$(losetup -j "$IMG_FILE" | cut -d: -f1 | head -n1) # Supaya yang diambil cuma nama devicenya aja 
if [ -z "$LOOP_DEV" ]; then
    LOOP_DEV=$(sudo losetup -f --show "$IMG_FILE")
    echo "Loop device terhubung: $LOOP_DEV"
else 
    echo "Loop device sudah terhubung dengan $LOOP_DEV"
fi

# Bagian mkfs, mkdir, mount (cek dulu apakah belum ada mountpoint)
if ! mountpoint -q "$MOUNT_DIR"; then
    sudo mkfs.ext4 -F "$LOOP_DEV" >/dev/null
    sudo mkdir -p "$MOUNT_DIR"
    sudo mount "$LOOP_DEV" "$MOUNT_DIR"
    echo "Termount dengan $MOUNT_DIR ($LOOP_DEV)"
else 
    echo "Sudah termount dengan $MOUNT_DIR ($LOOP_DEV)"
fi