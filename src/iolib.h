#ifndef IOLIB_H
#define IOLIB_H

#include <stddef.h>
#include <stdint.h>

// Waktu monotonic dalam nanodetik.
uint64_t iolib_now_ns(void);

// Simpan spesifikasi lingkungan sesi ke logs/.
void iolib_save_environment(const char *device);

// Cetak Dirty/Writeback; "Sebelum" menyimpan snapshot dan "Sesudah" delta perangkat.
void iolib_print_metrics(const char *label, const char *device);

// Cetak "Log : <path>" sekali saat file dibuat.
// Flush setiap baris; run_id 1 per sesi dan op_index mulai dari 0.
// Return 0 jika berhasil, nonzero jika gagal.
int iolib_write_latency_csv(const char *scenario, uint64_t op_index, uint64_t latency_ns, uint64_t bytes);

// Gunakan salinan agar array asli tetap utuh; hasil statistik dalam ns.
void iolib_print_latency_stats(const uint64_t *latencies, size_t count);

#endif
