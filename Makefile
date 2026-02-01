# Makefile for eBPF Latency Doctor
# Requires: clang, llvm, libbpf-dev, bpftool

CLANG ?= clang
LLVM_STRIP ?= llvm-strip
BPFTOOL ?= bpftool

# Directories
SRC_DIR := src
BUILD_DIR := build
VMLINUX_H := $(SRC_DIR)/vmlinux.h

# Compiler flags
CFLAGS := -g -Wall -I$(SRC_DIR) -I$(BUILD_DIR)
LDFLAGS := -lbpf -lelf -lz

# BPF compiler flags
BPF_CFLAGS := -g -O2 -target bpf -D__TARGET_ARCH_x86

# Source files
BPF_SRC := $(SRC_DIR)/sched_delay.bpf.c
BPF_OBJ := $(BUILD_DIR)/sched_delay.bpf.o
BPF_SKEL := $(BUILD_DIR)/sched_delay.skel.h

USER_SRC := $(SRC_DIR)/sched_delay.c
USER_BIN := $(BUILD_DIR)/sched_delay

.PHONY: all clean vmlinux

all: $(USER_BIN)

# Create build directory
$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# Generate vmlinux.h from running kernel (if not exists)
$(VMLINUX_H):
	@echo "Generating vmlinux.h from BTF..."
	@if [ -f /sys/kernel/btf/vmlinux ]; then \
		$(BPFTOOL) btf dump file /sys/kernel/btf/vmlinux format c > $@; \
	else \
		echo "ERROR: /sys/kernel/btf/vmlinux not found. Your kernel may not have BTF enabled."; \
		echo "Try: CONFIG_DEBUG_INFO_BTF=y in kernel config"; \
		exit 1; \
	fi

vmlinux: $(VMLINUX_H)

# Compile BPF program
$(BPF_OBJ): $(BPF_SRC) $(VMLINUX_H) | $(BUILD_DIR)
	$(CLANG) $(BPF_CFLAGS) -c $< -o $@
	$(LLVM_STRIP) -g $@

# Generate BPF skeleton
$(BPF_SKEL): $(BPF_OBJ)
	$(BPFTOOL) gen skeleton $< > $@

# Compile userspace program
$(USER_BIN): $(USER_SRC) $(BPF_SKEL) | $(BUILD_DIR)
	$(CLANG) $(CFLAGS) -I$(BUILD_DIR) $< -o $@ $(LDFLAGS)

clean:
	rm -rf $(BUILD_DIR)
	rm -f $(VMLINUX_H)

# Install dependencies (Ubuntu/Debian)
install-deps:
	sudo apt-get update
	sudo apt-get install -y \
		clang \
		llvm \
		libbpf-dev \
		linux-tools-common \
		linux-tools-generic \
		linux-headers-$$(uname -r) \
		libelf-dev \
		zlib1g-dev

# Run the program (requires root)
run: $(USER_BIN)
	sudo $(USER_BIN)

run-verbose: $(USER_BIN)
	sudo $(USER_BIN) -v

# Test basic functionality
test: $(USER_BIN)
	@echo "Running basic test (5 seconds)..."
	@sudo timeout 5 $(USER_BIN) || true
	@echo "Test complete!"
