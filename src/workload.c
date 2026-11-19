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
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#define BYTES_PER_KB UINT64_C(1024)
#define BYTES_PER_MB (BYTES_PER_KB * BYTES_PER_KB)
#define READ_FILL_BYTE 0xA5
#define WRITE_FILL_BYTE 0x5A

typedef enum {
    MODE_SEQWRITE,
    MODE_RANDWRITE,
    MODE_SEQREAD,
    MODE_RANDREAD
} workload_mode_t;

typedef struct {
    const char *dir;
    const char *device;
    workload_mode_t mode;
    const char *mode_name;
    uint64_t size_bytes;
    size_t block_bytes;
    uint64_t operation_count;
    int operation_count_set;
    int do_fsync;
} options_t;

// Cetak nama operasi dan pesan errno saat syscall gagal.
static void print_error(const char *what)
{
    fprintf(stderr, "workload: %s: %s\n", what, strerror(errno));
}

// Parse bilangan desimal nonnegatif ke uint64_t.
static int parse_u64(const char *text, uint64_t *value)
{
    char *end = NULL;
    unsigned long long parsed;

    if (text[0] == '-') {
        return -1;
    }
    errno = 0;
    parsed = strtoull(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0') {
        return -1;
    }
    *value = (uint64_t)parsed;
    return 0;
}

// Cocokkan nama mode dan simpan nilai enum serta nama aslinya ke options.
static int parse_mode(const char *text, options_t *options)
{
    options->mode_name = text;
    if (strcmp(text, "seqwrite") == 0) {
        options->mode = MODE_SEQWRITE;
    } else if (strcmp(text, "randwrite") == 0) {
        options->mode = MODE_RANDWRITE;
    } else if (strcmp(text, "seqread") == 0) {
        options->mode = MODE_SEQREAD;
    } else if (strcmp(text, "randread") == 0) {
        options->mode = MODE_RANDREAD;
    } else {
        return -1;
    }
    return 0;
}

static int is_write_mode(workload_mode_t mode)
{
    return mode == MODE_SEQWRITE || mode == MODE_RANDWRITE;
}

static int is_random_mode(workload_mode_t mode)
{
    return mode == MODE_RANDWRITE || mode == MODE_RANDREAD;
}

// Parse opsi CLI dan validasi kombinasi nilai yang diwajibkan workload.
static int parse_options(int argc, char **argv, options_t *options, const char **error_message)
{
    int i;
    uint64_t value;

    // Nilai nol menandai argumen wajib yang belum diberikan pengguna.
    memset(options, 0, sizeof(*options));
    options->device = NULL;
    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--fsync") == 0) {
            options->do_fsync = 1;
            continue;
        }
        if (i + 1 >= argc) {
            *error_message = "Opsi ini membutuhkan nilai.";
            return -1;
        }
        if (strcmp(argv[i], "--dir") == 0) {
            options->dir = argv[++i];
        } else if (strcmp(argv[i], "--size") == 0) {
            if (parse_u64(argv[++i], &value) != 0 || value == 0 || value > UINT64_MAX / BYTES_PER_MB) {
                *error_message = "--size harus berupa bilangan MB positif.";
                return -1;
            }
            options->size_bytes = value * BYTES_PER_MB;
        } else if (strcmp(argv[i], "--bs") == 0) {
            if (parse_u64(argv[++i], &value) != 0 || value == 0 || value > SIZE_MAX / BYTES_PER_KB) {
                *error_message = "--bs harus berupa bilangan KB positif.";
                return -1;
            }
            options->block_bytes = (size_t)(value * BYTES_PER_KB);
        } else if (strcmp(argv[i], "--mode") == 0) {
            if (parse_mode(argv[++i], options) != 0) {
                *error_message = "--mode harus seqwrite, randwrite, seqread, atau randread.";
                return -1;
            }
        } else if (strcmp(argv[i], "--dev") == 0) {
            options->device = argv[++i];
        } else if (strcmp(argv[i], "--ops") == 0) {
            if (parse_u64(argv[++i], &options->operation_count) != 0 || options->operation_count == 0) {
                *error_message = "--ops harus berupa bilangan positif.";
                return -1;
            }
            options->operation_count_set = 1;
        } else {
            *error_message = "Opsi tidak dikenal.";
            return -1;
        }
    }

    if (options->dir == NULL || options->dir[0] == '\0') {
        *error_message = "Opsi --dir wajib diisi dengan direktori.";
        return -1;
    }
    if (options->size_bytes == 0) {
        *error_message = "Opsi --size wajib diberikan.";
        return -1;
    }
    if (options->block_bytes == 0) {
        *error_message = "Opsi --bs wajib diberikan.";
        return -1;
    }
    if (options->mode_name == NULL) {
        *error_message = "Opsi --mode wajib diberikan.";
        return -1;
    }
    if (options->size_bytes % options->block_bytes != 0) {
        *error_message = "Ukuran --size harus habis dibagi ukuran --bs.";
        return -1;
    }
    // Tanpa --ops, satu operasi dilakukan untuk setiap blok di berkas.
    if (!options->operation_count_set) {
        options->operation_count = options->size_bytes / options->block_bytes;
    }
    // Array latensi menyimpan satu nilai uint64_t untuk tiap operasi.
    if (options->operation_count > SIZE_MAX / sizeof(uint64_t)) {
        *error_message = "Jumlah operasi terlalu besar untuk menyimpan latensi.";
        return -1;
    }
    return 0;
}

