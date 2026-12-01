#define _POSIX_C_SOURCE 200809L

#include "banner.h"
#include "iolib.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#ifdef _WIN32 // Untuk keperluan mencari directory pada Windows/Linux
#include <direct.h>
#endif

// Snapshot metrik perangkat blok untuk menghitung delta "Sesudah".
typedef struct
{
    int valid;
    char dev_name[64];
    unsigned long long write_ios;
    unsigned long long write_merges;
    unsigned long long write_sectors;
} block_snap_t;

static block_snap_t g_prev_block = {0};
static int g_run_id = 0;
static char g_csv_path[512] = {0};
static char g_csv_scenario[128] = {0};
static int g_csv_header_printed = 0;
static char g_session_time_stamp[32] = "";

// Set time stamp untuk file log
static void ensure_session_timestamp(void){
    if (g_session_time_stamp[0] != '\0') return;
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    strftime(g_session_time_stamp, sizeof(g_session_time_stamp), "%Y%m%d-%H%M%S", &tm);
}

// Pastikan direktori output tersedia.
static void ensure_dir_exists(const char *dir)
{
    struct stat st;
    if (!dir || dir[0] == '\0') return;
    if (stat(dir, &st) != 0) {
#ifdef _WIN32 // untuk Windows
        _mkdir(dir);
#else // untuk Linux
        mkdir(dir, 0755);
#endif
    }
}

// Normalisasi nama loop device dari "/dev/loop0" atau "loop0" menjadi "loop0".
static void normalize_dev_name(const char *device, char *out, size_t out_sz)
{
    if (!device || device[0] == '\0')
    {
        snprintf(out, out_sz, "loop0");
        return;
    }
    const char *slash = strrchr(device, '/');
    const char *name = slash ? slash + 1 : device;
    snprintf(out, out_sz, "%s", name);
}

// Baca nilai Dirty: dan Writeback: (dalam kB) dari /proc/meminfo.
static int read_meminfo_dirty_wb(long *dirty_kb, long *writeback_kb)
{
    FILE *fp = fopen("/proc/meminfo", "r");
    if (!fp)
        return -1;

    char line[256];
    int got_dirty = 0, got_wb = 0;
    while (fgets(line, sizeof(line), fp))
    {
        if (sscanf(line, "Dirty: %ld kB", dirty_kb) == 1)
        {
            got_dirty = 1;
        }
        else if (sscanf(line, "Writeback: %ld kB", writeback_kb) == 1)
        {
            got_wb = 1;
        }
        if (got_dirty && got_wb)
            break;
    }

    fclose(fp);
    return (got_dirty && got_wb) ? 0 : -1;
}

// Baca write ios, write merges, dan write sectors dari /sys/class/block/<dev>/stat.
static int read_block_write_stats(const char *dev_name,
                                  unsigned long long *w_ios,
                                  unsigned long long *w_merges,
                                  unsigned long long *w_sectors)
{
    char path[256];
    snprintf(path, sizeof(path), "/sys/class/block/%s/stat", dev_name);

    FILE *fp = fopen(path, "r");
    if (!fp)
        return -1;

    unsigned long long r_ios, r_merges, r_sectors, r_ticks;
    int n = fscanf(fp, "%llu %llu %llu %llu %llu %llu %llu",
                   &r_ios, &r_merges, &r_sectors, &r_ticks,
                   w_ios, w_merges, w_sectors);
    fclose(fp);
    return (n == 7) ? 0 : -1;
}

// Jalankan perintah shell dan tulis hasilnya ke file spesifikasi lingkungan.
static void append_cmd_section(FILE *fp, const char *title, const char *cmd)
{
    fprintf(fp, "--- %s ---\n", title);
    FILE *pipe = popen(cmd, "r");
    if (!pipe)
    {
        fprintf(fp, "(gagal menjalankan: %s)\n\n", cmd);
        return;
    }
    char buf[512];
    while (fgets(buf, sizeof(buf), pipe))
    {
        fputs(buf, fp);
    }
    pclose(pipe);
    fprintf(fp, "\n");
}

// Pembanding qsort untuk nilai uint64_t.
static int cmp_u64(const void *a, const void *b)
{
    uint64_t va = *(const uint64_t *)a;
    uint64_t vb = *(const uint64_t *)b;
    if (va < vb)
        return -1;
    if (va > vb)
        return 1;
    return 0;
}

