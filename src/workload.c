#define _POSIX_C_SOURCE 200809L

#include "banner.h"
#include "iolib.h"

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#define BYTES_PER_KB UINT64_C(1024)
#define BYTES_PER_MB (BYTES_PER_KB * BYTES_PER_KB)
#define FILL_BYTE 0x5A

enum { SEQWRITE, RANDWRITE, SEQREAD, RANDREAD };

struct config {
    const char *dir;
    const char *device;
    int mode;
    const char *mode_name;
    uint64_t size_bytes;
    size_t block_bytes;
    uint64_t operation_count;
    int do_fsync;
};

// Cetak nama operasi dan pesan errno saat syscall gagal.
static void print_error(const char *what){
    fprintf(stderr, "workload: %s: %s\n", what, strerror(errno));
}

// Baca bilangan positif. Nilai 0 menandai input yang tidak valid.
static uint64_t parse_positive(const char *text){
    char *end = NULL;
    unsigned long long parsed;

    if (text[0] < '0' || text[0] > '9') return 0;
    errno = 0;
    parsed = strtoull(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0') return 0;
    return (uint64_t)parsed;
}

// Ubah nama mode menjadi nilai enum, atau -1 jika tidak dikenal.
static int parse_mode(const char *text){
    if (strcmp(text, "seqwrite") == 0) return SEQWRITE;
    if (strcmp(text, "randwrite") == 0) return RANDWRITE;
    if (strcmp(text, "seqread") == 0) return SEQREAD;
    if (strcmp(text, "randread") == 0) return RANDREAD;
    return -1;
}

static int is_write_mode(int mode){
    return mode == SEQWRITE || mode == RANDWRITE;
}

static int is_random_mode(int mode){
    return mode == RANDWRITE || mode == RANDREAD;
}

// Parse opsi CLI dan validasi kombinasi nilai yang diwajibkan workload.
static const char *parse_options(int argc, char **argv, struct config *options){
    int i;
    uint64_t value;

    for (i = 1; i < argc; ++i) {
        const char *option = argv[i];
        const char *argument;

        if (strcmp(option, "--fsync") == 0) {
            options->do_fsync = 1;
            continue;
        }
        if (i + 1 >= argc) return "Opsi ini membutuhkan nilai.";

        argument = argv[i + 1];
        ++i;
        if (strcmp(option, "--dir") == 0) {
            options->dir = argument;
        } else if (strcmp(option, "--size") == 0) {
            value = parse_positive(argument);
            if (value == 0 || value > UINT64_MAX / BYTES_PER_MB) return "--size harus berupa bilangan MB positif.";
            options->size_bytes = value * BYTES_PER_MB;
        } else if (strcmp(option, "--bs") == 0) {
            value = parse_positive(argument);
            if (value == 0 || value > SIZE_MAX / BYTES_PER_KB) return "--bs harus berupa bilangan KB positif.";
            options->block_bytes = (size_t)(value * BYTES_PER_KB);
        } else if (strcmp(option, "--mode") == 0) {
            options->mode = parse_mode(argument);
            if (options->mode < 0) return "--mode harus seqwrite, randwrite, seqread, atau randread.";
            options->mode_name = argument;
        } else if (strcmp(option, "--dev") == 0) {
            options->device = argument;
        } else if (strcmp(option, "--ops") == 0) {
            options->operation_count = parse_positive(argument);
            if (options->operation_count == 0) return "--ops harus berupa bilangan positif.";
        } else {
            return "Opsi tidak dikenal.";
        }
    }

    if (options->dir == NULL || options->dir[0] == '\0') return "Opsi --dir wajib diisi dengan direktori.";
    if (options->size_bytes == 0) return "Opsi --size wajib diberikan.";
    if (options->block_bytes == 0) return "Opsi --bs wajib diberikan.";
    if (options->mode_name == NULL) return "Opsi --mode wajib diberikan.";
    if (options->size_bytes % options->block_bytes != 0) return "Ukuran --size harus habis dibagi ukuran --bs.";
    // Tanpa --ops, jumlah operasi sama dengan jumlah blok.
    if (options->operation_count == 0) options->operation_count = options->size_bytes / options->block_bytes;
    // Array latensi menyimpan satu nilai uint64_t untuk tiap operasi.
    if (options->operation_count > SIZE_MAX / sizeof(uint64_t)) return "Jumlah operasi terlalu besar untuk menyimpan latensi.";
    return NULL;
}

// Tuntaskan satu blok meski I/O terinterupsi atau baru memproses sebagian.
static int transfer_block(int fd, unsigned char *buffer, size_t length, off_t offset, int writing){
    size_t done = 0;

    while (done < length) {
        off_t position = offset + (off_t)done;
        ssize_t result;

        if (writing) {
            result = pwrite(fd, buffer + done, length - done, position);
        } else {
            result = pread(fd, buffer + done, length - done, position);
        }
        if (result < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (result == 0) {
            errno = EIO;
            return -1;
        }
        done += (size_t)result;
    }
    return 0;
}

// Isi berkas baca bila belum siap. Pengisian mencegah pembacaan lubang sparse.
static int prepare_read_file(int fd, const struct config *options, unsigned char *buffer){
    struct stat info;
    uint64_t size = options->size_bytes;
    size_t block = options->block_bytes;

    if (fstat(fd, &info) != 0) return -1;
    // Linux melaporkan jumlah blok teralokasi dalam satuan 512 byte.
    if ((uint64_t)info.st_size != size || (uint64_t)info.st_blocks < size / 512) {
        if (ftruncate(fd, 0) != 0) return -1;
        for (uint64_t offset = 0; offset < size; offset += block) {
            if (transfer_block(fd, buffer, block, (off_t)offset, 1) != 0) return -1;
        }
        if (fsync(fd) != 0) return -1;
    }
    // Ini hanya saran ke kernel untuk membuang cache berkas.
    int advice = posix_fadvise(fd, 0, 0, POSIX_FADV_DONTNEED);
    if (advice != 0) fprintf(stderr, "workload: posix_fadvise: %s\n", strerror(advice));
    return 0;
}

// Buka berkas uji dan siapkan isinya sesuai mode.
static int open_workload_file(const struct config *options, unsigned char *buffer){
    char path[4096];
    int path_length = snprintf(path, sizeof(path), "%s/workload.dat", options->dir);
    int writing = is_write_mode(options->mode);
    int flags = O_CREAT | O_RDWR;
    int fd;

    if (path_length < 0 || (size_t)path_length >= sizeof(path)) {
        fprintf(stderr, "workload: path direktori terlalu panjang.\n");
        return -1;
    }
    if (writing) {
        flags |= O_TRUNC;
    }
    fd = open(path, flags, 0644);
    if (fd < 0) {
        print_error("open workload file");
        return -1;
    }

    if (writing) {
        if (ftruncate(fd, (off_t)options->size_bytes) != 0) {
            print_error("ftruncate");
            close(fd);
            return -1;
        }
    } else if (prepare_read_file(fd, options, buffer) != 0) {
        print_error("prepare read file");
        close(fd);
        return -1;
    }
    return fd;
}

static uint64_t pick_block(int mode, uint64_t operation_index, uint64_t block_count){
    if (is_random_mode(mode)) return (uint64_t)rand() % block_count;
    return operation_index % block_count;
}

// Ukur setiap operasi I/O, lalu sinkronkan berkas sekali jika diminta.
static int run_workload(int fd, const struct config *options, unsigned char *buffer, uint64_t *latencies){
    uint64_t blocks_in_file = options->size_bytes / options->block_bytes;
    int writing = is_write_mode(options->mode);

    for (uint64_t i = 0; i < options->operation_count; ++i) {
        uint64_t block_index = pick_block(options->mode, i, blocks_in_file);
        off_t offset = (off_t)(block_index * options->block_bytes);
        uint64_t op_start = iolib_now_ns();
        int result = transfer_block(fd, buffer, options->block_bytes, offset, writing);

        latencies[i] = iolib_now_ns() - op_start;
        if (result != 0) {
            print_error(writing ? "pwrite" : "pread");
            return -1;
        }
    }

    // fsync masuk waktu total, di luar latensi tiap operasi.
    if (writing && options->do_fsync && fsync(fd) != 0) {
        print_error("fsync");
        return -1;
    }
    return 0;
}

// Throughput dihitung dari seluruh byte yang diproses selama workload.
static void print_summary(const struct config *options, uint64_t elapsed_ns, const uint64_t *latencies){
    double elapsed_seconds = (double)elapsed_ns / 1e9;
    double throughput = 0.0;

    if (elapsed_seconds > 0.0) {
        double transferred_mb = (double)options->operation_count * options->block_bytes / BYTES_PER_MB;
        throughput = transferred_mb / elapsed_seconds;
    }
    printf("\nWaktu eksekusi    : %.3f s\n", elapsed_seconds);
    printf("Throughput        : %.1f MB/s\n", throughput);
    iolib_print_latency_stats(latencies, (size_t)options->operation_count);
}

static int cleanup_resources(unsigned char *buffer, uint64_t *latencies, int fd){
    free(buffer);
    free(latencies);
    if (fd >= 0 && close(fd) != 0) {
        print_error("close");
        return -1;
    }
    return 0;
}

// Parse opsi, jalankan workload I/O, lalu cetak metrik dan simpan latensi.
int main(int argc, char **argv){
    struct config options = {0};
    const char *error_message;
    unsigned char *buffer;
    uint64_t *latencies;
    uint64_t start_ns;
    uint64_t end_ns;
    int fd;

    for (int arg_index = 1; arg_index < argc; ++arg_index) {
        if (strcmp(argv[arg_index], "--help") == 0) {
            banner_print_help(argv[0]);
            return EXIT_SUCCESS;
        }
    }

    banner_print();
    error_message = parse_options(argc, argv, &options);
    if (error_message != NULL) {
        fprintf(stderr, "workload: %s\n", error_message);
        banner_print_usage(argv[0]);
        return EXIT_FAILURE;
    }
    buffer = malloc(options.block_bytes);
    latencies = malloc((size_t)options.operation_count * sizeof(*latencies));
    if (buffer == NULL || latencies == NULL) {
        fprintf(stderr, "workload: memory allocation failed\n");
        cleanup_resources(buffer, latencies, -1);
        return EXIT_FAILURE;
    }
    memset(buffer, FILL_BYTE, options.block_bytes);

    fd = open_workload_file(&options, buffer);
    if (fd < 0) {
        cleanup_resources(buffer, latencies, fd);
        return EXIT_FAILURE;
    }

    // Simpan kondisi awal sesi dan metrik kernel sebelum beban dimulai.
    iolib_save_environment(options.device);
    iolib_print_metrics("Sebelum", options.device);
    srand((unsigned int)time(NULL) ^ (unsigned int)getpid());
    start_ns = iolib_now_ns();
    if (run_workload(fd, &options, buffer, latencies) != 0) {
        cleanup_resources(buffer, latencies, fd);
        return EXIT_FAILURE;
    }
    end_ns = iolib_now_ns();
    printf("\n");
    iolib_print_metrics("Sesudah", options.device);
    print_summary(&options, end_ns - start_ns, latencies);

    // CSV ditulis setelah hasil supaya path log muncul di bagian akhir.
    printf("\n");
    for (uint64_t i = 0; i < options.operation_count; ++i) {
        if (iolib_write_latency_csv(options.mode_name, i, latencies[i], options.block_bytes) != 0) {
            fprintf(stderr, "workload: failed to write latency CSV row\n");
            cleanup_resources(buffer, latencies, fd);
            return EXIT_FAILURE;
        }
    }

    if (cleanup_resources(buffer, latencies, fd) != 0) return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
