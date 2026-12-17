MAKEFLAGS += --no-builtin-rules
.SUFFIXES:
BUILD ?= build
QEMU ?= qemu-system-i386
PYTHON ?= python3
ARCH := arch/i386
PORT := $(BUILD)/entry.o $(BUILD)/cpu.o $(BUILD)/boot.o $(BUILD)/trap.o
OBJECTS := $(PORT) $(BUILD)/main.o
IMAGE := $(BUILD)/nullcycle.elf
BAD := $(BUILD)/bad_magic.elf $(BUILD)/null_info.elf
FAULTS := $(BUILD)/fault_de.elf $(BUILD)/fault_bp.elf $(BUILD)/fault_ud.elf $(BUILD)/fault_gp.elf
CFLAGS := -m32 -march=i386 -msoft-float -mno-sse -mno-mmx -std=c11 -Os \
          -ffreestanding -fno-pie -fno-stack-protector -fno-asynchronous-unwind-tables \
          -Wall -Wextra -Werror -Wstrict-prototypes -Iinclude -MMD -MP
LDFLAGS := -m elf_i386 -T $(ARCH)/kernel.ld --build-id=none -z noexecstack --fatal-warnings
HOSTCC ?= cc
HOST_CFLAGS := -std=c11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
               -fno-omit-frame-pointer -Wall -Wextra -Werror -Wstrict-prototypes -Iinclude
VM := $(QEMU) -machine pc,accel=tcg -cpu qemu32 -smp 1 -nodefaults -nic none \
      -display none -no-reboot

.PHONY: all check test host-test bench run repro clean
all: $(IMAGE)

$(BUILD):
	mkdir -p $@

$(BUILD)/%.o: $(ARCH)/%.S Makefile | $(BUILD)
	$(CC) -m32 -MMD -MP -c $< -o $@

$(BUILD)/%.o: $(ARCH)/%.c Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/invalid.o: tests/invalid.S Makefile | $(BUILD)
	$(CC) -m32 -c $< -o $@

$(BUILD)/fault_%.o: tests/fault.c Makefile | $(BUILD)
	$(CC) $(CFLAGS) -DFAULT_$* -c $< -o $@

$(BUILD)/main.o: kernel/main.c Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/memmap.o: kernel/memmap.c Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/memmap_test: tests/memmap_test.c kernel/memmap.c include/memmap.h Makefile | $(BUILD)
	$(HOSTCC) $(HOST_CFLAGS) tests/memmap_test.c kernel/memmap.c -o $@

$(IMAGE): $(OBJECTS) $(ARCH)/kernel.ld
	$(LD) $(LDFLAGS) $(OBJECTS) -o $@

$(BAD): $(BUILD)/%.elf: $(OBJECTS) $(BUILD)/invalid.o $(ARCH)/kernel.ld
	$(LD) $(LDFLAGS) -e $* $(filter %.o,$^) -o $@

# Fault images swap the portable core for tests/fault.c and keep the real port.
$(FAULTS): $(BUILD)/%.elf: $(PORT) $(BUILD)/%.o $(ARCH)/kernel.ld
	$(LD) $(LDFLAGS) $(filter %.o,$^) -o $@

check: $(IMAGE)
	$(PYTHON) tests/check.py $<

test: check host-test $(BAD) $(FAULTS)
	$(PYTHON) tests/boot.py $(BUILD) test $(VM)

# The freestanding object proves the parser builds for the kernel target. It is not linked yet.
host-test: $(BUILD)/memmap.o $(BUILD)/memmap_test
	$(BUILD)/memmap_test

bench: check
	$(PYTHON) tests/boot.py $(BUILD) bench $(VM)

run: $(IMAGE)
	$(VM) -m 16M -debugcon stdio -kernel $<

repro: $(IMAGE)
	@set -eu; tmp=$$(mktemp -d); trap 'rm -rf "$$tmp"' EXIT; \
	  $(MAKE) --no-print-directory BUILD="$$tmp" all; \
	  cmp $< "$$tmp/nullcycle.elf"; sha256sum $<

clean:
	rm -f -- $(OBJECTS) $(OBJECTS:.o=.d) $(BUILD)/invalid.o $(IMAGE) $(BAD) \
	  $(FAULTS) $(FAULTS:.elf=.o) $(FAULTS:.elf=.d) \
	  $(BUILD)/memmap.o $(BUILD)/memmap.d $(BUILD)/memmap_test
	rm -rf -- $(BUILD)/memmap_test.dSYM

-include $(OBJECTS:.o=.d) $(FAULTS:.elf=.d) $(BUILD)/memmap.d
