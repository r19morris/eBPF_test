// SPDX-License-Identifier: GPL-2.0
// Userspace loader and metrics reporter for sched_delay eBPF program

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#include <time.h>
#include <bpf/libbpf.h>
#include <bpf/bpf.h>
#include "sched_delay.skel.h"

#define MAX_SLOTS 26

static volatile bool exiting = false;

static void sig_handler(int sig)
{
    exiting = true;
}

// Histogram value structure (must match BPF program)
struct hist_value {
    __u64 slots[MAX_SLOTS];
    __u64 count;
    __u64 total_ns;
};

struct hist_key {
    __u64 cgroup_id;
};

// Print histogram in a visual format
static void print_histogram(struct hist_value *hist, __u64 cgroup_id)
{
    printf("\n=== Runqueue Delay Histogram (cgroup: %llu) ===\n", cgroup_id);
    printf("Total samples: %llu, Total delay: %llu ns (avg: %llu ns)\n",
           hist->count,
           hist->total_ns,
           hist->count > 0 ? hist->total_ns / hist->count : 0);
    printf("\n");

    // Find max for scaling
    __u64 max_count = 0;
    for (int i = 0; i < MAX_SLOTS; i++) {
        if (hist->slots[i] > max_count)
            max_count = hist->slots[i];
    }

    if (max_count == 0)
        return;

    // Print histogram bars
    const char *units[] = {"us", "us", "us", "us", "us", "us", "us", "us",
                          "us", "us", "ms", "ms", "ms", "ms", "ms", "ms",
                          "ms", "ms", "ms", "ms", "s", "s", "s", "s", "s", "s"};
    __u64 boundaries[] = {1, 2, 4, 8, 16, 32, 64, 128,
                         256, 512, 1, 2, 4, 8, 16, 32,
                         64, 128, 256, 512, 1, 2, 4, 8, 16, 32};

    for (int i = 0; i < MAX_SLOTS; i++) {
        if (hist->slots[i] == 0)
            continue;

        int bar_len = (int)(50.0 * hist->slots[i] / max_count);
        printf("%6llu-%-6llu %s : %8llu |",
               i > 0 ? (1ULL << (i - 1)) : 0,
               (1ULL << i) - 1,
               i < 10 ? "us" : (i < 20 ? "ms" : "s "),
               hist->slots[i]);
        for (int j = 0; j < bar_len; j++)
            printf("*");
        printf("\n");
    }
}

// Calculate percentile from histogram
static __u64 calculate_percentile(struct hist_value *hist, int percentile)
{
    if (hist->count == 0)
        return 0;

    __u64 target = (hist->count * percentile) / 100;
    __u64 cumulative = 0;

    for (int i = 0; i < MAX_SLOTS; i++) {
        cumulative += hist->slots[i];
        if (cumulative >= target) {
            // Return the upper bound of this bucket (in microseconds)
            return (1ULL << i);
        }
    }
    return (1ULL << (MAX_SLOTS - 1));
}

// Print summary metrics
static void print_metrics(struct hist_value *hist, __u64 cgroup_id)
{
    __u64 p50 = calculate_percentile(hist, 50);
    __u64 p95 = calculate_percentile(hist, 95);
    __u64 p99 = calculate_percentile(hist, 99);
    __u64 avg = hist->count > 0 ? hist->total_ns / hist->count / 1000 : 0;

    printf("cgroup=%llu: samples=%llu avg=%llu us p50=%llu us p95=%llu us p99=%llu us\n",
           cgroup_id, hist->count, avg, p50, p95, p99);
}

static int libbpf_print_fn(enum libbpf_print_level level, const char *format,
                           va_list args)
{
    if (level == LIBBPF_DEBUG)
        return 0;
    return vfprintf(stderr, format, args);
}

int main(int argc, char **argv)
{
    struct sched_delay_bpf *skel;
    int err;
    int interval = 2;  // Default 2 second interval
    bool verbose = false;

    // Parse arguments
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--verbose") == 0) {
            verbose = true;
        } else if (strcmp(argv[i], "-i") == 0 && i + 1 < argc) {
            interval = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: %s [-v|--verbose] [-i <interval_seconds>]\n", argv[0]);
            printf("  -v, --verbose   Show detailed histogram\n");
            printf("  -i <seconds>    Reporting interval (default: 2)\n");
            return 0;
        }
    }

    // Set up libbpf logging
    libbpf_set_print(libbpf_print_fn);

    // Set up signal handlers
    signal(SIGINT, sig_handler);
    signal(SIGTERM, sig_handler);

    // Open BPF application
    skel = sched_delay_bpf__open();
    if (!skel) {
        fprintf(stderr, "Failed to open BPF skeleton\n");
        return 1;
    }

    // Load and verify BPF programs
    err = sched_delay_bpf__load(skel);
    if (err) {
        fprintf(stderr, "Failed to load BPF skeleton: %d\n", err);
        goto cleanup;
    }

    // Attach BPF programs
    err = sched_delay_bpf__attach(skel);
    if (err) {
        fprintf(stderr, "Failed to attach BPF programs: %d\n", err);
        goto cleanup;
    }

    printf("eBPF Scheduler Delay Tracker running. Press Ctrl+C to exit.\n");
    printf("Reporting every %d seconds...\n\n", interval);

    // Main loop - read and report metrics
    while (!exiting) {
        sleep(interval);

        // Read syscall count for validation
        __u32 key = 0;
        __u64 syscall_cnt = 0;
        int map_fd = bpf_map__fd(skel->maps.syscall_count);
        bpf_map_lookup_elem(map_fd, &key, &syscall_cnt);

        time_t now = time(NULL);
        printf("\n--- %s", ctime(&now));
        printf("Total syscalls observed: %llu\n", syscall_cnt);

        // Iterate over histogram map
        int hist_fd = bpf_map__fd(skel->maps.runq_delay_hist);
        struct hist_key hkey = {}, next_key;
        struct hist_value hval;

        printf("\n--- Runqueue Delay Metrics ---\n");
        int found = 0;
        while (bpf_map_get_next_key(hist_fd, &hkey, &next_key) == 0) {
            if (bpf_map_lookup_elem(hist_fd, &next_key, &hval) == 0) {
                if (verbose) {
                    print_histogram(&hval, next_key.cgroup_id);
                } else {
                    print_metrics(&hval, next_key.cgroup_id);
                }
                found++;
            }
            hkey = next_key;
        }

        if (found == 0) {
            printf("No data collected yet...\n");
        }
    }

    printf("\nExiting...\n");

cleanup:
    sched_delay_bpf__destroy(skel);
    return err < 0 ? -err : 0;
}
