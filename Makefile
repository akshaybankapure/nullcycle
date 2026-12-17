BUILD ?= build
QEMU ?= qemu-system-i386
PYTHON ?= python3
ARCH := arch/i386
OBJECTS := $(BUILD)/entry.o $(BUILD)/boot.o $(BUILD)/main.o
IMAGE := $(BUILD)/nullcycle.elf
BAD := $(BUILD)/bad_magic.elf $(BUILD)/null_info.elf
CFLAGS := -m32 -march=i386 -msoft-float -mno-sse -mno-mmx -std=c11 -Os -fomit-frame-pointer -flto \
          -ffreestanding -fno-pie -fno-stack-protector -fno-asynchronous-unwind-tables \
          -Wall -Wextra -Werror -Wstrict-prototypes -Iinclude -MMD -MP
LDFLAGS := -m32 -nostdlib -no-pie -flto -Wl,-T,$(ARCH)/kernel.ld,--build-id=none,--fatal-warnings
VM := $(QEMU) -machine pc -accel tcg -cpu qemu32 -smp 1 -nodefaults -nic none \
      -display none -no-reboot

.PHONY: all check test trace bench run repro clean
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
	$(CC) $(LDFLAGS) $(OBJECTS) -o $@

$(BAD): $(BUILD)/%.elf: $(OBJECTS) $(BUILD)/invalid.o $(ARCH)/kernel.ld
	$(CC) $(LDFLAGS) -Wl,-e,$* $(filter %.o,$^) -o $@

check: $(IMAGE)
	$(PYTHON) tests/check.py $<

test: check $(BAD) ranges
	$(PYTHON) tests/boot.py $(BUILD) test $(VM)

trace: check
	$(PYTHON) tests/boot.py $(BUILD) trace $(VM)

bench: check
	$(PYTHON) tests/boot.py $(BUILD) bench $(VM)

run: $(IMAGE)
	$(VM) -m 16M -debugcon stdio -kernel $<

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

# Compile independently for the intended port. Never link host code into M1.
$(BUILD)/multiboot.o: $(ARCH)/multiboot.c $(ARCH)/multiboot.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -fno-lto -fstack-usage -c $< -o $@

ranges: $(BUILD)/ranges $(BUILD)/multiboot.o
	$(BUILD)/ranges

sanitize: $(BUILD)/ranges-san
	$(BUILD)/ranges-san

bench-ranges: $(BUILD)/ranges
	$(BUILD)/ranges --bench

clean:
	rm -f -- $(BUILD)/ranges $(BUILD)/ranges-san $(addprefix $(BUILD)/multiboot.,o d su)
	rm -f -- $(OBJECTS) $(OBJECTS:.o=.d) $(BUILD)/invalid.o $(IMAGE) $(BAD)

-include $(OBJECTS:.o=.d)
