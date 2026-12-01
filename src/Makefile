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

.PHONY: all run run_a run_b run_media_a run_media_b run_big clean

all: $(TARGETS)

# Buat direktori keluaran kompilasi.
$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# Kompilasi setiap program dengan iolib.c dan banner.c tanpa warning.
$(BUILD_DIR)/%: %.c $(COMMON_SRCS) $(COMMON_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $< $(COMMON_SRCS) -o $@ $(LDLIBS)

# Varian io_uring butuh liburing.
$(BUILD_DIR)/uring_cp: LDLIBS += -luring

# ---------- (a.sh / b.sh) ----------
# Jalankan eksperimen A dan simpan ke a_result.txt
run_a: $(BUILD_DIR)/uring_cp
	sudo ./a.sh | tee a_result.txt

# Jalankan eksperimen B dan simpan ke b_result.txt
run_b: $(BUILD_DIR)/workload
	sudo ./b.sh | tee b_result.txt

# ---------- Pengujian workload: 4 mode x REPEAT ----------
# Override contoh: make run_media_a SIZE=100 BS=64 REPEAT=3
MODES     ?= seqwrite randwrite seqread randread
REPEAT    ?= 5
SIZE      ?= 50              # MB, harus sama di media A dan B (B < ~60 MB)
BS        ?= 4               # KB
SIZES_BIG ?= 200 500 1100    # MB, hanya media A (200 MB sampai > 1 GB)
DIR_A     ?= ../work_a
DIR_B     ?= ../work_b       # ganti ke mount point media B dari setup_lab.sh

# $(call RUN_MODES,<dir>,<size>)
define RUN_MODES
mkdir -p $(1); \
dev=$$(findmnt -n -o SOURCE --target $(1) 2>/dev/null | grep '^/dev/'); \
for i in $$(seq 1 $(REPEAT)); do \
  for m in $(MODES); do \
    $(BUILD_DIR)/workload --dir $(1) --size $(2) --bs $(BS) --mode $$m --fsync $${dev:+--dev "$$dev"} || exit 1; \
  done; \
done
endef

# Media A: 4 mode, ulang REPEAT kali
run_media_a: $(BUILD_DIR)/workload
	@$(call RUN_MODES,$(DIR_A),$(SIZE))

# Media B: ukuran dan block size sama dengan media A
run_media_b: $(BUILD_DIR)/workload
	@$(call RUN_MODES,$(DIR_B),$(SIZE))

# Beban besar hanya untuk media A (200 MB sampai > 1 GB)
run_big: $(BUILD_DIR)/workload
	@for s in $(SIZES_BIG); do \
	  $(call RUN_MODES,$(DIR_A),$$s); \
	done

# Default: jalankan media A
run: run_media_a

# Hapus hasil kompilasi.
clean:
	rm -rf $(BUILD_DIR)