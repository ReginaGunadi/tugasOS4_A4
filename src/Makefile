CC          = gcc
CFLAGS      = -Wall -Wextra -O2 -std=gnu11
BUILD_DIR   = bin
LDLIBS      = -lpthread -lm

# Sumber bersama yang ditautkan ke setiap program.
COMMON_SRCS = iolib.c banner.c
COMMON_HDRS = iolib.h banner.h

VARIANT_SRCS = uring_cp.c
ALL_SRCS     = workload.c $(VARIANT_SRCS)
TARGETS      = $(patsubst %.c,$(BUILD_DIR)/%,$(ALL_SRCS))

.PHONY: all run dropcache clean

all: $(TARGETS)

# Buat direktori keluaran kompilasi.
$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# Kompilasi setiap program dengan iolib.c dan banner.c tanpa warning.
$(BUILD_DIR)/%: %.c $(COMMON_SRCS) $(COMMON_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $< $(COMMON_SRCS) -o $@ $(LDLIBS)

# liburing hanya dibutuhkan oleh uring_cp (workload tidak memakainya).
$(BUILD_DIR)/uring_cp: LDLIBS += -luring

# Perangkat Media A untuk statistik /sys/class/block (mis. sda2).
# Terdeteksi otomatis dari filesystem folder proyek; ganti dengan: make run DEV=sda2
DEV ?= $(shell df --output=source .. 2>/dev/null | tail -n 1 | sed 's|/dev/||')

# Jalankan program workload utama (Media A). Untuk skenario lain, timpa RUN_ARGS, contoh Media B:
#   make run RUN_ARGS="--dir /mnt/lab --size 40 --bs 4 --mode randwrite --ops 10000 --fsync --dev loop0"
RUN_ARGS ?= --dir ./work_a --size 200 --bs 4 --mode seqwrite --fsync --dev $(DEV)

# Dijalankan dari folder induk supaya logs/ terbentuk sejajar dengan src/.
run: $(BUILD_DIR)/workload
	cd .. && mkdir -p work_a && $(CURDIR)/$(BUILD_DIR)/workload $(RUN_ARGS)

# Bersihkan page cache sebelum sesi yang bergantung pada cache.
dropcache:
	sync; echo 3 | sudo tee /proc/sys/vm/drop_caches >/dev/null

# Hapus hasil kompilasi.
clean:
	rm -rf $(BUILD_DIR)