// Implement timer monotonic berbasis clock_gettime().
uint64_t iolib_now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

// Simpan spesifikasi environment pengujian ke logs/.
void iolib_save_environment(const char *device)
{
    const char *dir = "logs";
    ensure_dir_exists(dir);

    time_t now = time(NULL);
    struct tm *tm_now = localtime(&now);
    char ts_buf[32];
    strftime(ts_buf, sizeof(ts_buf), "%Y%m%d-%H%M%S", tm_now);

    char dev_name[64];
    normalize_dev_name(device, dev_name, sizeof(dev_name));

    // Format A4-env-[timestamp].txt
    char filepath[512];
    snprintf(filepath, sizeof(filepath), "%s/%s-env-%s.txt", dir, GROUP_ID, ts_buf);

    FILE *fp = fopen(filepath, "w");
    if (!fp)
    {
        perror("fopen env file");
        return;
    }

    fprintf(fp, "Target device: %s\n\n", dev_name);
    append_cmd_section(fp, "uname -r", "uname -r");
    append_cmd_section(fp, "lsblk", "lsblk");
    append_cmd_section(fp, "vm.dirty_ratio & related sysctl",
                       "sysctl vm.dirty_ratio vm.dirty_background_ratio vm.dirty_bytes vm.dirty_background_bytes 2>/dev/null || cat /proc/sys/vm/dirty_ratio");

    fclose(fp);
}

// Baca dan cetak metrik sebelum/sesudah workload.
static void print_grouped_u64(unsigned long long value)
{
    char digits[32];
    char grouped[48];
    size_t length;
    size_t grouped_length = 0;

    snprintf(digits, sizeof(digits), "%llu", value);
    length = strlen(digits);
    for (size_t i = 0; i < length; ++i) {
        if (i > 0 && (length - i) % 3 == 0) grouped[grouped_length++] = ' ';
        grouped[grouped_length++] = digits[i];
    }
    grouped[grouped_length] = '\0';
    fputs(grouped, stdout);
}

void iolib_print_metrics(const char *label, const char *device)
{
    long dirty_kb = 0, writeback_kb = 0;
    char dev_name[64];
    char stat_label[96];
    char delta_label[96];

    printf("[%s]\n", label ? label : "Metrics");
    if (read_meminfo_dirty_wb(&dirty_kb, &writeback_kb) == 0)
    {
        printf("Dirty             : %ld kB\n", dirty_kb);
        printf("Writeback         : %ld kB\n", writeback_kb);
    }

    normalize_dev_name(device, dev_name, sizeof(dev_name));
    snprintf(stat_label, sizeof(stat_label), "%s stat", dev_name);
    snprintf(delta_label, sizeof(delta_label), "Selisih %s", dev_name);

    unsigned long long w_ios = 0, w_merges = 0, w_sectors = 0;
    if (read_block_write_stats(dev_name, &w_ios, &w_merges, &w_sectors) == 0)
    {
        if (label && strcmp(label, "Sebelum") == 0)
        {
            g_prev_block.valid = 1;
            snprintf(g_prev_block.dev_name, sizeof(g_prev_block.dev_name), "%s", dev_name);
            g_prev_block.write_ios = w_ios;
            g_prev_block.write_merges = w_merges;
            g_prev_block.write_sectors = w_sectors;
            printf("%-18s: write ios ", stat_label);
            print_grouped_u64(w_ios);
            fputs(" | write merges ", stdout);
            print_grouped_u64(w_merges);
            fputs(" | write sectors ", stdout);
            print_grouped_u64(w_sectors);
            putchar('\n');
        }
        else if (label && strcmp(label, "Sesudah") == 0 &&
                 g_prev_block.valid && strcmp(g_prev_block.dev_name, dev_name) == 0)
        {
            unsigned long long d_ios = (w_ios >= g_prev_block.write_ios) ? (w_ios - g_prev_block.write_ios) : 0;
            unsigned long long d_merges = (w_merges >= g_prev_block.write_merges) ? (w_merges - g_prev_block.write_merges) : 0;
            unsigned long long d_sectors = (w_sectors >= g_prev_block.write_sectors) ? (w_sectors - g_prev_block.write_sectors) : 0;
            printf("%-18s: write ios ", stat_label);
            print_grouped_u64(w_ios);
            fputs(" | write merges ", stdout);
            print_grouped_u64(w_merges);
            fputs(" | write sectors ", stdout);
            print_grouped_u64(w_sectors);
            putchar('\n');
            printf("%-18s: write ios +", delta_label);
            print_grouped_u64(d_ios);
            fputs(" | write merges +", stdout);
            print_grouped_u64(d_merges);
            fputs(" | write sectors +", stdout);
            print_grouped_u64(d_sectors);
            putchar('\n');
        }
        else
        {
            printf("%-18s: write ios ", stat_label);
            print_grouped_u64(w_ios);
            fputs(" | write merges ", stdout);
            print_grouped_u64(w_merges);
            fputs(" | write sectors ", stdout);
            print_grouped_u64(w_sectors);
            putchar('\n');
        }
    }
    fflush(stdout);
}

