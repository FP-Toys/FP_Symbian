#!/bin/sh
# prepare-build.sh -- copy all extra_apps into build/layers/ui/apps/ with corrected MMP files,
# create missing .pkg and _reg.rss files, and add entries to components_ui.py.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/.." && pwd)
BUILD_APPS="$ROOT/build/layers/ui/apps"

echo "=== Copying extra_apps to build directory ==="
for app_dir in "$HERE"/extra_apps/*/; do
    [ -d "$app_dir" ] || continue
    name=$(basename "$app_dir")
    # skip vlc_symbian (not compiled)
    [ "$name" = "vlc_symbian" ] && continue

    # find the main .cpp file
    cpp=$(find "$app_dir" -maxdepth 1 -name "fp*.cpp" -o -name "*.cpp" | head -1)
    [ -z "$cpp" ] && { echo "SKIP $name: no .cpp"; continue; }
    cpp_base=$(basename "$cpp" .cpp)

    # find MMP
    mmp=$(find "$app_dir" -maxdepth 1 -name "*.mmp" | head -1)

    # determine UID from MMP or CPP
    uid=""
    if [ -n "$mmp" ]; then
        uid=$(grep -i 'UID.*0xE0FB' "$mmp" | grep -oE '0xE0FB[0-9A-Fa-f]+' | tail -1)
    fi
    if [ -z "$uid" ]; then
        uid=$(grep -oE '0xE0FB[0-9A-Fa-f]+' "$cpp" | head -1)
    fi
    [ -z "$uid" ] && { echo "SKIP $name: no UID found"; continue; }

    dest="$BUILD_APPS/$cpp_base"
    mkdir -p "$dest"

    # copy .cpp
    cp "$cpp" "$dest/"

    # write build-system MMP
    cat > "$dest/$cpp_base.mmp" <<MMP
#include <platform_paths.hrh>
TARGET          $cpp_base.exe
TARGETTYPE      exe
UID             0x100039CE $uid
VENDORID        0
CAPABILITY      None
EPOCSTACKSIZE   0x5000
EPOCHEAPSIZE    0x1000 0x100000
SOURCEPATH      .
SOURCE          $cpp_base.cpp
USERINCLUDE     . ../common
APP_LAYER_SYSTEMINCLUDE
MW_LAYER_SYSTEMINCLUDE_SYMBIAN
OS_LAYER_SYSTEMINCLUDE_SYMBIAN
SYSTEMINCLUDE   ../../oss.FCL.sf.mw.appsupport/appfw/apparchitecture/inc
LIBRARY         euser.lib efsrv.lib apparc.lib cone.lib eikcore.lib avkon.lib ws32.lib gdi.lib bafl.lib fbscli.lib hal.lib
START RESOURCE  ${cpp_base}_reg.rss
TARGETPATH      \\private\\10003a3f\\apps
END
MMP

    # write _reg.rss
    cat > "$dest/${cpp_base}_reg.rss" <<RSS
#include <appinfo.rh>
UID2 KUidAppRegistrationResourceFile
UID3 $uid
RESOURCE APP_REGISTRATION_INFO
	{
	app_file = "$cpp_base";
	}
RSS

    # ensure native_apps has a correct .pkg
    pkg_file="$app_dir/$cpp_base.pkg"
    if [ ! -f "$pkg_file" ]; then
        # check for other .pkg files
        other_pkg=$(find "$app_dir" -maxdepth 1 -name "*.pkg" | head -1)
        if [ -n "$other_pkg" ]; then
            pkg_file="$other_pkg"
        else
            # create .pkg
            app_name=$(echo "$name" | sed 's/_/ /g' | awk '{for(i=1;i<=NF;i++) $i=toupper(substr($i,1,1)) substr($i,2)}1')
            cat > "$app_dir/$cpp_base.pkg" <<PKG
UID=$uid
NAME=$app_name
EXE=$cpp_base.exe
REG=${cpp_base}_reg.rsc
PKG
            echo "  Created $cpp_base.pkg"
        fi
    fi

    echo "  OK $cpp_base ($uid) -> $dest"
done

echo ""
echo "=== Done. Now add entries to components_ui.py and run the build. ==="
