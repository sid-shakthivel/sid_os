#!/bin/sh
# Adds the sid_os target (x86_64-sidos) to a pristine newlib 4.1.0 tree and
# regenerates the autotools files that depend on it.
#
# usage: patch-newlib.sh <newlib source dir> <autotools bin dir>
#
# Safe to re-run: every edit is skipped if it has already been made, and the
# sidos sys directory is always refreshed from toolchain/newlib/sidos.
set -eu

NEWLIB=$1
AUTOTOOLS_BIN=$2
PORT_DIR=$(cd "$(dirname "$0")" && pwd)/sidos

export PATH="$AUTOTOOLS_BIN:$PATH"
if [ -x /opt/homebrew/opt/m4/bin/m4 ]; then
    export M4=/opt/homebrew/opt/m4/bin/m4
fi

# 1. config.sub: recognise "sidos" as an operating system
if ! grep -q 'sidos\*' "$NEWLIB/config.sub"; then
    perl -0pi -e 's/\| rdos\* \|/| rdos* | sidos* |/' "$NEWLIB/config.sub"
    grep -q 'sidos\*' "$NEWLIB/config.sub"
fi

# 2. newlib/configure.host: select the sys directory and compile flags.
#    Any previous sidos entries are replaced so flag changes take effect.
HOST="$NEWLIB/newlib/configure.host"
perl -0pi -e 's/  \*-\*-sidos\*\)\n(?:\t.*\n)*?\t;;\n//g' "$HOST"
perl -0pi -e 's/(  \*-\*-rtems\*\)\t\t\t# generic RTEMS support\n(?:.*\n)*?\t;;\n)/$1  *-*-sidos*)\n\tsys_dir=sidos\n\t;;\n/' "$HOST"
perl -0pi -e 's/(# VxWorks supplies its own version of malloc)/  *-*-sidos*)\n\tnewlib_cflags="\${newlib_cflags} -D_COMPILING_NEWLIB -DHAVE_BLKSIZE -DHAVE_RENAME"\n\tdefault_newlib_io_long_long="yes"\n\tdefault_newlib_io_c99_formats="yes"\n\tsyscall_dir=syscalls\n\t;;\n$1/' "$HOST"
test "$(grep -c '\*-\*-sidos\*' "$HOST")" -eq 2

# 3. newlib/libc/sys/configure.in: configure the sidos subdirectory
SYS="$NEWLIB/newlib/libc/sys"
if ! grep -q 'AC_CONFIG_SUBDIRS(sidos)' "$SYS/configure.in"; then
    perl -0pi -e 's/(\tsh\) AC_CONFIG_SUBDIRS\(sh\) ;;\n)/$1\tsidos) AC_CONFIG_SUBDIRS(sidos) ;;\n/' "$SYS/configure.in"
    grep -q 'AC_CONFIG_SUBDIRS(sidos)' "$SYS/configure.in"
    (cd "$SYS" && autoconf)
fi

# 4. The port itself
mkdir -p "$SYS/sidos"
cp -Rp "$PORT_DIR/." "$SYS/sidos/"
if [ ! -f "$SYS/sidos/configure" ] || [ "$SYS/sidos/configure.in" -nt "$SYS/sidos/configure" ] \
    || [ "$SYS/sidos/Makefile.am" -nt "$SYS/sidos/Makefile.in" ]; then
    (cd "$SYS/sidos" && aclocal -I ../../.. -I ../../../.. && autoconf && automake --cygnus Makefile)
fi

echo "newlib patched for x86_64-sidos"
