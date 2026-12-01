"""components_ui -- the "ui" layer's components, added to symbian-2010's emitter/components.py registry.

Same fields as components.py (mmp relative to src/, rom, def, defs, flags, nosrc, extra, rtti, ...).
A LIBRARY that is not registered here or in components.py is not built: build_mmp.py turns the calls into it into
loud stubs (they fail if called). That is how the circular S60 dependencies (cone -> ... -> avkon) are cut:
docs/avkon-plan.md.

Layer 1 (docs/avkon-plan.md): CONE, its graphics utilities, FEP base, the view server, the app architecture, Uikon.
Added a few at a time, as each one builds.
"""
CUI = "oss.FCL.sf.mw.classicui"
APP = "oss.FCL.sf.mw.appsupport"
INP = "oss.FCL.sf.mw.inputmethods"
TXT = "oss.FCL.sf.os.textandloc"
OSSRV = "oss.FCL.sf.os.ossrv"
DSRV = "oss.FCL.sf.os.devicesrv"
PDATA = "oss.FCL.sf.os.persistentdata"
UIR = "oss.FCL.sf.mw.uiresources"

COMPONENTS = {
    # --- layer 1, batch 1: CONE and what it links that has no UI of its own ---
    "numberconversion": dict(mmp=f"{TXT}/textrendering/numberformatting/group/NumberConversion.mmp"),
    "egul": dict(mmp=f"{CUI}/lafagnosticuifoundation/uigraphicsutils/group/EGUL.MMP"),
    "viewsrv": dict(mmp=f"{APP}/appfw/viewserver/group/VIEWSRV.MMP"),
    "viewcli": dict(mmp=f"{APP}/appfw/viewserver/group/VIEWCLI.MMP"),
    "cone": dict(mmp=f"{CUI}/lafagnosticuifoundation/cone/group/CONE.MMP"),
    "fepbase": dict(mmp=f"{INP}/fep/frontendprocessor/group/FEPBASE.MMP"),
    # --- layer 1, batch 2: the application architecture, rich text, system state, Uikon core ---
    "apmime": dict(mmp=f"{OSSRV}/genericservices/mimerecognitionfw/apmime/APMIME.MMP"),
    "apparc": dict(mmp=f"{APP}/appfw/apparchitecture/group/APPARC.MMP"),
    "apfile": dict(mmp=f"{APP}/appfw/apparchitecture/group/APFILE.MMP"),
    "apgrfx": dict(mmp=f"{APP}/appfw/apparchitecture/group/APGRFX.MMP"),
    "apserv": dict(mmp=f"{APP}/appfw/apparchitecture/group/APSERV.MMP"),
    "aplist": dict(mmp=f"{APP}/appfw/apparchitecture/group/APLIST.MMP"),
    "ssmcmn": dict(mmp=f"{DSRV}/sysstatemgmt/systemstatemgr/cmn/group/ssmcmn.mmp"),
    "sysutil": dict(mmp=f"{DSRV}/commonservices/sysutil/group/sysutil.mmp"),
    "etext": dict(mmp=f"{TXT}/textrendering/texthandling/group/ETEXT.MMP"),
    "clock": dict(mmp=f"{CUI}/lafagnosticuifoundation/clockanim/group/CLOCK.MMP"),
    "eiksrvc": dict(mmp=f"{CUI}/commonuisupport/uikon/group/EIKSRVC.MMP"),
    # eikprivate.cpp: _FOFF(TUnlimitedFileName, iBuf[maxLength]) with a run-time index
    "eikcore": dict(mmp=f"{CUI}/commonuisupport/uikon/group/EIKCORE.MMP", foff_dynamic=True),
    # uiklaf is layer 2: it needs avkon.rsg and AknLayout.lag, made by the Avkon build
    # --- layer 1, batch 3: the central repository server. minigui has only its client (centralrepository.dll);
    # CCoeEnv::ConstructL opens the FEP framework repository (0x10272618, CCoeFepTracker::NewL), the client starts
    # centralrepositorysrv.exe, and without it CCoeEnv::ConstructL left KErrNotFound (emulator, 2026-11-25).
    # Its abclient.lib (backup) and estlib.lib stay unregistered: link stubs.
    # the feature manager server: CAknEnv::InstallAknEnvAsExtensionL -> FeatureManager::InitializeLibL starts it
    # (helloavkon, 2026-11-25); its ROM feature file is mkfeatures.py's
    "featmgrserver": dict(mmp=f"{PDATA}/featuremgmt/featuremgr/group/featmgrserver.mmp", rom="featmgrserver.exe"),
    # the backup server: FeatMgrServer's ConstructL -> CBaBackupSessionWrapper::NewL -> RBaBackupSession::Connect
    # starts baksrvs.exe; without it the feature server left KErrNotFound (helloavkon probe, 2026-11-25)
    "baksrv": dict(mmp=f"{OSSRV}/lowlevellibsandfws/apputils/group/Baksrv.mmp"),
    "baksrvs": dict(mmp=f"{OSSRV}/lowlevellibsandfws/apputils/group/Baksrvs.mmp", rom="baksrvs.exe"),
    # with the window server running, baksrvs.exe loads Uikon's backup server instead (Baksrvs.cpp RunServerL)
    "eikbackupsrv": dict(mmp=f"{CUI}/commonuisupport/uikon/group/EIKBACKUPSRV.MMP"),
    "charconv": dict(mmp=f"{TXT}/charconvfw/charconv_fw/group/charconv.mmp"),
    "bsulinifile": dict(mmp=f"{OSSRV}/lowlevellibsandfws/apputils/bsul/group/bsulinifile.mmp"),
    "centralrepositorysrv": dict(mmp="oss.FCL.sf.os.persistentdata/persistentstorage/centralrepository/group/"
                                     "cenrepsrv.mmp", rom="centralrepositorysrv.exe"),
    # --- layer 2, batch A: Avkon's direct LIBRARYs that need nothing unregistered (or one stub at most) ---
    "bmpanim": dict(mmp=f"{CUI}/lafagnosticuifoundation/bmpanimation/group/BmpAnim.mmp"),
    "cdlengine": dict(mmp=f"{UIR}/layouts/cdl/CdlEngine/group/CdlEngine.mmp"),
    # the CDL server: CAknEnv::ConstructL -> CdlEngine::CreateCdlEngineL -> RCdlSession starts it (helloavkon, 2026-11-25)
    "cdlserver": dict(mmp=f"{UIR}/layouts/cdl/CdlServer/group/CdlServer.mmp", rom="cdlserver.exe"),
    "cenrepnotifhandler": dict(mmp=f"{PDATA}/persistentstorage/centralrepository/cenrepnotifierhandler/group/"
                                   "cenrepnotifhandler.mmp"),
    "featmgr": dict(mmp=f"{PDATA}/featuremgmt/featuremgr/group/featmgr.mmp"),
    "hlplch": dict(mmp=f"{CUI}/uiutils/hlplch/group/hlplch.mmp"),
    "numbergrouping": dict(mmp=f"{TXT}/textandlocutils/numbergrouping/group/NumberGrouping.mmp"),
    "tagma": dict(mmp=f"{TXT}/textrendering/textformatting/group/TAGMA.MMP"),
    "form": dict(mmp=f"{TXT}/textrendering/textformatting/group/FORM2.MMP"),
    "etul": dict(mmp=f"{CUI}/lafagnosticuifoundation/uigraphicsutils/group/etul.mmp"),
    "commonengine": dict(mmp=f"{OSSRV}/genericservices/s60compatibilityheaders/commonengine/group/commonengine.mmp"),
    "fontutils": dict(mmp=f"{UIR}/fontsupport/fontutils/FontUtils/group/FontUtils.mmp"),
    "fontprovider": dict(mmp=f"{UIR}/fontsupport/fontprovider/Group/FontProvider.mmp"),
    "aknpictograph": dict(mmp=f"{UIR}/pictographs/AknPictograph/group/AknPictograph.mmp"),
    "findutil": dict(mmp=f"{CUI}/uiutils/Findutil/group/FindUtil.mmp"),
    # --- layer 2, batch B: the Avkon cluster. eikcoctl, eikctl, eikdlg, avkon, uiklaf and the icon, skin and
    # layout libraries call each other in a circle; build_mmp.py links a registered library by its .def, so the
    # circle is fine once they are all registered. Left out (their calls are link stubs): aknphysics (kinetic
    # scrolling, touch), aknlistloadertfx, akntransitionutils, servicehandler, ptiengine, hwrmlightclient,
    # mediatorclient, jplangutil, oommonitor; and touchfeedback, tacticon, insock, lockclient, phoneclient, lbs,
    # which no package we have contains (docs/avkon-plan.md).
    "field": dict(mmp=f"{TXT}/textrendering/texthandling/group/FIELD.MMP"),
    "gfxtrans": dict(mmp=f"{CUI}/lafagnosticuifoundation/graphicseffects/group/GfxTransEffect.mmp"),
    "gfxtransadapter": dict(mmp=f"{CUI}/lafagnosticuifoundation/graphicseffects/group/GfxTransAdapterStub.mmp"),
    "uiklaf": dict(mmp=f"{CUI}/uifw/uiklaf/Group/UIKLAF.MMP"),
    "eikcoctllaf": dict(mmp=f"{CUI}/uifw/uiklaf/Group/EikCoCtlLaf.MMP"),
    # eikcba.cpp: dynamic_cast
    "eikcoctl": dict(mmp=f"{CUI}/uifw/EikStd/coctlsrc/EIKCOCTL.MMP", rtti=True),
    "eikctl": dict(mmp=f"{CUI}/uifw/eikctl/group/eikctl.mmp"),
    "eikdlg": dict(mmp=f"{CUI}/uifw/EikStd/dlgsrc/EIKDLG.MMP"),
    # AknBitmap.h: dynamic_cast
    "aknicon": dict(mmp=f"{UIR}/uigraphics/AknIcon/group/AknIcon.mmp", rtti=True),
    # the icon server: CAknEnv::ConstructL -> RAknIconSrvClient::Connect starts it (helloavkon, 2026-11-25)
    "akniconsrv": dict(mmp=f"{UIR}/uigraphics/AknIcon/group/AknIconSrvMain.mmp", rom="akniconsrv.exe"),
    # the skin server: AknIconSrv's precacher opens an RAknsSrvSession (aknskinsrv.dll) -> AknSkinSrv.exe (helloavkon,
    # 2026-11-25: EUSRNIMP from CAknIconSrvPrecacher::NewL). DRM, ICL, SVG, XML, backup ... stay link stubs for now
    "aknskinsrv": dict(mmp=f"{UIR}/skins/AknSkins/group/AknSkinSrv.mmp", rom="aknskinsrv.dll"),
    "aknskinsrv_exe": dict(mmp=f"{UIR}/skins/AknSkins/group/AknSkinSrvMain.mmp", rom="aknskinsrv.exe"),
    "aknskinrenderlib": dict(mmp=f"{UIR}/skins/AknSkins/group/AknSkinRenderLib.mmp", rom="aknskinrenderlib.dll"),
    "aknskins": dict(mmp=f"{UIR}/skins/AknSkins/group/AknSkins.mmp"),
    "aknlayout2": dict(mmp=f"{UIR}/layouts/aknlayout2/group/AknLayout2.mmp"),
    "aknlayout2scalable": dict(mmp=f"{UIR}/layouts/aknlayout2/group/AknLayout2Scalable.mmp"),
    "akncapserverclient": dict(mmp=f"{CUI}/uifw/AknGlobalUI/AknCapServer/group/AknCapServerClient.mmp"),
    "aknnotify": dict(mmp=f"{CUI}/uifw/AvKon/notifsrc/aknNotify.mmp"),
    # aknnavi.cpp: dynamic_cast
    "avkon": dict(mmp=f"{CUI}/uifw/AvKon/group/avkon.mmp", rtti=True),
    # eikcdlg.rsg: Uikon's common dialogs' resources, which avkon's eikon.rsg includes (the DLL is not needed yet)
    "rsc_eikcdlg": dict(mmp=f"{CUI}/uifw/EikStd/cdlgsrc/EIKCDLG.MMP", rsc_only=True),
    # --- our test programs (build/layers/ui/apps) ---
    "hellocone": dict(mmp="fpsym.apps/hellocone/hellocone.mmp", rom="hellocone.exe"),
    "helloavkon": dict(mmp="fpsym.apps/helloavkon/helloavkon.mmp", rom="helloavkon.exe"),
    # --- resources only (rsc_only: the resources step compiles them, the components step skips them) ---
    # errorres.rsg / \resource\errors\errorres.rsc: the error texts eikcore's eikerror.cpp includes
    "rsc_errorres": dict(mmp=f"{OSSRV}/genericservices/s60compatibilityheaders/commonengineresources/group/"
                             "commonengineresources.mmp", rsc_only=True),
}

# Every ui layer component: no USIF (shims/no_usif.h) and the ui layer's stand-in headers (shims/inc, searched last);
# apply.sh copies shims/ to toolchain/shims_ui
for _c in COMPONENTS.values():
    _c["flags"] = _c.get("flags", []) + ["-include", "toolchain/shims_ui/no_usif.h",
                                         "-idirafter", "toolchain/shims_ui/inc"]
