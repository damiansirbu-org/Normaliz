#!/usr/bin/env bash

set -e

echo "::group::flint"

source $(dirname "$0")/common.sh

CONFIGURE_FLAGS="--prefix=${PREFIX}"

if [ "$OSTYPE" != "msys" ]; then
	CONFIGURE_FLAGS="${CONFIGURE_FLAGS} --with-mpfr=${PREFIX} --enable-static"
else # only static here, we take shared from MSYS repository
	CONFIGURE_FLAGS="${CONFIGURE_FLAGS} --with-gmp=${MSYS_STANDARD_LOC} --with-mpfr=${MSYS_STANDARD_LOC} --disable-shared"
fi

if [ "$GMP_INSTALLDIR" != "" ]; then
    CONFIGURE_FLAGS="${CONFIGURE_FLAGS} --with-gmp=${GMP_INSTALLDIR}"
fi

FLINT_CFLAGS="${FLINT_CFLAGS:--O2 -g}"

## script for the installation of Flint for the use in libnormaliz

FLINT_VERSION="3.3.1"
FLINT_URL="https://flintlib.org/download/flint-${FLINT_VERSION}.tar.gz"
FLINT_SHA256=64d70e513076cfa971e0410b58c1da5d35112913e9a56b44e2c681b459d3eafb

echo "Installing FLINT..."

mkdir -p ${NMZ_OPT_DIR}/Flint_source/
cd ${NMZ_OPT_DIR}/Flint_source
../../download.sh ${FLINT_URL} ${FLINT_SHA256}
if [ ! -d flint-${FLINT_VERSION} ]; then
    tar -xvf flint-${FLINT_VERSION}.tar.gz
fi
cd flint-${FLINT_VERSION}
# MSYS2 clang environments (Windows on ARM): FLINT merges each directory's
# objects with "ld -r", which the clang linker (lld, COFF) does not support.
# Build one archive per directory instead and collect their members with
# llvm-ar's quick append "L"; duplicate member names across directories are
# kept, as the merged objects kept them.
if [ "$OSTYPE" == "msys" ] && [[ "$MSYSTEM" == CLANG* ]] && grep -q 'LD) -r' Makefile.in; then
    sed -i -e 's|@\$(LD) -r \$(\$(1)_OBJS) -o \$(BUILD_DIR)/\$(1)_merged\.o|@$(AR) rcs $(BUILD_DIR)/$(1)_merged.o $($(1)_OBJS)|' \
           -e 's|@\$(AR) rcs \$(FLINT_DIR)/\$(FLINT_LIB_STATIC) \$(MERGED_OBJS)|@rm -f $(FLINT_DIR)/$(FLINT_LIB_STATIC) \&\& $(AR) qcL $(FLINT_DIR)/$(FLINT_LIB_STATIC) $(MERGED_OBJS) \&\& $(AR) s $(FLINT_DIR)/$(FLINT_LIB_STATIC)|' \
           Makefile.in
fi
if [ ! -f Makefile ]; then
    ./configure ${CONFIGURE_FLAGS} CFLAGS="${FLINT_CFLAGS}"
fi
if grep -E '(^|[^[:alnum:]_])-m(arch|tune|avx)' Makefile; then
    echo "error: FLINT configure emitted CPU-specific compiler flags"
    exit 1
fi
# patch to avoid PIE clash in Ubuntu >= 16-10
## if [[ $OSTYPE == "linux-gnu" ]]; then
## sed -i s/"-Wl,"// Makefile.subdirs
## fi
# make -j4 # verbose
make install -j8
