#!/bin/bash
# FP_Symbian (2026). EPL-1.0. The test MIDlet suite (FpNokiaTest, FpGameTest: "FP Java Test") as a jar, against the
# host build's MIDP classes (with ours: java/classes), compiled, preverified and packed as phejrt's j1 packs HelloJ1.
# From the repository's top, on the Mac, after host-j3.sh:
#   docker run --rm --platform linux/amd64 -v /Volumes/FPSym/jrt:/build/jrt -v "$PWD/build/layers/ui/java:/fpsymjava:ro" \
#     fpsym-jrt-host:2 bash /fpsymjava/test/build-test.sh
# -> /Volumes/FPSym/jrt/test/fptest.jar (and fptest.jad beside it)
set -eu
JDK=/usr/lib/jvm/java-8-openjdk-amd64
CP=/build/jrt/out/javacall3/classes.zip
PV=/build/jrt/out/cldc3/javacall_c/dist/bin/preverify
T=/build/jrt/test
rm -rf $T && mkdir -p $T/c $T/v
$JDK/bin/javac -encoding UTF-8 -nowarn -source 1.3 -target 1.1 -bootclasspath $CP -d $T/c /fpsymjava/test/*.java 2>&1 \
    | grep -v "^warning\|bootstrap" || true
$PV -classpath $CP -d $T/v $T/c
( cd $T/v && $JDK/bin/jar cfm ../fptest.jar /fpsymjava/test/MANIFEST.MF *.class )
size=$(stat -c %s $T/fptest.jar)
printf 'MIDlet-Name: FP Java Test\nMIDlet-Vendor: FP_Symbian\nMIDlet-Version: 1.2.3\nMIDlet-Jar-URL: http://example.invalid/games/fptest.jar\nMIDlet-Jar-Size: %s\nMIDlet-1: Nokia Test, , FpNokiaTest\nMIDlet-2: Game Test, , FpGameTest\nTest-Key: hello from the jad\n' "$size" > $T/fptest.jad
ls -l $T/fptest.jar $T/fptest.jad
unzip -l $T/fptest.jar
