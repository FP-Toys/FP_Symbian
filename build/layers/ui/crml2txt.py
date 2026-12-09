# SPDX-License-Identifier: Apache-2.0
# Copyright the NeoSymbian Authors. From NeoSymbian/build, tools/crml2txt.py at commit cb958a2
# (build/third_party/neosymbian/tools/crml2txt.py, unchanged, with its LICENSE beside it).
# Modified for FP_Symbian (2026): the CRMLS list (the repositories FP_Symbian's UI start-up opens, from the packages
# of its own release: some sit elsewhere in the 2010 master than in the RCL_3 NeoSymbian builds), and REPO / OUT
# from the command line (build/layers/ui/apply.sh runs it in the build volume).
"""crml2txt -- Central Repository initialisation files (<uid>.txt) from S60 .crml definitions.

Some S60 repositories ship only as a .crml (the XML the S60 configuration tool turned into the ROM's <uid>.txt / .cre
with the product's values). CentRepSrv reads only .txt / .cre, so a missing one makes CRepository::NewL leave
KErrNotFound. This writes the .txt the configuration tool would have: every key of the .crml with its <value> when
the .crml has one, otherwise the type's zero ("" / 0 / 0.0); the repository's own default read/write policies.

    python3 tools/crml2txt.py            (a build step: CRMLS below -> emitter/cenrep/<uid>.txt, UTF-16 as CentRepSrv wants)
"""

import os
import sys
import xml.etree.ElementTree as ET

REPO = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(REPO, "emitter", "cenrep")
CRMLS = [
    # KCRUidThemes: the skin server (CAknsSrvSettings), the status pane and the task swapper open it
    "oss.FCL.sf.mw.uiresources/skins/AknSkins/conf/themes_102818E8.crml",
    # KCRUidThemesVariation: the skin server reads its local variation when it starts the animated background
    "oss.FCL.sf.mw.uiresources/skins/AknSkins/conf/themes_102818EB.crml",
    # KCRUidAknPhysicsSettings: Avkon's kinetic scrolling (OVERRIDES: off, ODE is not built)
    "oss.FCL.sf.mw.classicui/uifw/AvKon/aknphysics/conf/s60/aknphysics_20021192.crml",
    # the FEP's settings (AknFep's own, fep/aknfep/conf: inputmethods 201045, sources-ui.lock): every CEikEdwin listens to KAknFepClearDirection
    "oss.FCL.sf.mw.inputmethods/fep/aknfep/conf/aknfep_101F876D.crml",
    # application orientation: Avkon's app UI opens it at start-up
    "oss.FCL.sf.mw.appsupport/contextframework/cfw/conf/contextframework_200159ED.crml",
    # the skin server: wallpaper configuration and the DRM helper's settings
    "oss.FCL.sf.mw.uiresources/skins/AknSkins/conf/aknskins_10282CB2.crml",
    "oss.FCL.sf.mw.drm/omadrm/conf/drm5_10205CA7.crml",
    # the profiles engine's active-profile settings (the key sound server listens to the keypad volume there)
    "oss.FCL.sf.mw.gsprofilesrv/profilesservices/ProfileEngine/conf/profilesengine_101F8798.crml",
    # Avkon's test automation hooks: CAknTasHook::ConstructL, in most Avkon controls' constructors
    "oss.FCL.sf.mw.classicui/uifw/AvKon/conf/s60/testability_2001844B.crml",
    # the disk critical levels (SysUtil) and the application icon configuration (the skin server)
    "oss.FCL.sf.os.devicesrv/commonservices/sysutil/conf/sysutil_10205056.crml",
    "oss.FCL.sf.mw.appsupport/appfw/apparchitecture/conf/apparchitecture_1028583d.crml",
    # KCRUidMenu: the Menu Content Service (the Symbian^3 menu, docs/ui-roadmap.md step 3.0; RCL_3 homescreensrv)
    "oss.FCL.sf.mw.homescreensrv/menucontentsrv/conf/s60mcs_101F8847.crml",
    # KCRUidLockConf: the keylock notifier (aknoldstylenotif, loaded for every global note) opens it unguarded, and its
    # leave left the whole notifier library unloaded (2026-12-02, docs/ui-roadmap.md step 2.1)
    "oss.FCL.sf.mw.securitysrv/securitydialogs/Autolock/conf/lock_10283322.crml",
    # KCRUidMiscSettings: the Settings application (GS) opens it unguarded (2026-12-05, docs/s60-ui/stage4-scan.md)
    "oss.FCL.sf.mw.gsprofilesrv/gssettingsuis/Gs/conf/s60settingsuis_1000A82B.crml",
    # the Language plug-in's (GSLangPlugin, 2026-12-06): locale and personalisation settings (GS), the UI language
    # (common engine), the starter's configuration and the screensaver's; it opens each of them unguarded
    "oss.FCL.sf.mw.gsprofilesrv/gssettingsuis/Gs/conf/s60settingsuis_101F8780.crml",
    "oss.FCL.sf.mw.gsprofilesrv/gssettingsuis/Gs/conf/s60settingsuis_101F877C.crml",
    "oss.FCL.sf.os.devicesrv/commonservices/commonengine/conf/commonengine_1020503B.crml",
    "oss.FCL.sf.mw.appsupport/startupservices/Startup/conf/startup_101F8763.crml",
    "oss.FCL.sf.app.screensaver/conf/screensaver_101F8770.crml",
    # KCRUidFileManagerSettings: S60's File manager (2026-12-07) opens it when it starts (its feature manager), and
    # without it the application showed "System error" and closed
    "oss.FCL.sf.app.files/filemanager/conf/s60filemanager_1020506B.crml",
    # S60's Calendar (2026-12-08): its UI's settings, the Calendar (agenda) server's and the missed alarm store's
    "n8.app.organizer/organizer/calendarui/conf/calendarUI_101F874B.crml",
    "n8.app.organizer/organizer/pimappservices/calendar/conf/calendar_10003a5b.crml",
    "n8.app.organizer/organizer/alarmengines/missedalarmstore/conf/missedalarmstore_2001111B.crml",
]
# board values over a .crml's defaults: {uid: {key: value}}
OVERRIDES = {
    "20021192": {0x9: "0"},  # KFeatureEnabled: no kinetic scrolling (ODE, the physics engine, is not built)
    # KCRUidLockConf (LockDomainCRKeys.h), the values the .crml leaves to the product: the keypad lock allowed, its
    # 2-second window, the default mode, and S60's keys, the left soft key (EStdKeyDevice0 0xa4) and then *
    # (EStdKeyNkpAsterisk 0x85), to lock and to unlock (2026-12-04, docs/ui-roadmap.md step 2.4: all zero, the lock
    # was not allowed and had no keys)
    "10283322": {0x2: "1", 0x3: "2000000", 0x4: "1",
                 0x11100: str(0xA4), 0x11200: str(0x85), 0x12100: str(0xA4), 0x12200: str(0x85)},
}
ZERO = {
    "int": "0",
    "real": "0.0",
    "string": '""',
    "string8": '""',
    "binary": "00",
    "selection": "0",
}


