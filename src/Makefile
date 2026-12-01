CC          = gcc
CFLAGS      = -Wall -Wextra -O2 -std=gnu11
BUILD_DIR   = bin
LDLIBS      = -lpthread -lm -luring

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

# Jalankan program workload utama.
run: $(BUILD_DIR)/workload
	./$(BUILD_DIR)/workload

# Jalankan eksperimen A dan simpan ke a_result.txt
run_a: $(BUILD_DIR)/uring_cp
	sudo ./a.sh | tee a_result.txt

# Jalankan eksperimen B dan simpan ke b_result.txt
run_b: $(BUILD_DIR)/workload
	sudo ./b.sh | tee b_result.txt

# Hapus hasil kompilasi.
clean:
	rm -rf $(BUILD_DIR)
