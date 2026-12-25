BUILD ?= build
QEMU ?= qemu-system-i386
CPU ?= qemu32
PYTHON ?= python3
ARCH := arch/i386
OBJECTS := $(BUILD)/entry.o $(BUILD)/boot.o $(BUILD)/main.o
IMAGE := $(BUILD)/nullcycle.elf
BAD := $(BUILD)/bad_magic.elf $(BUILD)/null_info.elf
FAULTS := $(BUILD)/fault_ud.elf $(BUILD)/fault_gp.elf
GRUB_PC ?= /usr/lib/grub/i386-pc
ISO := $(BUILD)/nullcycle.iso
CFLAGS := -m32 -march=i386 -msoft-float -mno-sse -mno-mmx -std=c11 -Os -fomit-frame-pointer -flto \
          -ffreestanding -fno-pie -fno-stack-protector -fno-asynchronous-unwind-tables \
          -Wall -Wextra -Werror -Wstrict-prototypes -Iinclude -MMD -MP
LDFLAGS := -m32 -nostdlib -no-pie -flto -Wl,-T,$(ARCH)/kernel.ld,--build-id=none,--fatal-warnings
VM := $(QEMU) -machine pc -accel tcg -cpu $(CPU) -smp 1 -nodefaults -nic none \
      -vga std -no-reboot

.PHONY: all check native test trace bench run repro clean iso test-iso repro-iso
all: $(IMAGE)

.DELETE_ON_ERROR:

$(BUILD):
	mkdir -p $@

$(BUILD)/%.o: $(ARCH)/%.S Makefile | $(BUILD)
	$(CC) -m32 -c $< -o $@

$(BUILD)/invalid.o: tests/invalid.S Makefile | $(BUILD)
	$(CC) -m32 -c $< -o $@

$(BUILD)/boot.o: $(ARCH)/boot.c Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/main.o: kernel/main.c Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(IMAGE): $(OBJECTS) $(ARCH)/kernel.ld
	$(CC) $(LDFLAGS) $(OBJECTS) -o $@

$(BAD): $(BUILD)/%.elf: $(OBJECTS) $(BUILD)/invalid.o $(ARCH)/kernel.ld
	$(CC) $(LDFLAGS) -Wl,-e,$* $(filter %.o,$^) -o $@

$(BUILD)/fault_gp.o: CPPFLAGS += -DTEST_GP
$(BUILD)/fault_%.o: tests/fault.S Makefile | $(BUILD)
	$(CC) $(CPPFLAGS) -m32 -c $< -o $@

$(FAULTS): $(BUILD)/%.elf: $(BUILD)/entry.o $(BUILD)/boot.o $(BUILD)/%.o $(ARCH)/kernel.ld
	$(CC) $(LDFLAGS) $(filter %.o,$^) -o $@

check: $(IMAGE)
	$(PYTHON) tests/check.py $<

native: check ranges policy interactive

test: native $(BAD) $(FAULTS)
	$(PYTHON) tests/boot.py $(BUILD) test $(VM)

trace: check
	$(PYTHON) tests/boot.py $(BUILD) trace $(VM)

bench: check
	$(PYTHON) tests/boot.py $(BUILD) bench $(VM)

run: $(IMAGE)
	$(VM) -m 16M -kernel $<

# Only this target needs the external BIOS loader and ISO authoring tools.
iso: $(ISO)

$(ISO): $(IMAGE) $(ARCH)/grub.cfg Makefile
	grub-file --is-x86-multiboot $(IMAGE)
	grub-mkimage -d $(GRUB_PC) -O i386-pc-eltorito -p /boot/grub \
	    -c $(ARCH)/grub.cfg -o $(BUILD)/eltorito.img biosdisk iso9660 multiboot boot
	xorriso -as mkisofs -quiet -V NULLCYCLE -o $@ --norock -iso-level 2 \
	    --modification-date=2026121700000000 --set_all_file_dates 2026121700000000 \
	    -b boot/eltorito.img -no-emul-boot -boot-load-size 4 -boot-info-table \
	    -graft-points boot/eltorito.img=$(BUILD)/eltorito.img boot/nullcycle.elf=$(IMAGE)

test-iso: check $(ISO)
	$(PYTHON) tests/boot.py $(BUILD) iso $(VM)

repro-iso: $(ISO)
	@set -eu; tmp=$$(mktemp -d); trap 'rm -rf "$$tmp"' EXIT; \
	  $(MAKE) --no-print-directory BUILD="$$tmp" iso; \
	  cmp $< "$$tmp/nullcycle.iso"; sha256sum $<

