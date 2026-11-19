#include "iolib.h"

// Implement timer monotonic berbasis clock_gettime().
uint64_t iolib_now_ns(void)
{
    return 0;
}

// Simpan spesifikasi environment pengujian ke logs/.
void iolib_save_environment(const char *directory, const char *device)
{
    (void)directory;
    (void)device;
}

// Baca dan cetak metrik sebelum/sesudah workload.
void iolib_print_metrics(const char *label, const char *device)
{
    (void)label;
    (void)device;
}

// Tulis baris latensi ke CSV; -1 menandai stub belum aktif.
int iolib_write_latency_csv(const char *scenario, uint64_t op_index, uint64_t latency_ns, uint64_t bytes)
{
    (void)scenario;
    (void)op_index;
    (void)latency_ns;
    (void)bytes;
    return -1;
}

void iolib_print_latency_stats(const uint64_t *latencies, size_t count)
{
    (void)latencies;
    (void)count;
}
