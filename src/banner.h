#ifndef BANNER_H
#define BANNER_H

#define GROUP_ID "A4"

void banner_print(void);

// Cetak usage saat argumen tidak valid.
void banner_print_usage(const char *program);

// Cetak bantuan ke stdout.
void banner_print_help(const char *program);

#endif