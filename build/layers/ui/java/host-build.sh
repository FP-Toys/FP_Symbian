#!/bin/bash
# FP_Symbian (2026). EPL-1.0. The host half of the Java runtime (docs/j2me.md): Phorepoc/phejrt's recipes j1, j2 and j3
# (GPL-2.0) in an ubuntu:24.04 amd64 container. Run from the Mac:
#   git clone https://github.com/Phorepoc/phejrt.git /Volumes/FPSym/jrt/src-phejrt
#   docker run --rm --platform linux/amd64 -v /Volumes/FPSym/jrt:/build/jrt -v "$PWD/build/layers/ui/java:/fpsymjava:ro" \
#     ubuntu:24.04 bash /fpsymjava/host-build.sh
# (since 2026-11-30 our classes for MIDlet games go into the phoneME tree before j3: fpsym-classes.sh; to build j3
# again alone, host-j3.sh). NOTE: j3's G5 step removes $J1_WORK/phejrt: keep the checkout elsewhere
# (src-phejrt) and point the recipes at it.
# FP_Symbian (2026-11-30): phejrt's prepare.sh steps (j1, j2, j3) in an ubuntu:24.04 amd64 container, /build/jrt = /Volumes/FPSym/jrt
set -eu
apt-get -o Acquire::Retries=8 update -qq
DEBIAN_FRONTEND=noninteractive apt-get -o Acquire::Retries=8 install -y -qq --fix-missing openjdk-8-jdk-headless gcc-multilib g++-multilib make git gawk zip patch file ca-certificates python3 >/dev/null
export JDK_DIR=/usr/lib/jvm/java-8-openjdk-amd64 J1_WORK=/build/jrt
echo "== deps ok $(date +%T)"
bash /build/jrt/src-phejrt/recipes/j1-host.sh build
echo "== j1 done $(date +%T)"
J2_TIMEOUT=30 bash /build/jrt/src-phejrt/recipes/j2-host.sh || echo "== j2 failed (rc $?)"
echo "== j2 done $(date +%T)"
bash /fpsymjava/fpsym-classes.sh /build/jrt/pm /fpsymjava/classes
bash /build/jrt/src-phejrt/recipes/j3-gen.sh
echo "== j3 done $(date +%T)"
ls -l /build/jrt/j3/group/phemidp.mmp /build/jrt/j1/hello.jar
