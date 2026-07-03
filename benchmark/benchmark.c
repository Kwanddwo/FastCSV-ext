#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include "csv_reader.h"
#include "csv_writer.h"
#include "csv_config.h"
#include "arena.h"

#define RECORD_SIZE 7
#define ITERATIONS 5

static double timespec_to_sec(struct timespec ts) {
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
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

static double bench_write(const char *path, int num_records) {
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
        return -1;
    }

    char buf0[32], buf1[32], buf2[32], buf3[64], buf4[32], buf5[32], buf6[32];
    char *bufs[] = {buf0, buf1, buf2, buf3, buf4, buf5, buf6};
    char *fields[RECORD_SIZE];

    struct timespec t1, t2;
    clock_gettime(CLOCK_MONOTONIC, &t1);

    for (int i = 1; i <= num_records; i++) {
        generate_record(i, fields, bufs);
        csv_writer_write_record(writer, fields, RECORD_SIZE);
    }
    csv_writer_free(writer);

    clock_gettime(CLOCK_MONOTONIC, &t2);
    arena_destroy(&arena);
    return timespec_to_sec(t2) - timespec_to_sec(t1);
}

static double bench_read(const char *path, int num_records) {
    Arena arena;
    arena_create(&arena, 1024 * 1024 * 10);

    CSVConfig *config = csv_config_create(&arena);
    csv_config_set_path(config, path);
    csv_config_set_has_header(config, true);

    CSVReader *reader = csv_reader_init_standalone(config);
    if (reader == NULL) {
        fprintf(stderr, "Failed to init reader\n");
        arena_destroy(&arena);
        return -1;
    }

    int hdr_count = 0;
    csv_reader_get_headers(reader, &hdr_count);

    // Warm-up pass: read all records to warm the page cache
    int warm_count = 0;
    CSVRecord *warm;
    while ((warm = csv_reader_next_record(reader)) != NULL) {
        (void)warm;
        warm_count++;
    }
    if (warm_count != num_records) {
        fprintf(stderr, "Warning: warm-up expected %d records, got %d\n", num_records, warm_count);
    }

    csv_reader_rewind(reader);
    hdr_count = 0;
    csv_reader_get_headers(reader, &hdr_count);

    // Timed pass
    struct timespec t1, t2;
    clock_gettime(CLOCK_MONOTONIC, &t1);

    int count = 0;
    CSVRecord *record;
    while ((record = csv_reader_next_record(reader)) != NULL) {
        (void)record;
        count++;
    }

    clock_gettime(CLOCK_MONOTONIC, &t2);
    csv_reader_free(reader);
    arena_destroy(&arena);

    if (count != num_records) {
        fprintf(stderr, "Warning: expected %d records, got %d\n", num_records, count);
    }
    return timespec_to_sec(t2) - timespec_to_sec(t1);
}

int main(int argc, char *argv[]) {
    if (argc < 3) {
        fprintf(stderr, "Usage: %s <path> <num_records>\n", argv[0]);
        return 1;
    }

    const char *path = argv[1];
    int num_records = atoi(argv[2]);
    if (num_records <= 0) num_records = 1000;

    double min_write = 1e9, min_read = 1e9;

    for (int i = 0; i < ITERATIONS; i++) {
        remove(path);
        double w = bench_write(path, num_records);
        if (w >= 0 && w < min_write) min_write = w;

        double r = bench_read(path, num_records);
        if (r >= 0 && r < min_read) min_read = r;

        remove(path);
    }

    printf("C:write:%.6f\n", min_write);
    printf("C:read:%.6f\n", min_read);
    return 0;
}
