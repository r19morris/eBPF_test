# Setting Up a Linux VM for eBPF Development on macOS

Docker Desktop on Mac runs Linux containers inside a lightweight VM, but this VM doesn't expose the kernel features needed for eBPF development. You need a full Linux VM with:

- A kernel with BTF (BPF Type Format) enabled (`CONFIG_DEBUG_INFO_BTF=y`)
- Access to `/sys/kernel/btf/vmlinux`
- Root privileges to load eBPF programs

## Recommended Option: Multipass (Easiest)

[Multipass](https://multipass.run/) is Canonical's tool for running Ubuntu VMs. It's the fastest way to get started.

### Installation

```bash
# Install via Homebrew
brew install --cask multipass
```

### Create a VM

```bash
# Create an Ubuntu 22.04 VM with 4GB RAM and 20GB disk
multipass launch 22.04 --name ebpf-dev --cpus 4 --memory 4G --disk 20G

# Shell into the VM
multipass shell ebpf-dev

# Transfer your project files
multipass transfer -r /path/to/eBPF_test ebpf-dev:/home/ubuntu/
```

### Inside the VM

```bash
# Run the setup script
cd ~/eBPF_test
chmod +x scripts/setup-vm.sh
./scripts/setup-vm.sh

# Build and run
make vmlinux
make
sudo make run
```

### Useful Multipass Commands

```bash
multipass list              # List all VMs
multipass start ebpf-dev    # Start VM
multipass stop ebpf-dev     # Stop VM
multipass delete ebpf-dev   # Delete VM
multipass mount /local/path ebpf-dev:/vm/path  # Mount local directory
```

---

## Alternative Option: UTM (More Control)

[UTM](https://mac.getutm.app/) is a free, open-source VM manager that works great on Apple Silicon and Intel Macs.

### Installation

```bash
# Install via Homebrew
brew install --cask utm

# Or download from: https://mac.getutm.app/
```

### Create Ubuntu VM

1. Download Ubuntu Server 22.04 ISO:
   - Intel Mac: https://ubuntu.com/download/server (AMD64)
   - Apple Silicon: https://ubuntu.com/download/server/arm (ARM64)

2. Create new VM in UTM:
   - Click "Create a New Virtual Machine"
   - Select "Virtualize" (uses Apple's Hypervisor framework - much faster)
   - Select "Linux"
   - Browse to your Ubuntu ISO
   - Allocate resources:
     - RAM: 4096 MB minimum
     - CPUs: 4 cores
     - Storage: 20 GB minimum
   - Complete the wizard

3. Install Ubuntu:
   - Boot the VM and follow the installer
   - Choose minimal installation
   - Enable OpenSSH server when prompted

4. After installation, remove the ISO from the VM settings and reboot

### Post-Installation Setup

```bash
# SSH into the VM (find IP with `ip addr` inside VM)
ssh ubuntu@<vm-ip>

# Clone or copy your project
git clone <your-repo> ~/eBPF_test
# Or use UTM's shared folder feature

# Run setup
cd ~/eBPF_test
chmod +x scripts/setup-vm.sh
./scripts/setup-vm.sh

# Build and run
make vmlinux
make
sudo make run
```

### Shared Folders in UTM

1. In UTM, go to VM settings → Sharing
2. Enable "Directory Sharing"
3. Add your project directory
4. Inside VM:
   ```bash
   sudo apt install spice-vdagent spice-webdavd
   # Shared folder appears at /media/share or similar
   ```

---

## Alternative Option: Lima (Docker-Like Experience)

[Lima](https://lima-vm.io/) creates Linux VMs with automatic file sharing and port forwarding, similar to Docker Desktop.

### Installation

```bash
brew install lima
```

### Create VM with eBPF Support

```bash
# Create an Ubuntu VM optimized for development
limactl create --name=ebpf --cpus=4 --memory=4 --disk=20 template://ubuntu

# Start the VM
limactl start ebpf

# Shell into the VM
limactl shell ebpf

# Your home directory is automatically mounted at /Users/<username>
cd /Users/<username>/path/to/eBPF_test
```

### Inside Lima VM

```bash
# Run setup
chmod +x scripts/setup-vm.sh
./scripts/setup-vm.sh

# Build and run
make vmlinux
make
sudo make run
```

---

## Verifying Your Environment

Once inside any Linux VM, verify the setup:

```bash
# Check BTF is available (required for CO-RE)
ls -la /sys/kernel/btf/vmlinux
# Should show the file

# Check kernel version
uname -r
# Should be 5.x or later

# Check bpftool
bpftool version

# Check clang
clang --version

# Test loading a simple eBPF program
sudo bpftool prog list
```

---

## Troubleshooting

### "BTF not found" Error

Your kernel doesn't have BTF enabled. Solutions:

1. **Ubuntu 22.04+**: Should work out of the box
2. **Older Ubuntu**: Install a newer kernel:
   ```bash
   sudo apt install linux-image-generic-hwe-20.04
   sudo reboot
   ```
3. **Custom kernel**: Enable `CONFIG_DEBUG_INFO_BTF=y` and rebuild

### "bpftool: command not found"

```bash
# Ubuntu 22.04+
sudo apt install linux-tools-$(uname -r)

# Or install from bpftool package
sudo apt install bpftool
```

### "Permission denied" when loading eBPF

eBPF requires root or `CAP_BPF` capability:

```bash
# Run as root
sudo ./build/sched_delay

# Or add capability (less recommended for development)
sudo setcap cap_bpf,cap_perfmon=eip ./build/sched_delay
```

### VM Performance Issues

- Allocate more CPUs and RAM
- Use "Virtualize" mode in UTM (not "Emulate")
- On Apple Silicon, ensure you're using ARM64 Ubuntu images

---

## Quick Reference

| Tool | Install | Create VM | Shell |
|------|---------|-----------|-------|
| Multipass | `brew install --cask multipass` | `multipass launch 22.04 --name ebpf-dev` | `multipass shell ebpf-dev` |
| UTM | `brew install --cask utm` | GUI-based | SSH or UTM terminal |
| Lima | `brew install lima` | `limactl create --name=ebpf` | `limactl shell ebpf` |

All three options work well. Multipass is the fastest to get started, UTM gives you more control over VM settings, and Lima provides the most Docker-like experience with automatic mounts.
