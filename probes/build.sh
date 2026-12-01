#!/bin/sh
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
# Builds one bare-metal probe for the Nokia 215 4G (UMS9117) with FPDoom's runtime.
#   sh build.sh <probe>          e.g.  sh build.sh symprobe
# Everything the probe needs is in this repository (probes/<probe>/main.c and
# probes/common/), except FPDoom's runtime, which is taken from an FPDoom
# checkout at the pinned commit below. Environment:
#   NDK      .../ndk/<ver>/toolchains/llvm/prebuilt/<host>  (default: the Windows NDK 30;
#            on the Mac, Homebrew's llvm)
#   FPDOOM   an FPDoom checkout (default $HOME/fpdoom_bt; cloned if missing)
#   FPGAMES  the FP_Games checkout; if it exists, the .bin is also copied to its
#            Nokia215_4G_2024/ launch folder (default /mnt/c/Users/user/FP_Games)
# Output: probes/<probe>/<probe>.bin. Run it with probes/run/run_<probe>.bat.
#
# Verified 2026-11-24: symprobe, symtick and symload built against a clean
# FPDoom at FPDOOM_COMMIT are byte-identical to the ones that ran on the phone.
set -e
FPDOOM_COMMIT=0311a6d5166a94066463ce65bad0d214daa394ed
APP=${1:?usage: sh build.sh <probe>}
HERE=$(cd "$(dirname "$0")" && pwd)
if [ "$(uname)" = Darwin ]; then
	# the Mac: Homebrew's llvm + lld, FPDoom on the case-sensitive disk image (README, section 6)
	FPDOOM=${FPDOOM:-/Volumes/FPSym/fpdoom_bt}
	FPGAMES=${FPGAMES:-$HOME/Desktop/FP_Games}
	NDK=${NDK:-/opt/homebrew/opt/llvm}
	PATH=/opt/homebrew/opt/lld/bin:$PATH; export PATH
else
	FPDOOM=${FPDOOM:-$HOME/fpdoom_bt}
	FPGAMES=${FPGAMES:-/mnt/c/Users/user/FP_Games}
	NDK=${NDK:-/mnt/c/Users/user/AppData/Local/Android/Sdk/ndk/30.0.16248370/toolchains/llvm/prebuilt/windows-x86_64}
fi
COMMON=$HERE/common
[ -f "$HERE/$APP/main.c" ] || { echo "no $HERE/$APP/main.c" >&2; exit 1; }
EXE=""; [ -f "$NDK/bin/clang.exe" ] && EXE=.exe
if [ ! -d "$FPDOOM" ]; then
	git clone https://github.com/ilyakurdyukov/fpdoom "$FPDOOM"
	git -C "$FPDOOM" checkout -q "$FPDOOM_COMMIT"
fi
HEAD=$(git -C "$FPDOOM" rev-parse HEAD 2>/dev/null || echo unknown)
[ "$HEAD" = "$FPDOOM_COMMIT" ] || echo "warning: $FPDOOM is at $HEAD, the probes were verified with $FPDOOM_COMMIT" >&2
if [ "$(uname)" = Darwin ]; then
	make -C "$FPDOOM/pack_reloc" CFLAGS="-O2 -Wall -std=c99 -Wno-unused -I$HERE/tools-src/elfcompat"   # no <elf.h> on macOS
else
	make -C "$FPDOOM/pack_reloc"
fi
rm -rf "$FPDOOM/$APP"; mkdir -p "$FPDOOM/$APP"
cp "$HERE/$APP"/*.c "$COMMON"/*.c "$COMMON"/*.h "$FPDOOM/$APP/"
for h in "$HERE/$APP"/*.h; do if [ -f "$h" ]; then cp "$h" "$FPDOOM/$APP/"; fi; done   # e.g. symboot/splash_rle.h
cat > "$FPDOOM/$APP/Makefile" <<EOF
NAME = $APP
TWO_STAGE = 0
APP_SRCS = main gfx
APP_OBJS1 = \$(APP_SRCS:%=\$(OBJDIR)/app/%.o)
APP_OBJS2 =
include ../buildinc.make
APP_CFLAGS += -std=gnu99 -I\$(SYSDIR)
EOF
SYSROOT=$NDK/sysroot
[ -n "$EXE" ] && SYSROOT=$(wslpath -m "$SYSROOT" 2>/dev/null || echo "$SYSROOT")
# the NDK has a sysroot; Homebrew's llvm has none, and FPDoom's own headers ($SYSDIR/include) are enough
SYSARG=""; [ -d "$SYSROOT" ] && SYSARG="SYSROOT=$SYSROOT"
make -C "$FPDOOM/$APP" T117=1 \
	CC="$NDK/bin/clang$EXE --target=armv7a-linux-androideabi21" \
	NM="$NDK/bin/llvm-nm$EXE" OBJCOPY="$NDK/bin/llvm-objcopy$EXE" \
	LD_EXTRA="-fuse-ld=lld" $SYSARG
cp "$FPDOOM/$APP/$APP.bin" "$HERE/$APP/$APP.bin"
if [ -d "$FPGAMES/Nokia215_4G_2024" ]; then
	cp "$FPDOOM/$APP/$APP.bin" "$FPGAMES/Nokia215_4G_2024/$APP.bin"
fi
echo "built: $HERE/$APP/$APP.bin"
