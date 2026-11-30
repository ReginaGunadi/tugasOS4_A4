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

.PHONY: all run clean

all: $(TARGETS)

# Buat direktori keluaran kompilasi.
$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# Kompilasi setiap program dengan iolib.c dan banner.c tanpa warning.
$(BUILD_DIR)/%: %.c $(COMMON_SRCS) $(COMMON_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $< $(COMMON_SRCS) -o $@ $(LDLIBS)

# liburing hanya diperlukan untuk program varian.
$(BUILD_DIR)/uring_cp: LDLIBS += -luring

# Default Media A. Timpa RUN_ARGS untuk skenario lain atau DEV untuk perangkatnya.
DEV ?= $(filter /dev/%,$(shell findmnt -n -o SOURCE --target .. 2>/dev/null))
RUN_ARGS ?= --dir ./work_a --size 200 --bs 4 --mode seqwrite --fsync $(if $(strip $(DEV)),--dev "$(DEV)")

# Jalankan dari akar proyek supaya logs/ sejajar dengan src/.
run: $(BUILD_DIR)/workload
	cd .. && mkdir -p work_a && "$(abspath $<)" $(RUN_ARGS)

# Hapus hasil kompilasi.
clean:
	rm -rf $(BUILD_DIR)
