# Builds the sid_os userland toolchain: newlib 4.1.0 ported to x86_64-sidos.
#
#   make            build everything (autotools, cross links, newlib)
#   make newlib     rebuild + reinstall newlib after editing newlib/sidos/*
#   make clean      remove build output (keeps downloads)
#   make distclean  remove everything that was downloaded or built
#
# Result: sysroot/x86_64-sidos/{include,lib} with crt0.o, libc.a, libm.a and
# the sidos.ld linker script. userland/sidos.mk shows how to use it.
#
# The compiler is Homebrew's x86_64-elf-gcc, exposed as x86_64-sidos-* via
# symlinks in cross/bin so newlib's configure picks the sidos target.

ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
SRC := $(ROOT)/src
BUILD := $(ROOT)/build
AUTOTOOLS := $(ROOT)/autotools
CROSS := $(ROOT)/cross/bin
SYSROOT := $(ROOT)/sysroot

TARGET := x86_64-sidos
HOST_PREFIX := x86_64-elf
HOST_BIN := $(dir $(shell command -v $(HOST_PREFIX)-gcc))

# newlib 4.1.0's generated files come from exactly these versions. Newer
# automake dropped the "cygnus" mode newlib relies on.
AUTOCONF := autoconf-2.68
AUTOMAKE := automake-1.11.6
NEWLIB := newlib-4.1.0

GNU_MIRROR := https://ftp.gnu.org/gnu
NEWLIB_URL := https://sourceware.org/pub/newlib/$(NEWLIB).tar.gz

# GNU m4 1.4.6 (/usr/bin/m4 on macOS) is too old for autoconf
M4 := $(firstword $(wildcard /opt/homebrew/opt/m4/bin/m4 /usr/local/opt/m4/bin/m4) m4)

# newlib 4.1.0 predates GCC 14's stricter defaults and C23
NEWLIB_CFLAGS := -O2 -g -std=gnu17 -fpermissive \
	-Wno-implicit-function-declaration -Wno-int-conversion \
	-Wno-incompatible-pointer-types

# Host include/library paths (e.g. Homebrew's) must not leak into the build
unexport CPATH C_INCLUDE_PATH CPLUS_INCLUDE_PATH LIBRARY_PATH

export PATH := $(CROSS):$(AUTOTOOLS)/bin:$(PATH)

PORT_FILES := $(wildcard $(ROOT)/newlib/sidos/* $(ROOT)/newlib/sidos/sys/*)

.PHONY: all autotools cross newlib clean distclean

all: newlib

# --- downloads -----------------------------------------------------------

$(SRC)/%.tar.gz:
	mkdir -p $(SRC)
	case $* in \
	  autoconf-*) url=$(GNU_MIRROR)/autoconf/$*.tar.gz ;; \
	  automake-*) url=$(GNU_MIRROR)/automake/$*.tar.gz ;; \
	  newlib-*) url=$(NEWLIB_URL) ;; \
	esac; \
	curl -fL -o $@.part $$url && mv $@.part $@

# --- autotools -----------------------------------------------------------

autotools: $(AUTOTOOLS)/bin/automake

$(AUTOTOOLS)/bin/autoconf: $(SRC)/$(AUTOCONF).tar.gz
	rm -rf $(SRC)/$(AUTOCONF) && tar -C $(SRC) -xzf $<
	cd $(SRC)/$(AUTOCONF) && M4=$(M4) ./configure --prefix=$(AUTOTOOLS) && $(MAKE) && $(MAKE) install

$(AUTOTOOLS)/bin/automake: $(SRC)/$(AUTOMAKE).tar.gz $(AUTOTOOLS)/bin/autoconf
	rm -rf $(SRC)/$(AUTOMAKE) && tar -C $(SRC) -xzf $<
	# Perl 5.26+ rejects an unescaped "{" in one of automake 1.11's regexes
	perl -pi -e 'next unless /substitute_ac_subst_variables_worker \(/; s/\\\$$\{/\\\$$\\{/; s/\}\//\\}\//' $(SRC)/$(AUTOMAKE)/automake.in
	cd $(SRC)/$(AUTOMAKE) && ./configure --prefix=$(AUTOTOOLS) && $(MAKE) && $(MAKE) install
	mkdir -p $(AUTOTOOLS)/share/aclocal

# --- cross tool names ----------------------------------------------------

CROSS_TOOLS := gcc cc ar as ld nm ranlib objcopy objdump strip readelf

cross: $(CROSS)/$(TARGET)-gcc

$(CROSS)/$(TARGET)-gcc:
	@test -n "$(HOST_BIN)" || { echo "$(HOST_PREFIX)-gcc not found (brew install x86_64-elf-gcc)"; exit 1; }
	mkdir -p $(CROSS)
	for tool in $(CROSS_TOOLS); do \
	  src=$(HOST_PREFIX)-$$tool; [ $$tool = cc ] && src=$(HOST_PREFIX)-gcc; \
	  ln -sf $(HOST_BIN)$$src $(CROSS)/$(TARGET)-$$tool; \
	done

# --- newlib --------------------------------------------------------------

$(SRC)/$(NEWLIB)/.extracted: $(SRC)/$(NEWLIB).tar.gz
	rm -rf $(SRC)/$(NEWLIB) && tar -C $(SRC) -xzf $<
	touch $@

$(SRC)/$(NEWLIB)/.patched: $(SRC)/$(NEWLIB)/.extracted $(PORT_FILES) $(ROOT)/newlib/patch-newlib.sh $(AUTOTOOLS)/bin/automake
	M4=$(M4) $(ROOT)/newlib/patch-newlib.sh $(SRC)/$(NEWLIB) $(AUTOTOOLS)/bin
	touch $@

$(BUILD)/newlib/Makefile: $(SRC)/$(NEWLIB)/.patched $(ROOT)/newlib/patch-newlib.sh $(CROSS)/$(TARGET)-gcc
	rm -rf $(BUILD)/newlib && mkdir -p $(BUILD)/newlib
	cd $(BUILD)/newlib && $(SRC)/$(NEWLIB)/configure \
	  --target=$(TARGET) \
	  --prefix=$(SYSROOT) \
	  --disable-multilib \
	  --disable-nls \
	  --disable-newlib-multithread \
	  --enable-newlib-io-long-long \
	  --enable-newlib-io-c99-formats \
	  CFLAGS_FOR_TARGET="$(NEWLIB_CFLAGS)"

newlib: $(SRC)/$(NEWLIB)/.patched $(BUILD)/newlib/Makefile
	$(MAKE) -C $(BUILD)/newlib all-target-newlib
	$(MAKE) -C $(BUILD)/newlib install-target-newlib
	install -m 644 $(ROOT)/newlib/sidos.ld $(SYSROOT)/$(TARGET)/lib/sidos.ld

# --- cleaning ------------------------------------------------------------

clean:
	rm -rf $(BUILD) $(SYSROOT)

distclean: clean
	rm -rf $(SRC) $(AUTOTOOLS) $(ROOT)/cross