// Bagian 6 : Penulisan Log (CSV)
// Return 0 apabila berhasil nulis log CSV, -1 kalau file tidak bisa dibuat
int iolib_write_latency_csv(const char *scenario, uint64_t op_index, uint64_t latency_ns, uint64_t bytes){
    // Cek apakah scenario benar-benar ada isinya
    const char *scenario_safe = (scenario && scenario[0] != '\0') ? scenario : "default";

    // Kalau ada scenario baru dan run idnya belum dijalankan, kita siapkan direktori, nama, dan skenario penulisan log
    if (g_run_id == 0 || strcmp(g_csv_scenario, scenario_safe) != 0) {   
        ensure_dir_exists("logs");
        ensure_session_timestamp();

        g_run_id = 1;
        snprintf(g_csv_scenario, sizeof(g_csv_scenario), "%s", scenario_safe);
        snprintf(g_csv_path, sizeof(g_csv_path), "logs/%s-workload-%s-%s.csv", GROUP_ID, scenario_safe, g_session_time_stamp);
        g_csv_header_printed = 0;
    }

    // Cek apakah file sudah ada dan berisi data agar headernya tidak tercetak ulang
    struct stat st;
    int file_existed = (stat(g_csv_path, &st) == 0 && st.st_size > 0);

    // Penulisan file CSV
    FILE *file_pointer = fopen(g_csv_path, "a");
    if (!file_pointer) return -1;

    if (!file_existed && !g_csv_header_printed){
        fprintf(file_pointer, "run_id,scenario,op_index,latency_ns,bytes\n");
        printf("Log               : %s\n", g_csv_path);
        g_csv_header_printed = 1;
    }

    fprintf(file_pointer, "%d,%s,%llu,%llu,%llu\n", g_run_id, g_csv_scenario, 
            (unsigned long long)op_index, (unsigned long long)latency_ns, (unsigned long long)bytes);
    fclose(file_pointer);

    return 0;
}

void iolib_print_latency_stats(const uint64_t *latencies, size_t count)
{
    if (!latencies || count == 0)
    {
        printf("Latency stats (ns): no samples\n");
        return;
    }

    // Salin array agar urutan/isi array asli tidak berubah.
    uint64_t *copy = malloc(count * sizeof(uint64_t));
    if (!copy)
    {
        perror("malloc latency stats");
        return;
    }
    memcpy(copy, latencies, count * sizeof(uint64_t));
    qsort(copy, count, sizeof(uint64_t), cmp_u64);

    double sum = 0.0;
    for (size_t i = 0; i < count; i++)
    {
        sum += (double)copy[i];
    }

    double mean = sum / (double)count;
    uint64_t min_val = copy[0];
    uint64_t max_val = copy[count - 1];
    uint64_t p50 = copy[(size_t)(0.50 * (double)(count - 1))];
    uint64_t p95 = copy[(size_t)(0.95 * (double)(count - 1))];
    uint64_t p99 = copy[(size_t)(0.99 * (double)(count - 1))];

    printf("Latensi (ns)      : avg ");
    print_grouped_u64((unsigned long long)mean);
    fputs(" | min ", stdout); print_grouped_u64((unsigned long long)min_val);
    fputs(" | max ", stdout); print_grouped_u64((unsigned long long)max_val);
    fputs(" | p50 ", stdout); print_grouped_u64((unsigned long long)p50);
    fputs(" | p95 ", stdout); print_grouped_u64((unsigned long long)p95);
    fputs(" | p99 ", stdout); print_grouped_u64((unsigned long long)p99);
    putchar('\n');

    free(copy);
}
