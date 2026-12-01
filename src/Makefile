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

.PHONY: all check_mode run run_a run_b run_big clean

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
#   make run MODE=seqwrite                    (media A)
#   make run MODE=randread DIR=/mnt/lab       (media B, setelah ./setup_lab.sh)
#   make run MODE=seqwrite SIZE=50 BS=64
#   make run_big MODE=seqread                 (media A, 200 MB sampai > 1 GB)
VALID_MODES = seqwrite randwrite seqread randread

MODE      ?=
SIZE      ?= 50              # MB, harus sama di media A dan B (B < ~60 MB)
BS        ?= 4               # KB
SIZES_BIG ?= 200 500 1100    # MB, hanya media A
DIR       ?= ../work_a       # media A (default). Media B: DIR=/mnt/lab

# Validasi: MODE wajib diisi dan harus salah satu dari VALID_MODES.
check_mode:
	@if [ -z "$(filter $(MODE),$(VALID_MODES))" ]; then \
	  echo "Error: MODE belum diisi atau tidak valid ('$(MODE)')."; \
	  echo "Pilih salah satu: $(VALID_MODES)"; \
	  exit 1; \
	fi

# $(call RUN_MODE,<dir>,<size>) -> jalankan workload sekali dengan MODE terpilih
define RUN_MODE
mkdir -p $(1); \
dev=$$(findmnt -n -o SOURCE --target $(1) 2>/dev/null | grep '^/dev/'); \
$(BUILD_DIR)/workload --dir $(1) --size $(2) --bs $(BS) --mode $(MODE) --fsync $${dev:+--dev "$$dev"}
endef

run: check_mode $(BUILD_DIR)/workload
	@$(call RUN_MODE,$(DIR),$(SIZE))

# Beban besar (200 MB sampai > 1 GB), hanya untuk media A
run_big: check_mode $(BUILD_DIR)/workload
	@for s in $(SIZES_BIG); do \
	  $(call RUN_MODE,$(DIR),$$s) || exit 1; \
	done

# Hapus hasil kompilasi.
clean:
	rm -rf $(BUILD_DIR) ../work_a