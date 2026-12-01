"""mkfeatures -- FP_Symbian ui layer: the feature manager's ROM feature file (Z:\\Private\\10205054\\features.dat).

FP_Symbian (2026). EPL-1.0.

usage: python3 mkfeatures.py <out file>

Why (2026-11-25): CAknEnv::InstallAknEnvAsExtensionL starts with FeatureManager::InitializeLibL(); the client
starts FeatMgrServer.exe, which reads every Z:\\Private\\10205054\\feature* file and panics (EPanicNoDSR) when none
has a default supported range. The S60 build made these files from XML with a tool the open release lacks.

The format, from persistentdata/featuremgmt/featuremgr/src/serverexe/featmgrfeatureregistry.cpp (ValidateHeaderL,
ReadFileL) and featmgrfeatureentry.cpp (TFeatureServerEntry::InternalizeL), little-endian stream:
    TUint32 KFileType = 0x74616566 ("feat")   TUint16 KFileVersion = 1   TUint16 KFileFlags = 0
    TUint32 feature count                     TUint32 DSR count
    feature count x { TUint32 uid, TUint32 flags, TUint32 data }   (flags: featurecmn.h TFeatureFlags, bit 0 Supported)
    DSR count x { TUint32 low uid, TUint32 high uid }

A uid inside a DSR is supported unless the file lists it (IsFeatureSupported). The product here: NO S60 feature is
supported (no touch, no Japanese, no transition effects ...), which is what the Nokia 215 is. Features are added
to FEATURES below one at a time, when a run shows one is needed. The one DSR the server insists on covers
FP_Symbian's own test UID block, which no S60 code asks about.
"""
import struct
import sys

KFileType, KFileVersion, KFileFlags = 0x74616566, 1, 0
SUPPORTED = 1 << 0

# (uid, flags, data, why)
FEATURES = []

# (low, high, why)
DSRS = [(0xE0FB0F00, 0xE0FB0FFF, "FP_Symbian's own block: the server needs one DSR (EPanicNoDSR)")]


def main(out):
    data = struct.pack("<IHHII", KFileType, KFileVersion, KFileFlags, len(FEATURES), len(DSRS))
    for uid, flags, value, _ in sorted(FEATURES):
        data += struct.pack("<III", uid, flags, value)
    for low, high, _ in DSRS:
        data += struct.pack("<II", low, high)
    with open(out, "wb") as fh:
        fh.write(data)
    print(f"mkfeatures: {out}: {len(FEATURES)} features, {len(DSRS)} DSR, {len(data)} bytes")


if __name__ == "__main__":
    main(sys.argv[1])
