#!/bin/bash
# Setup script to run inside the Linux VM
# This installs all dependencies needed for eBPF development

set -e

echo "=== eBPF Development Environment Setup ==="
echo ""

# Update package lists
echo "[1/5] Updating package lists..."
sudo apt-get update

# Install build essentials
echo "[2/5] Installing build tools..."
sudo apt-get install -y \
    build-essential \
    git \
    make \
    pkg-config

# Install LLVM/Clang toolchain
echo "[3/5] Installing LLVM/Clang..."
sudo apt-get install -y \
    clang \
    llvm \
    llvm-dev

# Install BPF libraries and tools
echo "[4/5] Installing BPF libraries and tools..."
sudo apt-get install -y \
    libbpf-dev \
    linux-tools-common \
    linux-tools-generic \
    "linux-headers-$(uname -r)" \
    libelf-dev \
    zlib1g-dev

# Install bpftool (may need different package name)
echo "[5/5] Installing bpftool..."
if ! command -v bpftool &> /dev/null; then
    sudo apt-get install -y linux-tools-"$(uname -r)" || \
    sudo apt-get install -y bpftool || \
    echo "Warning: bpftool not found in packages. May need manual install."
fi

# Verify BTF support
echo ""
echo "=== Verifying System ==="

if [ -f /sys/kernel/btf/vmlinux ]; then
    echo "✓ BTF is enabled (required for CO-RE)"
else
    echo "✗ BTF not found at /sys/kernel/btf/vmlinux"
    echo "  Your kernel may not have CONFIG_DEBUG_INFO_BTF=y"
    echo "  Try installing a newer kernel or enabling BTF"
fi

# Check bpftool
if command -v bpftool &> /dev/null; then
    echo "✓ bpftool is installed: $(bpftool version 2>/dev/null | head -1)"
else
    echo "✗ bpftool not found"
fi

# Check clang
if command -v clang &> /dev/null; then
    echo "✓ clang is installed: $(clang --version | head -1)"
else
    echo "✗ clang not found"
fi

echo ""
echo "=== Setup Complete ==="
echo ""
echo "Next steps:"
echo "  1. cd /path/to/eBPF_test"
echo "  2. make vmlinux   # Generate vmlinux.h"
echo "  3. make           # Build the eBPF program"
echo "  4. sudo make run  # Run the program"
