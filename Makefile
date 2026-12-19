KERNEL = $(shell pwd)/kernel
USERLAND_MODULE_1 = $(shell pwd)/userland/terminal
USERLAND_MODULE_2 = $(shell pwd)/userland/fe
USERLAND_MODULE_3 = $(shell pwd)/userland/lua
PROJECT_PATH = $(shell pwd)

run-qemu: all
	qemu-system-x86_64 -serial stdio -cdrom sid_os.iso

run-bochs: all
	bochs -f bochs/bochsrc.txt -q

all:
	# newlib for x86_64-sidos (only does work the first time)
	cd toolchain && make

	# Filesystem image (small, so it doesn't eat the 32MiB of usable memory)
	mkdir -p isodir/modules
	python3 tools/mkfatimg.py isodir/modules/fs.img res/fs/A.TXT

	# Doom (needs res/doom1.wad)
	cd userland/doom && make install

	# Other userspace modules (only one user process can run at a time for now)
	# cd $(USERLAND_MODULE_1) && make all && make install

	# cd $(USERLAND_MODULE_2) && make all && make install

	# cd $(USERLAND_MODULE_3) && make generic
	# rm -f $(shell pwd)/isodir/modules/luac
	# cp $(shell pwd)/userland/lua/src/luac $(shell pwd)/isodir/modules

	# Kernel
	cd $(KERNEL) && make run

clean:
	rm -f sid_os.iso
	rm -f kernel.bin
	cd kernel && make clean