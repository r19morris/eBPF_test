// SPDX-License-Identifier: GPL-2.0
// eBPF program to track scheduler runqueue delay
// Attaches to sched_wakeup and sched_switch tracepoints

#include "vmlinux.h"
#include <bpf/bpf_helpers.h>
#include <bpf/bpf_tracing.h>
#include <bpf/bpf_core_read.h>

#define MAX_ENTRIES 10240
#define MAX_SLOTS 26  // Histogram slots: 2^0 to 2^25 microseconds (~33 seconds max)

// Structure to hold wakeup timestamp
struct wakeup_info {
    u64 ts;
    u64 cgroup_id;
};

// Structure for histogram data
struct hist_key {
    u64 cgroup_id;
};

struct hist_value {
    u64 slots[MAX_SLOTS];
    u64 count;
    u64 total_ns;
};

// Map to store wakeup timestamps, keyed by pid
struct {
    __uint(type, BPF_MAP_TYPE_HASH);
    __uint(max_entries, MAX_ENTRIES);
    __type(key, u32);  // pid
    __type(value, struct wakeup_info);
} wakeup_map SEC(".maps");

// Histogram map for runqueue delay, keyed by cgroup
struct {
    __uint(type, BPF_MAP_TYPE_HASH);
    __uint(max_entries, 256);
    __type(key, struct hist_key);
    __type(value, struct hist_value);
} runq_delay_hist SEC(".maps");

// Simple syscall counter for basic validation
struct {
    __uint(type, BPF_MAP_TYPE_ARRAY);
    __uint(max_entries, 1);
    __type(key, u32);
    __type(value, u64);
} syscall_count SEC(".maps");

// Calculate log2 slot for histogram
static __always_inline u32 log2l(u64 v) {
    u32 r = 0;

    // Find the position of the highest set bit
    #pragma unroll
    for (int i = 0; i < MAX_SLOTS; i++) {
        if (v > (1ULL << i))
            r = i;
    }
    return r < MAX_SLOTS ? r : MAX_SLOTS - 1;
}

// Handle task wakeup - record timestamp
SEC("tp_btf/sched_wakeup")
int BPF_PROG(handle_sched_wakeup, struct task_struct *p)
{
    u32 pid = BPF_CORE_READ(p, pid);
    u64 ts = bpf_ktime_get_ns();
    u64 cgroup_id = bpf_get_current_cgroup_id();

    struct wakeup_info info = {
        .ts = ts,
        .cgroup_id = cgroup_id,
    };

    bpf_map_update_elem(&wakeup_map, &pid, &info, BPF_ANY);
    return 0;
}

// Also handle wakeup_new for newly created tasks
SEC("tp_btf/sched_wakeup_new")
int BPF_PROG(handle_sched_wakeup_new, struct task_struct *p)
{
    u32 pid = BPF_CORE_READ(p, pid);
    u64 ts = bpf_ktime_get_ns();
    u64 cgroup_id = bpf_get_current_cgroup_id();

    struct wakeup_info info = {
        .ts = ts,
        .cgroup_id = cgroup_id,
    };

    bpf_map_update_elem(&wakeup_map, &pid, &info, BPF_ANY);
    return 0;
}

// Handle context switch - calculate delay when task starts running
SEC("tp_btf/sched_switch")
int BPF_PROG(handle_sched_switch, bool preempt, struct task_struct *prev,
             struct task_struct *next)
{
    u32 pid = BPF_CORE_READ(next, pid);
    u64 ts = bpf_ktime_get_ns();

    // Look up wakeup timestamp
    struct wakeup_info *info = bpf_map_lookup_elem(&wakeup_map, &pid);
    if (!info)
        return 0;

    // Calculate runqueue delay in nanoseconds
    u64 delta_ns = ts - info->ts;

    // Convert to microseconds for histogram
    u64 delta_us = delta_ns / 1000;

    // Get histogram slot
    u32 slot = log2l(delta_us);

    // Update histogram
    struct hist_key key = {
        .cgroup_id = info->cgroup_id,
    };

    struct hist_value *hist = bpf_map_lookup_elem(&runq_delay_hist, &key);
    if (hist) {
        // Update existing histogram
        if (slot < MAX_SLOTS) {
            __sync_fetch_and_add(&hist->slots[slot], 1);
        }
        __sync_fetch_and_add(&hist->count, 1);
        __sync_fetch_and_add(&hist->total_ns, delta_ns);
    } else {
        // Create new histogram entry
        struct hist_value new_hist = {};
        if (slot < MAX_SLOTS) {
            new_hist.slots[slot] = 1;
        }
        new_hist.count = 1;
        new_hist.total_ns = delta_ns;
        bpf_map_update_elem(&runq_delay_hist, &key, &new_hist, BPF_ANY);
    }

    // Remove from wakeup map
    bpf_map_delete_elem(&wakeup_map, &pid);

    return 0;
}

// Simple syscall entry counter for validation
SEC("tp_btf/sys_enter")
int BPF_PROG(handle_sys_enter)
{
    u32 key = 0;
    u64 *count = bpf_map_lookup_elem(&syscall_count, &key);
    if (count) {
        __sync_fetch_and_add(count, 1);
    }
    return 0;
}

char LICENSE[] SEC("license") = "GPL";
