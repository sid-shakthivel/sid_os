# Shared build settings for sid_os user programs. Include it from a program's
# Makefile and link with:
#
#   $(TARGET): $(OBJS)
#   	$(SIDOS_LINK) -o $@ $(OBJS) $(SIDOS_LIBS)
#
# The toolchain (newlib for x86_64-sidos) is built by toolchain/Makefile.

SIDOS_ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/..)
SIDOS_SYSROOT := $(SIDOS_ROOT)/toolchain/sysroot/x86_64-sidos

# Host include/library paths (e.g. Homebrew's) must not leak into the build
unexport CPATH C_INCLUDE_PATH CPLUS_INCLUDE_PATH LIBRARY_PATH

CC := x86_64-elf-gcc
OBJCOPY := x86_64-elf-objcopy
STRIP := x86_64-elf-strip

SIDOS_CFLAGS := -isystem $(SIDOS_SYSROOT)/include -fno-pie -fno-stack-protector \
	-mcmodel=small -O2 -g

SIDOS_LINK := $(CC) -static -nostdlib -no-pie -Wl,-z,max-page-size=4096 \
	-Wl,--build-id=none -Wl,-z,noexecstack -T $(SIDOS_SYSROOT)/lib/sidos.ld $(SIDOS_SYSROOT)/lib/crt0.o

SIDOS_LIBS := -L$(SIDOS_SYSROOT)/lib -Wl,--start-group -lc -lm -lgcc -Wl,--end-group

# Where GRUB modules are picked up from when building the ISO
SIDOS_MODULES := $(SIDOS_ROOT)/isodir/modules

ifeq ($(wildcard $(SIDOS_SYSROOT)/lib/libc.a),)
$(warning newlib is not built yet: run `make -C $(SIDOS_ROOT)/toolchain`)
endif
