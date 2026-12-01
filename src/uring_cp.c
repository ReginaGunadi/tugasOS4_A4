#define _GNU_SOURCE

#include <errno.h>
#include <fcntl.h>
#include <liburing.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define QD 32                  // jumlah permintaan yang berjalan bersamaan
#define BLOCK (64 * 1024)      // ukuran tiap potongan

// Satu slot = satu buffer yang bergantian dipakai untuk baca lalu tulis.
struct slot {
    int writing;
    off_t offset;
    size_t length;             // panjang potongan
    size_t done;               // byte selesai pada tahap sekarang
    unsigned char *buffer;
};

static void die(const char *what, int err){
    fprintf(stderr, "uring_cp: %s: %s\n", what, strerror(err));
    exit(EXIT_FAILURE);
}

// Siapkan SQE untuk sisa potongan (belum di-submit).
static void queue_io(struct io_uring *ring, struct slot *s, int in, int out){
    struct io_uring_sqe *sqe = io_uring_get_sqe(ring);
    if (sqe == NULL) die("io_uring_get_sqe", EBUSY);

    if (s->writing) {
        io_uring_prep_write(sqe, out, s->buffer + s->done,
                            (unsigned)(s->length - s->done), s->offset + (off_t)s->done);
    } else {
        io_uring_prep_read(sqe, in, s->buffer + s->done,
                           (unsigned)(s->length - s->done), s->offset + (off_t)s->done);
    }
    io_uring_sqe_set_data(sqe, s);
}

// Ambil potongan berikutnya dari berkas sumber. Kembalikan 0 jika habis.
static int next_read(struct slot *s, off_t *next, off_t size){
    if (*next >= size) return 0;
    s->writing = 0;
    s->done = 0;
    s->offset = *next;
    s->length = (size - *next) < BLOCK ? (size_t)(size - *next) : BLOCK;
    *next += (off_t)s->length;
    return 1;
}

int main(int argc, char **argv){
    if (argc != 3) {
        fprintf(stderr, "Pemakaian: %s <sumber> <tujuan>\n", argv[0]);
        return EXIT_FAILURE;
    }

    int in = open(argv[1], O_RDONLY);
    if (in < 0) die("open sumber", errno);
    struct stat info, out_info;
    if (fstat(in, &info) != 0) die("fstat", errno);
    if (!S_ISREG(info.st_mode)) die("sumber bukan berkas biasa", EINVAL);

    // Tanpa O_TRUNC dulu, agar sumber tidak terhapus jika tujuan = sumber.
    int out = open(argv[2], O_WRONLY | O_CREAT, 0644);
    if (out < 0) die("open tujuan", errno);
    if (fstat(out, &out_info) != 0) die("fstat tujuan", errno);
    if (info.st_dev == out_info.st_dev && info.st_ino == out_info.st_ino)
        die("sumber dan tujuan sama", EINVAL);
    if (ftruncate(out, 0) != 0) die("ftruncate", errno);

    struct io_uring ring;
    int rc = io_uring_queue_init(QD, &ring, 0);
    if (rc < 0) die("io_uring_queue_init", -rc);

    struct slot slots[QD];
    off_t next = 0;
    unsigned inflight = 0;
    unsigned long reads = 0, writes = 0;

    // Isi SQ dengan sampai 32 permintaan baca.
    for (int i = 0; i < QD; ++i) {
        slots[i].buffer = malloc(BLOCK);
        if (slots[i].buffer == NULL) die("malloc", ENOMEM);
        if (next_read(&slots[i], &next, info.st_size)) {
            queue_io(&ring, &slots[i], in, out);
            ++inflight;
        }
    }
    unsigned initial = inflight;
    rc = io_uring_submit(&ring);
    if (rc < 0) die("io_uring_submit", -rc);

    while (inflight > 0) {
        struct io_uring_cqe *cqe;
        rc = io_uring_wait_cqe(&ring, &cqe);
        if (rc == -EINTR) continue;
        if (rc < 0) die("io_uring_wait_cqe", -rc);

        struct slot *s = io_uring_cqe_get_data(cqe);
        int result = cqe->res;
        io_uring_cqe_seen(&ring, cqe);

        if (result != -EINTR && result != -EAGAIN) {
            if (result < 0) die(s->writing ? "write" : "read", -result);
            if (result == 0) die("I/O berhenti sebelum selesai", EIO);
            s->done += (size_t)result;
        }

        if (s->done == s->length) {
            if (!s->writing) {          // baca selesai -> langsung tulis
                ++reads;
                s->writing = 1;
                s->done = 0;
            } else {                    // tulis selesai -> slot baca lagi
                ++writes;
                if (!next_read(s, &next, info.st_size)) {
                    --inflight;
                    continue;
                }
            }
        }
        // Sisa dari I/O parsial, tulis baru, atau baca baru.
        queue_io(&ring, s, in, out);
        rc = io_uring_submit(&ring);
        if (rc < 0) die("io_uring_submit", -rc);
    }

    if (fsync(out) != 0) die("fsync", errno);

    io_uring_queue_exit(&ring);
    for (int i = 0; i < QD; ++i) free(slots[i].buffer);
    close(in);
    if (close(out) != 0) die("close", errno);

    printf("Disalin %lld byte; baca awal=%u, potongan dibaca=%lu, ditulis=%lu\n",
           (long long)info.st_size, initial, reads, writes);
    return EXIT_SUCCESS;
}
