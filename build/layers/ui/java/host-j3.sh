#!/bin/bash
# FP_Symbian (2026). EPL-1.0. The host build's J3 step again (Phorepoc/phejrt's recipes/j3-gen.sh, GPL-2.0), with our
# classes for MIDlet games put into the phoneME tree first (fpsym-classes.sh). Needs a finished host-build.sh (j1, j2:
# the phoneME tree, the javacall library). From the repository's top, on the Mac:
#   docker run --rm --platform linux/amd64 -v /Volumes/FPSym/jrt:/build/jrt -v "$PWD/build/layers/ui/java:/fpsymjava:ro" \
#     fpsym-jrt-host:2 bash /fpsymjava/host-j3.sh > /Volumes/FPSym/jrt/j3-fpsym.log 2>&1
# fpsym-jrt-host:2 is ubuntu:24.04 (amd64) with host-build.sh's packages installed, kept with docker commit: the
# install takes minutes under emulation, and the archive's name lookups fail now and then.
set -eu
export JDK_DIR=/usr/lib/jvm/java-8-openjdk-amd64 J1_WORK=/build/jrt
echo "== fpsym classes $(date +%T)"
bash /fpsymjava/fpsym-classes.sh /build/jrt/pm /fpsymjava/classes
echo "== j3 $(date +%T)"
bash /build/jrt/src-phejrt/recipes/j3-gen.sh
echo "== j3 done $(date +%T)"
unzip -l /build/jrt/out/javacall3/classes.zip | grep -c "com/nokia/mid\|SilentPlayer"
ls -l /build/jrt/j3/group/phemidp.mmp
