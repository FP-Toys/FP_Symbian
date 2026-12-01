#!/usr/bin/env python3
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
# mksis.py -- an unsigned Symbian 9 package (.sis, SIS v2, S60 3rd edition and later) from files, without makesis.
#
# Why (2026-11-30, docs/work-plan.md task 9: "the editor also as a .sis"): FP_Symbian's build has no makesis (the SDK
# tool is a Windows binary), and our applications are to be installable by themselves, with fpinstall (which takes
# unsigned packages). Written after Symbian's "SIS File Format" document (the field numbers below), the same one
# fpinstall.cpp and NeoSymbian's tools/sis.py read:
#   UIDs (0x10201A7A, 0, package UID, checksum) | SISContents { SISCompressed<SISController>, SISData }
#   SISController: SISInfo, SISSupportedOptions, SISSupportedLanguages (English), SISPrerequisites (the S60 3rd
#   edition and Symbian^3 platform UIDs as target devices), SISProperties, SISInstallBlock (one SISFileDescription
#   a file: its target, SHA-1, EOpInstall), SISDataIndex 0
#   SISData: one SISDataUnit, a SISFileData a file, each deflated (zlib)
# No signature: Symbian's own installer refuses such a package unless the phone allows unsigned ones; fpinstall takes
# it. The optional controller and data checksums are left out (the format allows it).
#
#   python3 mksis.py --uid 0xE0FB0035 --name Editor --vendor FP_Symbian --version 1.0.0 \
#       --file emitter/fpedit.exe='!:\sys\bin\fpedit.exe' --file ...='!:\private\10003a3f\import\apps\fpedit_reg.rsc' \
#       --out fpedit.sis
import argparse
import hashlib
import struct
import sys
import time
import zlib

# SISFieldType
STRING, ARRAY, COMPRESSED, VERSION, DATE, TIME, DATETIME, UID, LANGUAGE = 1, 2, 3, 4, 6, 7, 8, 9, 11
CONTENTS, CONTROLLER, INFO, SUPPORTED_LANGUAGES, SUPPORTED_OPTIONS, PREREQUISITES, DEPENDENCY = 12, 13, 14, 15, 16, 17, 18
PROPERTIES, FILE_DESCRIPTION, HASH, INSTALL_BLOCK = 19, 24, 25, 28
DATA, DATA_UNIT, FILE_DATA, BLOB, DATA_INDEX = 30, 31, 32, 37, 40

SIS_UID1 = 0x10201A7A
LANG_ENGLISH = 1
OP_INSTALL = 1
HASH_SHA1 = 1
DEFLATE = 1
# the platforms a package says it runs on (makesis's [0x101F7961], ..., {"Series60ProductID"} lines)
TARGETS = (0x101F7961, 0x1028315F, 0x20022E6D)   # S60 3rd edition, S60 5th edition, Symbian^3


def crc16(data: bytes, crc: int = 0) -> int:
    """CRC-CCITT (polynomial 0x1021, initial 0), as euser's Mem::Crc"""
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) if crc & 0x8000 else crc << 1
            crc &= 0xFFFF
    return crc


def uid_checksum(uid1: int, uid2: int, uid3: int) -> int:
    """TCheckedUid: the CRC of the even bytes of the 12, and of the odd ones in the high half"""
    b = struct.pack("<III", uid1, uid2, uid3)
    return (crc16(b[1::2]) << 16) | crc16(b[0::2])


def pad(b: bytes) -> bytes:
    return b + b"\0" * (-len(b) % 4)


def length(n: int) -> bytes:
    return struct.pack("<I", n) if n < 0x80000000 else struct.pack("<II", (n & 0x7FFFFFFF) | 0x80000000, n >> 31)


def field(ftype: int, body: bytes) -> bytes:
    return struct.pack("<I", ftype) + length(len(body)) + pad(body)


def array(etype: int, bodies) -> bytes:
    """SISArray: the elements' type once, then each element without its type"""
    out = struct.pack("<I", etype)
    for body in bodies:
        out += length(len(body)) + pad(body)
    return field(ARRAY, out)


def string(text: str) -> bytes:
    return text.encode("utf-16-le")


def compressed(data: bytes) -> bytes:
    return struct.pack("<IQ", DEFLATE, len(data)) + zlib.compress(data, 9)


def build(uid: int, name: str, vendor: str, version, files) -> bytes:
    now = time.gmtime()
    info = (field(UID, struct.pack("<I", uid))
            + field(STRING, string(vendor))
            + array(STRING, [string(name)])
            + array(STRING, [string(vendor)])
            + field(VERSION, struct.pack("<iii", *version))
            + field(DATETIME, field(DATE, struct.pack("<HBB", now.tm_year, now.tm_mon - 1, now.tm_mday))
                    + field(TIME, struct.pack("<BBB", now.tm_hour, now.tm_min, now.tm_sec)))
            + struct.pack("<BB", 0, 0))                     # install type: a standard installation; flags: none
    targets = [field(UID, struct.pack("<I", t)) + array(STRING, [string("Series60ProductID")]) for t in TARGETS]
    prerequisites = array(DEPENDENCY, targets) + array(DEPENDENCY, [])
    descriptions, file_data = [], []
    for index, (src, target) in enumerate(files):
        data = open(src, "rb").read()
        packed = compressed(data)
        descriptions.append(
            field(STRING, string(target))
            + field(STRING, string(""))                       # MIME type
            + field(HASH, struct.pack("<I", HASH_SHA1) + field(BLOB, hashlib.sha1(data).digest()))
            + struct.pack("<IIQQI", OP_INSTALL, 0, len(packed) - 12, len(data), index))
        file_data.append(field(COMPRESSED, packed))
    install_block = (array(FILE_DESCRIPTION, descriptions)
                     + array(CONTROLLER, [])                  # embedded packages
                     + array(26, []))                         # SISIf blocks
    controller = field(CONTROLLER,
                       field(INFO, info)
                       + field(SUPPORTED_OPTIONS, array(33, []))
                       + field(SUPPORTED_LANGUAGES, array(LANGUAGE, [struct.pack("<I", LANG_ENGLISH)]))
                       + field(PREREQUISITES, prerequisites)
                       + field(PROPERTIES, array(20, []))
                       + field(INSTALL_BLOCK, install_block)
                       + field(DATA_INDEX, struct.pack("<I", 0)))
    # SISData: SISArray<SISDataUnit>; a unit: SISArray<SISFileData>; a SISFileData: one SISCompressed field
    contents = field(CONTENTS,
                     field(COMPRESSED, compressed(controller))
                     + field(DATA, array(DATA_UNIT, [array(FILE_DATA, file_data)])))
    head = struct.pack("<III", SIS_UID1, 0, uid)
    return head + struct.pack("<I", uid_checksum(SIS_UID1, 0, uid)) + contents


def main() -> int:
    ap = argparse.ArgumentParser(description="an unsigned Symbian 9 package (.sis) from files")
    ap.add_argument("--uid", required=True, type=lambda s: int(s, 0))
    ap.add_argument("--name", required=True)
    ap.add_argument("--vendor", required=True)
    ap.add_argument("--version", default="1.0.0")
    ap.add_argument("--file", action="append", required=True, help="source=target (target like !:\\sys\\bin\\x.exe)")
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    version = tuple(int(x) for x in a.version.split("."))
    files = [tuple(f.split("=", 1)) for f in a.file]
    sis = build(a.uid, a.name, a.vendor, version, files)
    open(a.out, "wb").write(sis)
    print("mksis: %s, %d files, %d bytes" % (a.out, len(files), len(sis)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
