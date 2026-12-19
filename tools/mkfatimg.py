#!/usr/bin/env python3
"""
Builds the FAT16 image that sid_os loads as its first GRUB module.

    mkfatimg.py <output.img> [files...]

Files are placed in the root directory in the order given (the kernel's VFS
currently returns the first root entry for every lookup). The geometry
matches the checks in kernel/src/fs/fat.rs: 512 byte sectors, 4 sectors per
cluster, 2 FATs of 20 sectors each and a 512 entry root directory.

The boot sector describes a 10 MiB volume, but the image is truncated after
the last used cluster: GRUB loads the whole module into memory and only the
first 32 MiB of RAM are usable by the kernel, so there is no point in
carrying megabytes of empty clusters around.
"""
import os
import struct
import sys

BYTES_PER_SECTOR = 512
SECTORS_PER_CLUSTER = 4
RESERVED_SECTORS = 4
FAT_COUNT = 2
SECTORS_PER_FAT = 20
ROOT_ENTRIES = 512
TOTAL_SECTORS = 20480  # 10 MiB, consistent with 20 sector FATs
CLUSTER_SIZE = BYTES_PER_SECTOR * SECTORS_PER_CLUSTER


def short_name(path):
    base = os.path.basename(path).upper()
    name, _, ext = base.partition(".")
    if not name or len(name) > 8 or len(ext) > 3:
        sys.exit(f"{path}: name must be in 8.3 format")
    return name.ljust(8).encode("ascii") + ext.ljust(3).encode("ascii")


def boot_sector():
    bpb = struct.pack(
        "<3s8sHBHBHHBHHHII",
        b"\xEB\x3C\x90",
        b"SIDOS   ",
        BYTES_PER_SECTOR,
        SECTORS_PER_CLUSTER,
        RESERVED_SECTORS,
        FAT_COUNT,
        ROOT_ENTRIES,
        TOTAL_SECTORS,
        0xF8,
        SECTORS_PER_FAT,
        32,  # sectors per track
        64,  # heads
        0,  # hidden sectors
        0,  # large sector count (must be 0 for the kernel)
    )
    ebr = struct.pack("<BBBI11s8s", 0x80, 0, 0x29, 0x51D05, b"SIDOS      ", b"FAT16   ")
    sector = bytearray(BYTES_PER_SECTOR)
    sector[: len(bpb) + len(ebr)] = bpb + ebr
    sector[510:512] = b"\x55\xAA"
    return bytes(sector)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)

    output, files = sys.argv[1], sys.argv[2:]

    fat = bytearray(SECTORS_PER_FAT * BYTES_PER_SECTOR)
    struct.pack_into("<HH", fat, 0, 0xFFF8, 0xFFFF)
    root = bytearray(ROOT_ENTRIES * 32)
    data = bytearray()
    next_cluster = 2

    for index, path in enumerate(files):
        contents = open(path, "rb").read()
        clusters = max(1, -(-len(contents) // CLUSTER_SIZE))
        first = next_cluster

        if first + clusters >= len(fat) // 2:
            sys.exit("image is full")

        for i in range(clusters):
            cluster = first + i
            following = 0xFFFF if i == clusters - 1 else cluster + 1
            struct.pack_into("<H", fat, cluster * 2, following)

        entry = struct.pack("<11sB8xHHHHI", short_name(path), 0x20, 0, 0, 0, first, len(contents))
        root[index * 32 : index * 32 + 32] = entry

        data += contents.ljust(clusters * CLUSTER_SIZE, b"\0")
        next_cluster += clusters

    image = boot_sector()
    image += bytes((RESERVED_SECTORS - 1) * BYTES_PER_SECTOR)
    image += bytes(fat) * FAT_COUNT
    image += bytes(root)
    image += bytes(data)

    with open(output, "wb") as f:
        f.write(image)


if __name__ == "__main__":
    main()
