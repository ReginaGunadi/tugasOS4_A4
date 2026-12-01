#include "banner.h"

#include <stdio.h>

static void print_usage(FILE *stream, const char *program){
    fprintf(stream, "Penggunaan: %s --dir DIR --size MB --bs KB --mode MODE [opsi]\n", program);
    fputs("  --dir DIR        Direktori uji\n"
          "  --size MB        Ukuran berkas (MB)\n"
          "  --bs KB          Ukuran blok (KB)\n"
          "  --mode MODE      seqwrite | randwrite | seqread | randread\n"
          "  --fsync          Sinkronkan berkas sekali di akhir penulisan\n"
          "  --dev DEVICE     Perangkat blok, contoh: loop0\n"
          "  --ops COUNT      Jumlah operasi (default: jumlah blok)\n"
          "  --help           Tampilkan bantuan\n", stream);
}

void banner_print(void){
    puts("=== Kelompok " GROUP_ID " | Tugas 4 - Filesystem dan I/O ===\n");
}

void banner_print_usage(const char *program){
    print_usage(stderr, program);
}

void banner_print_help(const char *program){
    print_usage(stdout, program);
}
