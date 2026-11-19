#include "banner.h"

#include <stdio.h>

// Cetak daftar opsi ke stream yang dipilih.
static void print_usage(FILE *stream, const char *program)
{
    fprintf(stream, "Penggunaan: %s --dir DIR --size MB --bs KB --mode MODE [opsi]\n", program);
    fputs("  --dir DIR        Direktori uji\n", stream);
    fputs("  --size MB        Ukuran berkas (MiB)\n", stream);
    fputs("  --bs KB          Ukuran blok (KiB)\n", stream);
    fputs("  --mode MODE      seqwrite | randwrite | seqread | randread\n", stream);
    fputs("  --fsync          fsync sekali setelah menulis\n", stream);
    fputs("  --dev DEVICE     Perangkat blok, contoh: loop0\n", stream);
    fputs("  --ops COUNT      Jumlah operasi (default: size/bs)\n", stream);
    fputs("  --help           Tampilkan bantuan\n", stream);
}

void banner_print(void)
{
    puts("=== Kelompok " GROUP_ID " | Tugas 4 - Filesystem dan I/O ===");
    putchar('\n');
}

// Cetak usage ke stderr saat argumen command line tidak valid.
void banner_print_usage(const char *program)
{
    print_usage(stderr, program);
}

// Cetak bantuan ke stdout untuk permintaan --help.
void banner_print_help(const char *program)
{
    print_usage(stdout, program);
}
