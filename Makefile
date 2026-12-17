BUILD ?= build
QEMU ?= qemu-system-i386
PYTHON ?= python3
ARCH := arch/i386
OBJECTS := $(BUILD)/entry.o $(BUILD)/boot.o $(BUILD)/main.o
IMAGE := $(BUILD)/nullcycle.elf
BAD := $(BUILD)/bad_magic.elf $(BUILD)/null_info.elf
CFLAGS := -m32 -march=i386 -msoft-float -mno-sse -mno-mmx -std=c11 -Os \
          -ffreestanding -fno-pie -fno-stack-protector -fno-asynchronous-unwind-tables \
          -Wall -Wextra -Werror -Wstrict-prototypes -Iinclude -MMD -MP
LDFLAGS := -m elf_i386 -T $(ARCH)/kernel.ld --build-id=none --fatal-warnings
VM := $(QEMU) -machine pc,accel=tcg -cpu qemu32 -smp 1 -nodefaults -nic none \
      -display none -no-reboot

.PHONY: all check test bench run repro clean
all: $(IMAGE)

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
	$(LD) $(LDFLAGS) $(OBJECTS) -o $@

$(BAD): $(BUILD)/%.elf: $(OBJECTS) $(BUILD)/invalid.o $(ARCH)/kernel.ld
	$(LD) $(LDFLAGS) -e $* $(filter %.o,$^) -o $@

check: $(IMAGE)
	$(PYTHON) tests/check.py $<

test: check $(BAD)
	$(PYTHON) tests/boot.py $(BUILD) test $(VM)

bench: check
	$(PYTHON) tests/boot.py $(BUILD) bench $(VM)

run: $(IMAGE)
	$(VM) -m 16M -debugcon stdio -kernel $<

repro: $(IMAGE)
	@set -eu; tmp=$$(mktemp -d); trap 'rm -rf "$$tmp"' EXIT; \
	  $(MAKE) --no-print-directory BUILD="$$tmp" all; \
	  cmp $< "$$tmp/nullcycle.elf"; sha256sum $<

clean:
	rm -f -- $(OBJECTS) $(OBJECTS:.o=.d) $(BUILD)/invalid.o $(IMAGE) $(BAD)

-include $(OBJECTS:.o=.d)
