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

.PHONY: all check_mode media_b_up media_b_down run run_a run_b run_media_a run_media_b run_big clean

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

# ---------- Pengujian workload ----------
# Contoh:
#   make run_media_a MODE=seqwrite
#   make run_media_b MODE=randread SIZE=50 BS=64
#   make run_media_a MODE=randwrite REPEAT=5
#   make run_big MODE=seqread
VALID_MODES = seqwrite randwrite seqread randread

MODE      ?=
REPEAT    ?= 1
SIZE      ?= 50              # MB, harus sama di media A dan B (B < ~60 MB)
BS        ?= 4               # KB
SIZES_BIG ?= 200 500 1100    # MB, hanya media A (200 MB sampai > 1 GB)
DIR_A     ?= ../work_a
DIR_B     ?= /mnt/lab        # mount point dari setup_lab.sh

# Validasi: MODE harus diisi dan harus salah satu dari VALID_MODES
check_mode:
	@if [ -z "$(filter $(MODE),$(VALID_MODES))" ]; then \
	  echo "Error: MODE belum diisi atau tidak valid ('$(MODE)')."; \
	  echo "Pilih salah satu: $(VALID_MODES)"; \
	  echo "Contoh: make run_media_a MODE=seqwrite"; \
	  exit 1; \
	fi

# $(call RUN_MODE,<dir>,<size>) -> jalankan MODE yang dipilih sebanyak REPEAT kali
define RUN_MODE
mkdir -p $(1); \
dev=$$(findmnt -n -o SOURCE --target $(1) 2>/dev/null | grep '^/dev/'); \
for i in $$(seq 1 $(REPEAT)); do \
  echo "[$(MODE)] dir=$(1) size=$(2)MB bs=$(BS)KB run $$i/$(REPEAT)"; \
  $(BUILD_DIR)/workload --dir $(1) --size $(2) --bs $(BS) --mode $(MODE) --fsync $${dev:+--dev "$$dev"} || exit 1; \
done
endef

# Media A: jalankan mode terpilih
run_media_a: check_mode $(BUILD_DIR)/workload
	@$(call RUN_MODE,$(DIR_A),$(SIZE))

# Media B: ukuran dan block size sama dengan media A
run_media_b: check_mode $(BUILD_DIR)/workload
	@$(call RUN_MODE,$(DIR_B),$(SIZE))

# Beban besar hanya untuk media A (200 MB sampai > 1 GB)
run_big: check_mode $(BUILD_DIR)/workload
	@for s in $(SIZES_BIG); do \
	  $(call RUN_MODE,$(DIR_A),$$s); \
	done

# Default: media A
run: run_media_a

# Siapkan / bersihkan media B (disk 64 MB dari setup_lab.sh)
media_b_up:
	./setup_lab.sh

media_b_down:
	./teardown_lab.sh

# Hapus hasil kompilasi.
clean:
	rm -rf $(BUILD_DIR)