#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <sys/resource.h>
#include <unistd.h>
#include "csv_reader.h"
#include "csv_writer.h"
#include "csv_config.h"
#include "arena.h"

#define RECORD_SIZE 7
#define ITERATIONS 5

static double timespec_to_sec(struct timespec ts) {
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static double timeval_to_sec(struct timeval tv) {
    return (double)tv.tv_sec + (double)tv.tv_usec / 1e6;
}

static long get_peak_rss_kb(void) {
    FILE *f = fopen("/proc/self/status", "r");
    if (!f) return -1;
    char line[256];
    long val = -1;
    while (fgets(line, sizeof(line), f)) {
        if (sscanf(line, "VmHWM: %ld kB", &val) == 1) break;
    }
    fclose(f);
    return val;
}

static void generate_record(int i, char *fields[], char *bufs[]) {
    snprintf(bufs[0], 32, "%d", i);
    snprintf(bufs[1], 32, "FirstName%d", i);
    snprintf(bufs[2], 32, "LastName%d", i);
    snprintf(bufs[3], 64, "user%d@example.com", i);
    snprintf(bufs[4], 32, "%d", 18 + (i % 63));
    snprintf(bufs[5], 32, "City%d", i % 50);
    snprintf(bufs[6], 32, "%.1f", 1.0 + (double)(i % 100) / 10.0);
    for (int j = 0; j < RECORD_SIZE; j++) {
        fields[j] = bufs[j];
    }
}

static void bench_write(const char *path, int num_records,
                        double *out_time, double *out_cpu_pct) {
    Arena arena;
    arena_create(&arena, 1024 * 1024 * 10);

    CSVConfig *config = csv_config_create(&arena);
    csv_config_set_path(config, path);
    csv_config_set_delimiter(config, ',');
    csv_config_set_enclosure(config, '"');
    csv_config_set_has_header(config, true);

    char *headers[] = {"id", "first_name", "last_name", "email", "age", "city", "score"};
    CSVWriter *writer;
    CSVWriterResult res = csv_writer_init(&writer, config, headers, RECORD_SIZE, &arena);
    if (res != CSV_WRITER_OK || writer == NULL) {
        fprintf(stderr, "Failed to init writer: %s\n", csv_writer_error_string(res));
        arena_destroy(&arena);
        *out_time = -1;
        *out_cpu_pct = 0;
        return;
    }

    char buf0[32], buf1[32], buf2[32], buf3[64], buf4[32], buf5[32], buf6[32];
    char *bufs[] = {buf0, buf1, buf2, buf3, buf4, buf5, buf6};
    char *fields[RECORD_SIZE];

    struct rusage ru_loop1, ru_loop2;
    struct timespec t1, t2;

    getrusage(RUSAGE_SELF, &ru_loop1);
    clock_gettime(CLOCK_MONOTONIC, &t1);

    for (int i = 1; i <= num_records; i++) {
        generate_record(i, fields, bufs);
        csv_writer_write_record(writer, fields, RECORD_SIZE);
    }
    csv_writer_free(writer);

    clock_gettime(CLOCK_MONOTONIC, &t2);
    getrusage(RUSAGE_SELF, &ru_loop2);

    arena_destroy(&arena);

    double wall = timespec_to_sec(t2) - timespec_to_sec(t1);
    double cpu = (timeval_to_sec(ru_loop2.ru_utime) - timeval_to_sec(ru_loop1.ru_utime)) +
                 (timeval_to_sec(ru_loop2.ru_stime) - timeval_to_sec(ru_loop1.ru_stime));
    *out_time = wall;
    *out_cpu_pct = wall > 0 ? (cpu / wall) * 100.0 : 0;
}

static void bench_read(const char *path, int num_records,
                       double *out_time, double *out_cpu_pct) {
    (void)num_records;
    Arena arena;
    arena_create(&arena, 1024 * 1024 * 10);

    CSVConfig *config = csv_config_create(&arena);
    csv_config_set_path(config, path);
    csv_config_set_has_header(config, true);

    CSVReader *reader = csv_reader_init_standalone(config);
    if (reader == NULL) {
        fprintf(stderr, "Failed to init reader\n");
        arena_destroy(&arena);
        *out_time = -1;
        *out_cpu_pct = 0;
        return;
    }

    int hdr_count = 0;
    csv_reader_get_headers(reader, &hdr_count);

    CSVRecord *warm;
    while ((warm = csv_reader_next_record(reader)) != NULL) {
        (void)warm;
    }

    csv_reader_rewind(reader);
    hdr_count = 0;
    csv_reader_get_headers(reader, &hdr_count);

    struct rusage ru_loop1, ru_loop2;
    struct timespec t1, t2;

    getrusage(RUSAGE_SELF, &ru_loop1);
    clock_gettime(CLOCK_MONOTONIC, &t1);

    CSVRecord *record;
    while ((record = csv_reader_next_record(reader)) != NULL) {
        (void)record;
    }

    clock_gettime(CLOCK_MONOTONIC, &t2);
    getrusage(RUSAGE_SELF, &ru_loop2);

    csv_reader_free(reader);
    arena_destroy(&arena);

    double wall = timespec_to_sec(t2) - timespec_to_sec(t1);
    double cpu = (timeval_to_sec(ru_loop2.ru_utime) - timeval_to_sec(ru_loop1.ru_utime)) +
                 (timeval_to_sec(ru_loop2.ru_stime) - timeval_to_sec(ru_loop1.ru_stime));
    *out_time = wall;
    *out_cpu_pct = wall > 0 ? (cpu / wall) * 100.0 : 0;
}

int main(int argc, char *argv[]) {
    if (argc < 3) {
        fprintf(stderr, "Usage: %s <path> <num_records>\n", argv[0]);
        return 1;
    }

    const char *path = argv[1];
    int num_records = atoi(argv[2]);
    if (num_records <= 0) num_records = 1000;

    long rss_start = get_peak_rss_kb();

    double min_write = 1e9, min_read = 1e9;
    double best_w_cpu = 0, best_r_cpu = 0;

    for (int i = 0; i < ITERATIONS; i++) {
        remove(path);
        double w_t, w_cpu;
        bench_write(path, num_records, &w_t, &w_cpu);
        if (w_t >= 0 && w_t < min_write) {
            min_write = w_t;
            best_w_cpu = w_cpu;
        }

        double r_t, r_cpu;
        bench_read(path, num_records, &r_t, &r_cpu);
        if (r_t >= 0 && r_t < min_read) {
            min_read = r_t;
            best_r_cpu = r_cpu;
        }

        remove(path);
    }

    long rss_end = get_peak_rss_kb();

    printf("C:write:%.6f\n", min_write);
    printf("C:write_cpu_pct:%.1f\n", best_w_cpu);
    printf("C:read:%.6f\n", min_read);
    printf("C:read_cpu_pct:%.1f\n", best_r_cpu);

    long rss_total = (rss_start >= 0 && rss_end >= 0) ? rss_end - rss_start : 0;
    printf("C:rss_kb:%ld\n", rss_total);
    return 0;
}
