# eBPF_test
Testing to learn about eBPF.

Project: eBPF-based “Latency Doctor” for a web service

What it does: You run a simple web server under load; an eBPF agent measures where time is going (CPU scheduling delay vs disk I/O delay), and a userspace controller automatically applies cgroup CPU tuning (and optionally I/O throttling) to reduce p95/p99 request latency under contention.
End result: a reproducible demo where you show graphs: baseline vs “Latency Doctor enabled,” with lower tail latency, plus evidence that the controller reacted to real kernel signals.

What you are coding (exact pieces)
A) eBPF kernel programs (C, libbpf CO-RE)

These programs attach to kernel tracepoints and write into BPF maps.

1) Scheduler delay tracker

Attach to: tracepoint:sched:sched_wakeup and tracepoint:sched:sched_switch

Goal: measure runqueue delay = time from “thread is woken” → “thread actually runs”

Implementation idea:

On wakeup: store timestamp in a hash map keyed by pid (or tid)

On switch-in: look up wake timestamp, compute delta, update histogram/counters per cgroup

Output metric: per-cgroup runqueue delay histogram (p50/p95/p99).

2) Block I/O latency tracker (optional but strong)

Attach to: tracepoint:block:block_rq_issue and tracepoint:block:block_rq_complete

Goal: measure disk request latency

Store issue timestamp keyed by request pointer/id; on completion compute delta → histogram.

Output metric: per-device or per-cgroup I/O latency histogram.

3) Minimal process/cgroup attribution

Use BPF helper to get current task’s cgroup id and use it as the map key.

Result: your metrics naturally become “this service’s container vs background load”.

Your eBPF code outputs: histograms + counters in maps (not spammy printing).

B) Userspace agent/daemon (C or Rust or Go)

This loads the eBPF programs, reads the maps periodically, and exposes metrics.

1) Loader

Uses libbpf skeleton (bpftool gen skeleton style)

Pins maps (optional) so restarts don’t lose state

2) Metrics exporter

Pick one:

Prometheus text endpoint (/metrics HTTP) — easiest to demo

or write to a CSV/SQLite for plotting

It reads the histogram buckets and exports:

runq_delay_us_bucket{cgroup=...,le=...}

io_latency_us_bucket{...}

plus totals and rates.

C) Controller (userspace policy + actuation)

This is the “engineering” part that makes it not just observability.

Policy logic (simple, deterministic)

Every 2 seconds:

compute current p95 runqueue delay for your service cgroup

if p95 runqueue delay is high → increase service cgroup CPU weight

if low and system underutilized → slowly relax back

Add hysteresis so it doesn’t flap:

only change if threshold exceeded for N windows

cooldown time after each change

Actuation (what it changes)

Write to cgroup v2 knobs:

cpu.weight (main one)

optionally cpuset.cpus for pinning (more advanced)

Optional: io.max if you want to throttle a known noisy neighbor.

Outcome: your system automatically reallocates CPU to protect tail latency when contention appears.

What you demo (end-to-end)
Demo setup

A small HTTP service (choose one):

python -m http.server (too simple but works)

a tiny Go/Node server that does a small file read per request (better)

A load generator:

wrk or hey from inside the VM

A “noisy neighbor”:

stress-ng --cpu 8 (CPU contention)

fio (I/O contention)

What you show

Baseline: run load + noisy neighbor → p99 latency spikes

Enable your controller: it detects runqueue delay spikes and increases CPU weight → p99 improves

Plots: request latency distribution + runqueue delay histograms + the CPU weight changes over time

5 milestones (each with specific coding deliverables)
Milestone 1 — “I can load eBPF and see a metric”

Code you write: eBPF sched program + userspace loader that prints “runqueue delay p95 for PID X / cgroup Y” every second.
End result: you can run a load and see the metric change.

Milestone 2 — “Per-cgroup attribution”

Code you write: change maps to be keyed by cgroup id; add userspace mapping from cgroup id → human name (your service).
End result: you can separate “web service” vs “stress-ng” metrics.

Milestone 3 — “Real metrics endpoint”

Code you write: an HTTP /metrics exporter (Prometheus-style) dumping histogram buckets and computed p95/p99.
End result: you can scrape it and graph it (or just curl it and plot offline).

Milestone 4 — “Closed-loop control”

Code you write: a controller loop + safe actuation (cpu.weight changes with hysteresis/cooldown).
End result: the system visibly reacts: CPU weight changes correlate with reduced tail latency.

Milestone 5 — “Evaluation harness”

Code you write: scripts that run (a) baseline and (b) controlled experiments, collect latency + metrics, and generate plots.
End result: a report-quality figure set and reproducible commands.

Why this is not “wishy-washy”

You are building three real components: kernel probes (eBPF) + agent (metrics) + controller (policy + actuation).

Your success criteria are measurable: reduce p95/p99 latency under a defined contention scenario.

The “OS learning” is concrete: scheduler delay vs I/O delay → different interventions.

If you tell me whether you’ll run this in Multipass Ubuntu and whether you’re comfortable in C vs Rust vs Go for the daemon, I’ll give you a minimal repo layout (files/modules) and the exact tracepoints + map types to use.