def caps(el) -> str:
    out = []
    for a in el.findall("{*}access"):
        cap = a.get("capabilities") or ""
        sid = a.get("sid")
        kind = "rd" if a.get("type") == "R" else "wr"
        if sid:
            out.append(f"sid_{kind}={sid}")
        if cap:
            out.append(f"cap_{kind}={cap.replace(' ', ',')}")
    # CentRepSrv reads a setting's read policy before its write policy (CIniFileIn::ReadSettingL): wr first is corrupt
    return " ".join(sorted(out, key=lambda p: p.split("_", 1)[1].startswith("wr")))


def value(key, typ: str) -> str:
    v = key.find("{*}value")
    if v is None or v.text is None:
        return ZERO.get(typ, "0")
    text = v.text.strip()
    return (
        '"' + text.replace('"', '\\"') + '"' if typ in ("string", "string8") else text
    )


def convert(crml: str) -> tuple[str, str]:
    with open(crml, "rb") as fh:
        raw = fh.read()
    root = ET.fromstring(
        raw.decode("utf-16")
        if raw[:2] in (b"\xff\xfe", b"\xfe\xff")
        else raw.decode("utf-8")
    )
    uid = int(root.get("uidValue") or "0", 16)
    lines = [
        "cenrep",
        "version 1",
        "[owner]",
        root.get("owner") or "0x00000000",
        "[defaultmeta]",
        "0",
        "[platsec]",
        caps(root) or "cap_rd=AlwaysPass cap_wr=AlwaysPass",
        "[Main]",
    ]
    for key in root.findall("{*}key"):
        typ = key.get("type", "int")
        k = int(key.get("int") or "0", 16)
        v = OVERRIDES.get(f"{uid:08X}", {}).get(k, value(key, typ))
        lines.append(f"0x{k:x} {typ} {v} 0 {caps(key)}".rstrip())
    return f"{uid:08x}".upper(), "\r\n".join(lines) + "\r\n"


def main() -> None:
    os.makedirs(OUT, exist_ok=True)
    for rel in CRMLS:
        uid, text = convert(os.path.join(REPO, "src", rel))
        out = os.path.join(OUT, uid + ".txt")
        with open(out, "wb") as fh:
            fh.write(b"\xff\xfe" + text.encode("utf-16-le"))
        print(
            f"crml2txt: {rel} -> {os.path.relpath(out, REPO)} ({text.count(chr(10)) - 9} keys)"
        )


if __name__ == "__main__":
    main()
