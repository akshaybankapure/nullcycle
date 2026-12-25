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

native: check ranges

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

sanitize: $(BUILD)/ranges-san
	$(BUILD)/ranges-san

bench-ranges: $(BUILD)/ranges
	$(BUILD)/ranges --bench

# 64-bit: one UEFI application per processor family, with no boot loader.
# Firmware opens only the file for its own processor on the shared USB image.
UEFI := arch/uefi
CC64 ?= clang
LINK64 ?= lld-link
B64 := $(BUILD)/uefi
EFIS := $(B64)/x86_64/nullcycle.efi $(B64)/aarch64/nullcycle.efi
FAULTS64 := $(foreach f,ud gp pf stack,$(B64)/x86_64/fault_$f.efi) \
            $(foreach f,ud pf stack,$(B64)/aarch64/fault_$f.efi)
USB := $(B64)/nullcycle.iso
CFLAGS64 := -std=c11 -Os -fno-builtin -fno-stack-protector -mgeneral-regs-only \
            -fno-asynchronous-unwind-tables -Wall -Wextra -Werror -Wstrict-prototypes \
            -Iinclude -I$(UEFI) -MMD -MP
LDFLAGS64 := /nologo /subsystem:efi_application /entry:efi_main /nodefaultlib \
             /timestamp:0 /WX
FLAGS_x86_64 := --target=x86_64-unknown-windows -ffreestanding -mno-red-zone
FLAGS_aarch64 := --target=aarch64-unknown-windows -ffreestanding -mstrict-align

.PHONY: uefi check-uefi usb test-uefi run-uefi repro-uefi
.SECONDARY:
uefi: $(EFIS)

define PORT64
$(B64)/$1:
	mkdir -p $$@

$(B64)/$1/%.o: arch/$1/%.S Makefile | $(B64)/$1
	$$(CC64) $$(FLAGS_$1) -c $$< -o $$@

$(B64)/$1/%.o: arch/$1/%.c Makefile | $(B64)/$1
	$$(CC64) $$(FLAGS_$1) $$(CFLAGS64) -c $$< -o $$@

$(B64)/$1/%.o: $(UEFI)/%.c Makefile | $(B64)/$1
	$$(CC64) $$(FLAGS_$1) $$(CFLAGS64) -c $$< -o $$@

$(B64)/$1/main.o: kernel/main.c Makefile | $(B64)/$1
	$$(CC64) $$(FLAGS_$1) $$(CFLAGS64) -c $$< -o $$@

$(B64)/$1/fault_%.o: tests/fault64.S Makefile | $(B64)/$1
	$$(CC64) $$(FLAGS_$1) -DTEST_$$* -c $$< -o $$@

$(B64)/$1/nullcycle.efi: $(B64)/$1/main.o
$(B64)/$1/%.efi: $(foreach o,entry port efi console report,$(B64)/$1/$o.o)
	$$(LINK64) $$(LDFLAGS64) /lldmap:$$(@:.efi=.map) /out:$$@ $$(filter %.o,$$^)
endef
$(eval $(call PORT64,x86_64))
$(eval $(call PORT64,aarch64))
$(foreach f,$(FAULTS64),$(eval $f: $(f:.efi=.o)))

IMAGE_TIME := 1766620800
FIXED_TIME := TZ=UTC SOURCE_DATE_EPOCH=$(IMAGE_TIME)
# A FAT image inside an ISO. It starts from a USB stick or an optical disc.
# The file exists before mformat, whose -C option leaves stray bytes at the end.
define USB_IMAGE
	rm -f -- $(@:.iso=.img)
	touch -d @$(IMAGE_TIME) $(filter %.efi,$^)
	truncate -s 1440K $(@:.iso=.img)
	$(FIXED_TIME) mformat -i $(@:.iso=.img) -f 1440 -N 4e430001 ::
	$(FIXED_TIME) mmd -D s -i $(@:.iso=.img) ::/EFI ::/EFI/BOOT
	$(if $(filter %/x86_64,$(patsubst %/,%,$(dir $(filter %.efi,$^)))),$(FIXED_TIME) mcopy -m -i $(@:.iso=.img) $(filter $(B64)/x86_64/%,$^) ::/EFI/BOOT/BOOTX64.EFI)
	$(if $(filter %/aarch64,$(patsubst %/,%,$(dir $(filter %.efi,$^)))),$(FIXED_TIME) mcopy -m -i $(@:.iso=.img) $(filter $(B64)/aarch64/%,$^) ::/EFI/BOOT/BOOTAA64.EFI)
	xorriso -as mkisofs -quiet -V NULLCYCLE -o $@ --norock -iso-level 2 \
	    --modification-date=2026121700000000 --set_all_file_dates 2026121700000000 \
	    -e efi.img -no-emul-boot -isohybrid-gpt-basdat \
	    -graft-points efi.img=$(@:.iso=.img)
endef
$(USB): $(EFIS) Makefile
	$(USB_IMAGE)
$(FAULTS64:.efi=.iso): %.iso: %.efi Makefile
	$(USB_IMAGE)

usb: $(USB)

check-uefi: $(EFIS)
	$(PYTHON) tests/uefi.py check $^

test-uefi: check-uefi $(USB) $(FAULTS64:.efi=.iso)
	$(PYTHON) tests/uefi.py test $(B64)

run-uefi: $(USB)
	$(PYTHON) tests/uefi.py run $(B64)

repro-uefi: $(USB)
	@set -eu; tmp=$$(mktemp -d); trap 'rm -rf "$$tmp"' EXIT; \
	  $(MAKE) --no-print-directory BUILD="$$tmp" usb; \
	  for f in x86_64/nullcycle.efi aarch64/nullcycle.efi nullcycle.iso; do \
	    cmp "$(B64)/$$f" "$$tmp/uefi/$$f"; done; \
	  sha256sum $(EFIS) $(USB)

clean:
	rm -rf -- $(B64)
	rm -f -- $(BUILD)/ranges $(BUILD)/ranges-san $(addprefix $(BUILD)/multiboot.,o d su)
	rm -f -- $(FAULTS) $(FAULTS:.elf=.o) $(ISO) $(BUILD)/eltorito.img
	rm -f -- $(OBJECTS) $(OBJECTS:.o=.d) $(BUILD)/invalid.o $(IMAGE) $(BAD)

-include $(OBJECTS:.o=.d) $(wildcard $(B64)/*/*.d)