repro: $(IMAGE)
	@set -eu; tmp=$$(mktemp -d); trap 'rm -rf "$$tmp"' EXIT; \
	  $(MAKE) --no-print-directory BUILD="$$tmp" all; \
	  cmp $< "$$tmp/nullcycle.elf"; sha256sum $<

HOSTCC ?= cc
HOST_FLAGS := -std=c11 -Wall -Wextra -Werror -I$(ARCH)
RANGE_SRC := tests/ranges.c $(ARCH)/multiboot.c
RANGE_DEPS := $(RANGE_SRC) $(ARCH)/multiboot.h Makefile

.PHONY: ranges sanitize bench-ranges
$(BUILD)/ranges: $(RANGE_DEPS) | $(BUILD)
	$(HOSTCC) $(HOST_FLAGS) -O2 $(RANGE_SRC) -o $@

$(BUILD)/ranges-san: $(RANGE_DEPS) | $(BUILD)
	$(HOSTCC) $(HOST_FLAGS) -g -O1 -no-pie -fsanitize=address,undefined \
	    -fno-sanitize-recover=all $(RANGE_SRC) -o $@

# Compile for i386 as well. The host tests stay out of the boot image.
$(BUILD)/multiboot.o: $(ARCH)/multiboot.c $(ARCH)/multiboot.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -fno-lto -fstack-usage -c $< -o $@

ranges: $(BUILD)/ranges $(BUILD)/multiboot.o
	$(BUILD)/ranges

sanitize: $(BUILD)/ranges-san $(BUILD)/policy-san $(BUILD)/replay-san $(BUILD)/interactive-san
	$(BUILD)/ranges-san
	$(BUILD)/policy-san
	$(BUILD)/replay-san > /dev/null
	$(BUILD)/interactive-san --check

bench-ranges: $(BUILD)/ranges
	$(BUILD)/ranges --bench

# Host-only experiments. No policy objects in the kernel link.
.PHONY: policy bench-policy
POLICY := research/policy.c research/policy.h arch/i386/multiboot.h Makefile
$(BUILD)/policy $(BUILD)/policy-san: tests/policy.c $(POLICY) | $(BUILD)
	$(HOSTCC) $(HOST_FLAGS) -Iresearch $(EXPERIMENT_FLAGS) $(filter %.c,$^) -o $@

$(BUILD)/replay $(BUILD)/replay-san: research/replay.c $(POLICY) | $(BUILD)
	$(HOSTCC) $(HOST_FLAGS) -Iresearch $(EXPERIMENT_FLAGS) $(filter %.c,$^) -o $@

$(BUILD)/policy $(BUILD)/replay: EXPERIMENT_FLAGS := -O2
$(BUILD)/policy-san $(BUILD)/replay-san $(BUILD)/interactive-san: EXPERIMENT_FLAGS := -g -O1 -no-pie -fsanitize=address,undefined -fno-sanitize-recover=all

policy: $(BUILD)/policy
	$(BUILD)/policy

bench-policy: policy $(BUILD)/replay
	$(BUILD)/replay > $(BUILD)/policy.csv
	$(PYTHON) research/report.py $(BUILD)/policy.csv

# Native pixel and matrix measurements. Deadline results are simulations.
.PHONY: interactive bench-interactive
$(BUILD)/interactive: EXPERIMENT_FLAGS := -O3
$(BUILD)/interactive $(BUILD)/interactive-san: research/interactive.c Makefile | $(BUILD)
	$(HOSTCC) $(HOST_FLAGS) $(EXPERIMENT_FLAGS) $< -o $@

interactive: $(BUILD)/interactive
	$(BUILD)/interactive --check
	PYTHONPATH=. $(PYTHON) -B tests/test_frame_budget.py

bench-interactive: interactive
	$(BUILD)/interactive > $(BUILD)/interactive.csv
	$(PYTHON) -B research/frame_budget.py $(BUILD)/interactive.csv

clean:
	rm -f -- $(addprefix $(BUILD)/,interactive interactive-san interactive.csv)
	rm -f -- $(addprefix $(BUILD)/,policy policy-san replay replay-san policy.csv)
	rm -f -- $(BUILD)/ranges $(BUILD)/ranges-san $(addprefix $(BUILD)/multiboot.,o d su)
	rm -f -- $(FAULTS) $(FAULTS:.elf=.o) $(ISO) $(BUILD)/eltorito.img
	rm -f -- $(OBJECTS) $(OBJECTS:.o=.d) $(BUILD)/invalid.o $(IMAGE) $(BAD)

-include $(OBJECTS:.o=.d)