static int make_path(char *path, size_t path_size, const char *dir)
{
    int written = snprintf(path, path_size, "%s/%s", dir, "workload.dat");
    return written < 0 || (size_t)written >= path_size ? -1 : 0;
}

static int write_full(int fd, const void *buffer, size_t length, off_t offset)
{
    const unsigned char *cursor = buffer;
    size_t written = 0;

    // pwrite dapat selesai parsial atau terinterupsi; tuntaskan blok penuh.
    while (written < length) {
        ssize_t result = pwrite(fd, cursor + written, length - written, offset + (off_t)written);
        if (result < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (result == 0) {
            errno = EIO;
            return -1;
        }
        written += (size_t)result;
    }
    return 0;
}

static int read_full(int fd, void *buffer, size_t length, off_t offset)
{
    unsigned char *cursor = buffer;
    size_t received = 0;

    // pread juga dapat mengembalikan data parsial, jadi ulangi sampai penuh.
    while (received < length) {
        ssize_t result = pread(fd, cursor + received, length - received, offset + (off_t)received);
        if (result < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (result == 0) {
            errno = EIO;
            return -1;
        }
        received += (size_t)result;
    }
    return 0;
}

// Buat dan isi berkas penuh untuk workload baca, lalu sarankan drop cache.
static int prepare_read_file(const char *path, int *fd_out, uint64_t size_bytes, size_t block_bytes)
{
    unsigned char *buffer;
    uint64_t offset;
    int fd = open(path, O_CREAT | O_RDWR | O_TRUNC, 0644);

    if (fd < 0) {
        return -1;
    }
    // Isi ulang seluruh berkas agar tidak membaca hole dari sparse file.
    buffer = malloc(block_bytes);
    if (buffer == NULL) {
        close(fd);
        return -1;
    }
    memset(buffer, READ_FILL_BYTE, block_bytes);
    for (offset = 0; offset < size_bytes; offset += block_bytes) {
        if (write_full(fd, buffer, block_bytes, (off_t)offset) != 0) {
            free(buffer);
            close(fd);
            return -1;
        }
    }
    free(buffer);
    if (fsync(fd) != 0) {
        close(fd);
        return -1;
    }
    // Saran kernel untuk membuang cache bersih; sifatnya best effort.
    {
        int advice_result = posix_fadvise(fd, 0, 0, POSIX_FADV_DONTNEED);
        if (advice_result != 0) {
            fprintf(stderr, "workload: posix_fadvise: %s\n",
                    strerror(advice_result));
        }
    }
    *fd_out = fd;
    return 0;
}

static uint64_t pick_block(workload_mode_t mode, uint64_t operation_index, uint64_t block_count)
{
    if (is_random_mode(mode)) {
        return (uint64_t)rand() % block_count;
    }
    return operation_index % block_count;
}

// Lepaskan buffer dan tutup berkas workload.
static int cleanup_resources(unsigned char *buffer, uint64_t *latencies, int fd)
{
    free(buffer);
    free(latencies);
    if (fd >= 0 && close(fd) != 0) {
        print_error("close");
        return -1;
    }
    return 0;
}

// Parse opsi, jalankan workload I/O, lalu cetak metrik dan simpan latensi.
int main(int argc, char **argv)
{
    options_t options;
    const char *error_message = NULL;
    char path[4096];
    unsigned char *buffer = NULL;
    uint64_t *latencies = NULL;
    uint64_t blocks_in_file;
    uint64_t i;
    uint64_t start_ns;
    uint64_t end_ns;
    double elapsed_seconds;
    int fd = -1;
    int writing;
    int arg_index;

    for (arg_index = 1; arg_index < argc; ++arg_index) {
        if (strcmp(argv[arg_index], "--help") == 0) {
            banner_print_help(argv[0]);
            return EXIT_SUCCESS;
        }
    }

    banner_print();
    if (parse_options(argc, argv, &options, &error_message) != 0) {
        fprintf(stderr, "workload: %s\n", error_message);
        banner_print_usage(argv[0]);
        return EXIT_FAILURE;
    }
    if (make_path(path, sizeof(path), options.dir) != 0) {
        fprintf(stderr, "workload: path direktori terlalu panjang.\n");
        return EXIT_FAILURE;
    }

    writing = is_write_mode(options.mode);
    if (writing) {
        // Mulai dari berkas kosong agar alokasi run sebelumnya tidak terbawa.
        fd = open(path, O_CREAT | O_RDWR | O_TRUNC, 0644);
        if (fd < 0) {
            print_error("open workload file");
            return EXIT_FAILURE;
        }
        if (ftruncate(fd, (off_t)options.size_bytes) != 0) {
            print_error("ftruncate");
            cleanup_resources(buffer, latencies, fd);
            return EXIT_FAILURE;
        }
    } else if (prepare_read_file(path, &fd, options.size_bytes, options.block_bytes) != 0) {
        print_error("prepare read file");
        return EXIT_FAILURE;
    }

    buffer = malloc(options.block_bytes);
    latencies = malloc((size_t)options.operation_count * sizeof(*latencies));
    if (buffer == NULL || latencies == NULL) {
        fprintf(stderr, "workload: memory allocation failed\n");
        cleanup_resources(buffer, latencies, fd);
        return EXIT_FAILURE;
    }
    memset(buffer, WRITE_FILL_BYTE, options.block_bytes);
    blocks_in_file = options.size_bytes / options.block_bytes;

    // Simpan kondisi awal sesi dan metrik kernel sebelum beban dimulai.
    iolib_save_environment(options.dir, options.device);
    iolib_print_metrics("Sebelum", options.device);
    srand((unsigned int)time(NULL) ^ (unsigned int)getpid());
    start_ns = iolib_now_ns();
    for (i = 0; i < options.operation_count; ++i) {
        uint64_t block_index;
        uint64_t op_start;
        off_t offset;
        int result;

        // Akses acak memilih blok dalam rentang berkas. Akses sekuensial
        // berjalan dari awal dan mengulang jika --ops melebihi jumlah blok.
        block_index = pick_block(options.mode, i, blocks_in_file);
        offset = (off_t)(block_index * options.block_bytes);
        // Mulai ukur setelah offset siap, tepat sebelum syscall I/O.
        op_start = iolib_now_ns();
        result = writing ? write_full(fd, buffer, options.block_bytes, offset)
                         : read_full(fd, buffer, options.block_bytes, offset);
        latencies[i] = iolib_now_ns() - op_start;
        if (result != 0) {
            print_error(writing ? "pwrite" : "pread");
            cleanup_resources(buffer, latencies, fd);
            return EXIT_FAILURE;
        }
    }
    // fsync berada di dalam waktu total, tetapi di luar latensi per operasi.
    if (writing && options.do_fsync && fsync(fd) != 0) {
        print_error("fsync");
        cleanup_resources(buffer, latencies, fd);
        return EXIT_FAILURE;
    }
    end_ns = iolib_now_ns();
    iolib_print_metrics("Sesudah", options.device);
    elapsed_seconds = (double)(end_ns - start_ns) / 1e9;
    printf("Operasi           : %" PRIu64 "\n", options.operation_count);
    printf("Waktu eksekusi    : %.6f s\n", elapsed_seconds);
    printf("Throughput        : %.2f MB/s\n",
           elapsed_seconds > 0.0
               ? ((double)options.operation_count * options.block_bytes / (double)BYTES_PER_MB) / elapsed_seconds
               : 0.0);
    iolib_print_latency_stats(latencies, (size_t)options.operation_count);

    // CSV ditulis setelah hasil supaya path log muncul di bagian akhir.
    for (i = 0; i < options.operation_count; ++i) {
        if (iolib_write_latency_csv(options.mode_name, i, latencies[i], options.block_bytes) != 0) {
            fprintf(stderr, "workload: failed to write latency CSV row\n");
            cleanup_resources(buffer, latencies, fd);
            return EXIT_FAILURE;
        }
    }

    if (cleanup_resources(buffer, latencies, fd) != 0) {
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
