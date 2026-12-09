# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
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
_GS = "oss.FCL.sf.mw.gsprofilesrv/gssettingsuis/Gs/"
_ABOUT = "oss.FCL.sf.app.utils/extras/about/"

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
    # circle is fine once they are all registered. Left out at first (their calls were link stubs): aknphysics,
    # aknlistloadertfx, akntransitionutils, servicehandler, ptiengine, hwrmlightclient, mediatorclient, jplangutil,
    # oommonitor; and touchfeedback, tacticon, insock, lockclient, phoneclient, lbs, which no package we have
    # contains (docs/avkon-plan.md). Most are registered further down, real or as stand-ins (apps/*subst).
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
    # Uikon's common dialogs, now as the full DLL: akninit.dll links it, and CEikCDlgLibrary::InitializeL sets the alert
    # window (docs/ui-startup-map.md, item 2)
    "eikcdlg": dict(mmp=f"{CUI}/uifw/EikStd/cdlgsrc/EIKCDLG.MMP"),
    # --- layer 2, batch C: AknCapServer, S60's global UI server (status pane, global notes, fast swap). helloavkon
    # stopped in CAknEnv::ConstructL -> CAknSgcClient::CreateL -> RAknUiServer::Connect, which starts akncapserver.exe
    # (2026-11-25, and again on the Mac 2026-11-28). It is an Avkon application itself (CAknNotifierAppServerApplication,
    # from aknnotifierwrapper), linked to eiksrv (Uikon's server side). Left as link stubs for now: eiksrvui,
    # alarmclient, alarmshared, c32, syslangutil, goommonitor, flogger, and the ones of batch B.
    "eiksrv": dict(mmp=f"{CUI}/commonuisupport/uikon/group/eiksrv.mmp"),
    "aknnotifierwrapper": dict(mmp=f"{CUI}/uifw/AknGlobalUI/NotifierWrapper/group/aknnotifierwrapper.mmp"),
    "akndynamicsoftnoteeventmanager": dict(mmp=f"{CUI}/uifw/AknGlobalUI/AknDynamicSoftNote/group/"
                                               "AknDynamicSoftNoteEventManager.mmp"),
    "ecompluginnotifier": dict(mmp=f"{CUI}/uifw/AknGlobalUI/AknCapServer/group/EComPluginNotifier.mmp"),
    # eiksrvsp.cpp: dynamic_cast. It includes eiksrvui.rsg and aknnotpi.rsg: the two rsc_only entries below make them
    "akncapserver": dict(mmp=f"{CUI}/uifw/AknGlobalUI/AknCapServer/group/AknCapServer.mmp", rom="akncapserver.exe",
                         rtti=True),
    # the app list server: RAknUiServer::StartAknCapserverL -> AknStartupApaServerProcess creates APSEXE, then
    # RApaLsSession::StartApp starts akncapserver.exe. Without apsexe.exe in the ROM nothing was started and helloavkon
    # stayed after iStateArray (emulator, 2026-11-28). apserv.dll (layer 1) is its library.
    "apsexe": dict(mmp=f"{APP}/appfw/apparchitecture/group/APSEXE.MMP", rom="apsexe.exe"),
    # (eiksrvui.rsg/.rsc: from the full "eiksrvui" component below; the resources step compiles every component's)
    # aknnotpi.rsg/.rsc from our resources-only mmp (apps/uirsc/aknnotpirsc.mmp says why not AknNotifyPlugin2.mmp)
    "rsc_aknnotpi": dict(mmp="fpsym.apps/uirsc/aknnotpirsc.mmp", rsc_only=True),
    # z:\resource\eikdlg.rsc (CEikDlgLibrary::ResourceFile): no mmp of the package compiles EIKDLG.RSS
    "rsc_eikdlgres": dict(mmp="fpsym.apps/uirsc/eikdlgrsc.mmp", rsc_only=True),
    # the Uikon server: REikAppUiSession (EIKSRVC.CPP) starts eiksrvs.exe when it is not running (static scan of the
    # startup chain, 2026-11-28: RProcess::Create targets missing from the ROM)
    "eiksrvs": dict(mmp=f"{CUI}/commonuisupport/uikon/group/EIKSRVS.MMP", rom="eiksrvs.exe"),
    # the QVGA layout instance (240x320, portrait and landscape, three font sizes, also right-to-left): an ECOM plugin
    # of the CDL engine. akncapserver.exe panicked CdlEng 7 (ECdlEngPanic_NoInstanceLoaded): no layout instance in the
    # ROM (emulator, 2026-11-28). The mmp is the generated one the SF build used (AknLayout2_qvga1.iby); its CDL detail
    # file comes from our resources-only layoutdetail.mmp
    "layoutinst_qvga": dict(mmp=f"{UIR}/layouts/aknlayout2/generated/Qvga_akn_app/layoutinst_qvga.mmp",
                            rom="10281fc6.dll"),
    "rsc_layoutdetail": dict(mmp="fpsym.apps/layoutdetail/layoutdetail.mmp", rsc_only=True),
    # the shared layout instance DLL every QVGA pack also points at (LayoutDllCommon.mk: common_dll = 101fe2aa.dll):
    # the adaptation layers and the Layout_Meta_Data instances. Without it CdlEngine::SetLocalStateL left -1 at
    # interface 0x10204fc6 (Layout_Meta_Data), so akncapserver's CAknEnv::LoadAknLayoutL failed (diag_cdlengine.py,
    # 2026-11-29). Its mmp (generated/layoutinst.mmp) also compiles its CDL detail file into resource\cdl
    "aknlayout2adaptation": dict(mmp=f"{UIR}/layouts/aknlayout2/group/AknLayout2Adaptation.mmp"),
    "layoutinst_common": dict(mmp=f"{UIR}/layouts/aknlayout2/generated/layoutinst.mmp", rom="101fe2aa.dll"),
    # apsexe.exe's ConstructL lists two ECOM interfaces: rule-based launch plug-ins (0x1020d466, CApaScanningRuleBased
    # PlugIns::NewL, no TRAP) and data recognisers (0x101F7D87). With none registered ECOM leaves -17004 and the app
    # list server died (E32USER-CBase 46) before starting akncapserver.exe (phone, 2026-11-28). One of each:
    # our indifferent launch checker (apps/fpsymlaunchcheck), and the SF's HTML/web recogniser
    "fpsymlaunchcheck": dict(mmp="fpsym.apps/fpsymlaunchcheck/fpsymlaunchcheck.mmp", rom="fpsymlaunchcheck.dll"),
    "recweb": dict(mmp=f"{APP}/contenthandling/webrecognisers/recweb/RECWEB.MMP", rom="recweb.dll"),
    # stand-ins for the two out-of-memory monitors akncapserver.exe starts (apps/oomsubst/*.cpp say why): the
    # exports follow the real ones' .def files, so a later swap to the real monitors changes no client
    "goommonitor": {"mmp": "fpsym.apps/oomsubst/goommonitor.mmp", "rom": "goommonitor.dll",
                    "def": "oss.FCL.sf.mw.uiaccelerator/uiacceltk/hitchcock/goommonitor/eabi/goommonitoru.DEF"},
    "oommonitor": {"mmp": "fpsym.apps/oomsubst/oommonitor.mmp", "rom": "oommonitor.dll",
                   "def": "oss.FCL.sf.mw.appsupport/sysresmonitoring/oommonitor/eabi/oommonitorU.DEF"},
    # the installed-languages utility: akncapserver.exe's PublishInstalledLanguagesL calls
    # SysLangUtil::GetInstalledLanguages (z:\resource\bootdata\languages.txt, added by apply.sh)
    "syslangutil": dict(mmp=f"{DSRV}/sysstatemgmt/syslangutil/group/syslangutil.mmp"),
    # S60's Eikon server UI: eiksrvs.exe's CEikServAppUiServer::ConstructL loads \sys\bin\EiksrvUi.dll and leaves
    # without it; akncapserver.exe's iEikSrv.Connect() must succeed (__ASSERT_ALWAYS ... User::Invariant()).
    # Its other libraries are registered (aknnotifyplugin, mediaclientaudio; alarmclient and c32 as stand-ins,
    # apps/platsubst), except eikalert, hbcore and oodmonitor, whose calls stay link stubs
    "eiksrvui": dict(mmp=f"{CUI}/uifw/EikStd/srvuisrc/EIKSRVUI.MMP"),
    # CEikServAppUi::ConstructL's first line is CNotifierDialogController::NewL(0), from AknNotifyPlugin.dll
    # (euser only); unregistered it would be a link stub (EUSRNIMP) (read before the build, 2026-11-29)
    "aknnotifyplugin": dict(mmp=f"{CUI}/uifw/AvKon/AknNotifyPlugin_dll/group/AknNotifyPlugin.mmp"),
    # a silent tone player in place of the MMF client (apps/audiosubst/mediaclientaudio_fpsym.cpp says why): the key
    # sound server creates one when Avkon and eiksrvui initialise their key sounds
    # stand-ins for seven platform libraries the start-up chain calls (apps/platsubst/*_fpsym.cpp say why; listed
    # from the link stubs in log/13-components.log, 2026-11-29). Each exports by the real library's .def, so a later
    # swap to the real library changes no caller. Kinetic scrolling off; no predictive text engine; a light client
    # that controls no light; StartC32 and StartAlarmServer that report success; the DRM package's own no-DRM helper
    # (DRMHelperStub.cpp); and an empty key sound animation for the window server.
    "hwrmlightclient": {"mmp": "fpsym.apps/platsubst/hwrmlightclient.mmp", "rom": "hwrmlightclient.dll",
                        "def": f"{DSRV}/resourcemgmt/hwresourcesmgr/light/eabi/HWRMLightClientU.DEF"},
    # --- NeoSymbian's solutions (build/third_party/neosymbian, docs/references.md), in place of earlier stand-ins ---
    # Avkon's transitions record controls with the remote GC (gfxtrans's CTransitionParticipant): the window
    # server's own, non-NGA, installed as remotegc.dll (as wserv.iby does)
    "remotegc": {"mmp": "oss.FCL.sf.os.graphics/windowing/windowserver/group/remotegc_nonnga.mmp", "rom": "remotegc.dll",
                 "def": "oss.FCL.sf.os.graphics/windowing/windowserver/eabi/RemoteGcU.DEF"},
    # the predictive text engine and its English ITU-T key map (an ECom plug-in): without one CPtiEngine::NewL
    # leaves KErrCorrupt
    "ptiengine": dict(mmp=f"{INP}/textinput/ptienginev2/group/ptienginev2.mmp"),
    "ptikeymappings_itut_01": dict(mmp=f"{INP}/textinput/ptienginev2/languages/PtiKeymappings_ITUT_01.mmp"),
    # and the Hebrew one (2026-12-06): Hebrew in Settings' Writing language list (GSLangPlugin lists the languages
    # PtiEngine has a key map for); fpfep starts in Hebrew when it is chosen
    "ptikeymappings_itut_57": dict(mmp=f"{INP}/textinput/ptienginev2/languages/PtiKeymappings_ITUT_57.mmp"),
    # kinetic scrolling: the real library; its engine (ODE) is created only when the feature is on (NeoSymbian's fix
    # in aknphysics.cpp), and CenRep 20021192 key 9 says off
    "aknphysics": dict(mmp=f"{CUI}/uifw/AvKon/aknphysics/group/aknphysics.mmp"),
    # the key sound animation (no light client: NeoSymbian's fix in AknAnimKeySound.cpp) and the window server click
    # plug-in it asks for MTactileFeedbackServer
    "aknanimdll": dict(mmp=f"{CUI}/uifw/AvKon/animdllsrc/AknAnimDll.mmp"),
    "tactileclickplugin": dict(mmp="oss.FCL.sf.mw.hapticsservices/tactilefeedback/tactileclickplugin/group/tactileclickplugin.mmp"),
    # the Content Access Framework and its plain-file agent: with a skin package in the ROM the skin server asks it
    # whether the skin file is DRM-protected (AknsSrvUtils::IsDrmProtectedL; a link stub there killed the skin
    # server, emulator 2026-11-29). As NeoSymbian's build/emitter/components.py (cb958a2) registers them
    "cafutils": dict(mmp="oss.FCL.sf.os.security/contentmgmt/contentaccessfwfordrm/group/CafUtils.mmp"),
    "caf": dict(mmp="oss.FCL.sf.os.security/contentmgmt/contentaccessfwfordrm/group/caf.mmp"),
    "f32agentui": dict(mmp="oss.FCL.sf.os.security/contentmgmt/contentaccessfwfordrm/group/f32agentui.mmp"),
    "f32agent": dict(mmp="oss.FCL.sf.os.security/contentmgmt/contentaccessfwfordrm/group/f32agent.mmp"),
    # Phorepoc's starter (apps/bootui, EPL-2.0 OR GPL-2.0-or-later): the window server's start-up program
    # (shims/wsini_s60.ini), runs z:\sys\data\bootui.txt (shims/bootui.txt): the UI's servers, then the first app
    "bootui": dict(mmp="fpsym.apps/bootui/bootui.mmp", rom="bootui.exe"),
    # FP_Symbian's home screen (apps/fphome): our own full-screen list of the installed applications, the starter's
    # last line (shims/bootui.txt); old .sis apps start from it on the Avkon environment
    "fphome": dict(mmp="fpsym.apps/fphome/fphome.mmp", rom="fphome.exe"),
    # stand-ins for the Send UI and the SendAs client (apps/sendsubst/*_fpsym.cpp say why): S60 3rd Edition apps
    # import them for their "Send" menu (DEdit: CSendUi::NewL, RSendAs::Connect); creating succeeds, sending leaves
    # KErrNotSupported. Exports by the 2010 libraries' .def (from the N8 release, beside the sources); UID3s as the
    # apps name them in their imports (sendas2{000a0000}[10204285].dll; uidcheck.py checks it after the rom step)
    # the media fetch (2026-12-08): a file from the common file dialog (apps/mgfetchsubst), for Calendar's attachments;
    # it was one of Quickoffice's stubs (below)
    "mgfetch": {"mmp": "fpsym.apps/mgfetchsubst/mgfetch.mmp", "rom": "mgfetch.dll",
                "def": "fpsym.apps/mgfetchsubst/MGFETCHU.DEF"},
    # 2026-12-08: every export implemented, on the 2010 headers in shims/inc (SendUi.h, CMessageData.h, ...)
    "sendui": {"mmp": "fpsym.apps/sendsubst/sendui.mmp", "rom": "sendui.dll",
               "def": "fpsym.apps/sendsubst/SENDUIU.DEF", "flags": ["-idirafter", "toolchain/shims_ui/inc"]},
    "sendas2": {"mmp": "fpsym.apps/sendsubst/sendas2.mmp", "rom": "sendas2.dll",
                "def": "fpsym.apps/sendsubst/sendas2U.DEF"},
    # FP_Symbian's FEP (apps/fpfep): the right soft key deletes in an editor with text (the 215 has no Clear key);
    # the default FEP of the central repository 0x10272618 (apply.sh), so CONE loads it into every application
    "fpfep": dict(mmp="fpsym.apps/fpfep/fpfep.mmp", rom="fpfep.dll"),
    # FP_Symbian's applications (2026-11-30, docs/work-plan.md task 1): the clock, and fptime, which sets the time the computer wrote into the ROM (bootui.txt's first line). Our calculator (fpcalc) was removed on 2026-12-06: S60's (calcsoft) in its place
    # the text editor (docs/work-plan.md task 9, 2026-11-30), around CEikEdwin, in place of DEdit; "Notepad" in the menu
    "fpedit": dict(mmp="fpsym.apps/fpedit/fpedit.mmp", rom="fpedit.exe"),
    # Quickoffice's libraries (docs/work-plan.md task 14, 2026-11-30): it imports 16 that this build had not. With
    # source here, built: zip archives (docx, xlsx), the grid control (Quicksheet), the file logger, URI parsing,
    # the XML framework. Without (or not building yet: edbms), stubs further down
    "ezip": dict(mmp=f"{OSSRV}/compressionlibs/ziplib/group/ezip.mmp"),
    "grid": dict(mmp=f"{CUI}/commonuisupport/grid/group/GRID.MMP"),
    "flogger": dict(mmp=f"{PDATA}/loggingservices/filelogger/group/FLOGGER.MMP"),
    "inetprotutil": dict(mmp=f"{OSSRV}/genericservices/httputils/group/InetProtUtil.mmp"),
    "xmlframework": dict(mmp="oss.FCL.sf.os.xmlsrv/xml/xmlfw/group/xmlframework.mmp"),
    # DBMS (Quickoffice's licence server keeps its data in a DBMS database); D32DBAS.INL's _FOFF with a run-time
    # index, which modern GCC refuses as a constant: foff_dynamic, as for eikcore
    "edbms": dict(mmp=f"{PDATA}/persistentstorage/dbms/bmake/EDBMS.MMP", foff_dynamic=True),
    # the document handler, plainly (apps/commonuisubst/commonui_fpsym.cpp): the file manager makes one at its start
    "commonui": {"mmp": "fpsym.apps/commonuisubst/commonui.mmp", "rom": "commonui.dll",
                 "def": "fpsym.apps/commonuisubst/COMMONUIU.DEF"},
    # a phone with no network to connect to (apps/netsubst, 2026-11-30): Quickoffice's registration connects to the
    # socket server (fpnonet.exe here) and starts a connection, which fails, and it goes on
    "esock": {"mmp": "fpsym.apps/netsubst/esock.mmp", "rom": "esock.dll", "def": "fpsym.apps/netsubst/ESOCKU.DEF"},
    "commdb": {"mmp": "fpsym.apps/netsubst/commdb.mmp", "rom": "commdb.dll", "def": "fpsym.apps/netsubst/COMMDBU.DEF"},
    "fpnonet": dict(mmp="fpsym.apps/netsubst/fpnonet.mmp", rom="fpnonet.exe"),     # the socket server stand-in
    # the comms framework cannot be started (apps/netsubst/c32root_fpsym.cpp): ETel's client asks, and fails as on a
    # phone without telephony (Quickoffice's "Updates and upgrades", 2026-11-30); etel's LIBRARY c32root.lib is this
    "c32root": {"mmp": "fpsym.apps/netsubst/c32root.mmp", "rom": "c32root.dll", "def": "fpsym.apps/netsubst/C32ROOTU.DEF"},
    # "Memory" (2026-11-30): C: in a file on the memory card; since 2026-12-01 in the background, started by fphome
    "fpmem": dict(mmp="fpsym.apps/fpmem/fpmem.mmp", rom="fpmem.exe"),
    # Snake (docs/work-plan.md task 13, 2026-11-30)
    "fpsnake": dict(mmp="fpsym.apps/fpsnake/fpsnake.mmp", rom="fpsnake.exe"),
    "fpclock": dict(mmp="fpsym.apps/fpclock/fpclock.mmp", rom="fpclock.exe"),
    "fptime": dict(mmp="fpsym.apps/fptime/fptime.mmp", rom="fptime.exe"),
    # the .sis installer, without the signature check (docs/work-plan.md task 2); Files (apps/fpexplorer) runs it on a .sis
    "fpinstall": dict(mmp="fpsym.apps/fpinstall/fpinstall.mmp", rom="fpinstall.exe"),
    # what installed S60 applications link (task 2: SymbiMaze, the first package that installs and opens): the sensor
    # framework's client libraries, the release's own (devicesrv); without the sensor server, finding a channel leaves
    # and an application goes on without the sensor. A vibra client with no vibra (apps/platsubst)
    "sensrvutil": dict(mmp=f"{DSRV}/sensorservices/sensorserver/group/sensrvutil.mmp", rom="sensrvutil.dll"),
    "sensrvclient": dict(mmp=f"{DSRV}/sensorservices/sensorserver/group/sensrvclient.mmp", rom="sensrvclient.dll"),
    "hwrmvibraclient": {"mmp": "fpsym.apps/platsubst/hwrmvibraclient.mmp", "rom": "hwrmvibraclient.dll",
                        "def": f"{DSRV}/resourcemgmt/hwresourcesmgr/vibra/eabi/HWRMVibraClientU.DEF"},
    # tactile icons without the haptics stack (docs/ui-roadmap.md step 1.5, 2026-12-04): Avkon plays one in every PIN
    # code query, unguarded, and the link stub would panic the application (apps/platsubst/tacticon_fpsym.cpp)
    "tacticon": {"mmp": "fpsym.apps/platsubst/tacticon.mmp", "rom": "tacticon.dll",
                 "def": "oss.FCL.sf.mw.hapticsservices/tacticonserver/client/eabi/tacticonu.def"},
    # the remote control client (headset keys), in place of components_neo.py's link stubs: a selector and a core API
    # target without the RemCon server, which this build does not have (apps/platsubst/remcon*_fpsym.cpp)
    "remconinterfacebase": {"mmp": "fpsym.apps/platsubst/remconinterfacebase.mmp", "rom": "remconinterfacebase.dll",
        "def": f"{DSRV}/accessoryservices/remotecontrolfw/client/intermediate/eabi/remconinterfacebaseU.DEF"},
    "remconcoreapi": {"mmp": "fpsym.apps/platsubst/remconcoreapi.mmp", "rom": "remconcoreapi.dll",
        "def": f"{DSRV}/accessoryservices/remotecontrolfw/client/coreapi/eabi/remconcoreapiU.DEF"},
    "drmhelper": {"mmp": "fpsym.apps/platsubst/drmhelper.mmp", "rom": "drmhelper.dll",
                  "def": "oss.FCL.sf.mw.drm/omadrm/drmhelper/EABI/DRMHelperU.DEF"},
    # the touch feedback client: every Avkon app's CAknAppUiBase::BaseConstructL calls CTouchFeedbackAdaptation::NewL()
    # unguarded (a link stub would panic). With KFeatureIdTactileFeedback off (mkfeatures.py) it creates no client,
    # so its tactilefeedbackresolver.lib stays unused (read before the build, 2026-11-29)
    "touchfeedback": dict(mmp="oss.FCL.sf.mw.hapticsservices/tactilefeedback/tactilefeedbackclient/group/touchfeedback.mmp"),
    # FP_Symbian's start-up program: the window server starts it (shims/wsini_s60.ini) in place of ESHELL; it defines
    # the system properties the S60 servers expect (apps/fpsymstarter/fpsymstarter.cpp says why), then starts ESHELL
    "fpsymstarter": dict(mmp="fpsym.apps/fpsymstarter/fpsymstarter.mmp", rom="fpsymstarter.exe"),
    # --- docs/ui-startup-map.md, part A: real components from the packages (2026-11-29) ---
    # 1. the clock animation DLL: CEikonEnv::InitInfoMsgL -> CEikMsgWin::ConstructL -> ClockDllL loads it in the window
    #    server; without it every Uikon environment (akncapserver, eiksrvs, apps) exits -1 at its last step
    "clocka": dict(mmp=f"{CUI}/lafagnosticuifoundation/clockanim/group/CLOCKA.MMP", rom="clocka.dll"),
    # 2. Avkon's Uikon library plug-in: app UI factory, CBA factory, status pane resource, alert window, Avkon's
    #    resource files (needs eikcdlg, registered above as the full DLL)
    "akninit": dict(mmp=f"{CUI}/uifw/AvKon/initsrc/akninit.mmp", rom="akninit.dll"),
    # 3-5. the skin server's platform libraries (version, drive info, disk notifications)
    "platformver": dict(mmp=f"{DSRV}/commonservices/PlatformEnv/platformver/group/platformver.mmp"),
    "platformenv": dict(mmp=f"{DSRV}/commonservices/PlatformEnv/group/PlatformEnv.mmp"),
    "disknotifyhandler": dict(mmp=f"{DSRV}/commonservices/PlatformEnv/disknotifyhandler/group/disknotifyhandler.mmp"),
    # 6. the bitmap animation DLL (window server side): akncapserver's fast swap long-tap animation loads it
    "bmpansrv": dict(mmp=f"{CUI}/lafagnosticuifoundation/bmpanimation/group/BmpAnSrv.mmp", rom="bmpansrv.dll"),
    # 7. the list loader: every list box and grid, akncapserver's fast swap grid among them
    "aknlistloadertfx": dict(mmp=f"{CUI}/uifw/AvKon/AknListLoaderTfx/group/aknlistloadertfx.mmp"),
    # 8. the transition utilities: CEikSgcServer::SetLayoutL on the first client with a status pane
    "akntransitionutils": dict(mmp=f"{CUI}/uifw/AvKon/AknTransitionUtils/group/akntransitionutils.mmp"),
    # the system state service the view server registers with (its CVwsStartupAware panics the critical eiksrvs
    # thread without it): the domain server's policies for hierarchy 1 (power, loaded when the server starts) and
    # hierarchy 2 (system state, added by fpsymstarter); domainsrv.exe and domaincli.dll are built already
    "domainpolicy": {"mmp": "oss.FCL.sf.os.kernelhwsrv/userlibandfileserver/domainmgr/group/domainpolicy.mmp",
                     "def": "oss.FCL.sf.os.kernelhwsrv/userlibandfileserver/domainmgr/eabi/domainpolicyu.def"},
    "domainpolicy2": {"mmp": f"{DSRV}/sysstatemgmt/systemstatemgr/dompolicy/group/domainpolicy2.mmp",
                      "def": "oss.FCL.sf.os.kernelhwsrv/userlibandfileserver/domainmgr/eabi/domainpolicy_v2u.def"},
    # --- our test programs (build/layers/ui/apps): none in the ROM. hellocone (layer 1) is out since 2026-12-01 ---
    # (helloavkon, the first Avkon test application, is out of the firmware since 2026-11-30: the user's request;
    # its probes are the comments above, its source in git history)
    # --- native_apps: extra applications (native_apps/extra_apps, 2026-11-30). In the ROM only these, the user's
    # list for v0.2 (2026-12-01): SysInfo, PDF; the others stay out of the ROM. Files (fpexplorer) is out since
    # 2026-12-07: S60's File manager is the file manager (the user) ---
    # the image decoders (ICL plug-ins): an SVG icon may carry a PNG or JPEG picture (SymbiMaze's does, an
    # <image> element; svgengine decodes it through imageconversion), 2026-12-02
    "pngcodec": dict(mmp="oss.FCL.sf.os.mmimaging/imaging/imagingplugins/group/PNGCodec.mmp",
                  flags=["-idirafter", "toolchain/shims_ui/inc"]),  # shims/inc/<uid>_extra.rsg: the upper-case name
    # JPEG: the codec makes its decoder as CJPEGImageFrameDecoder (jpegimageframeplugin, over jpegexifplugin), and
    # reads a photo's EXIF block with CExifDecoder (the static library exiflibstatic, compiled in here: the emitter
    # links no static libraries). Without them every JPEG ended in a link stub (the Gallery, 2026-12-03)
    "jpegcodec": dict(mmp="oss.FCL.sf.os.mmimaging/imaging/imagingplugins/group/JPEGCodec.mmp",
                  # and exiflibstatic's own MACRO (ExifLibStatic.mmp)
                  flags=["-idirafter", "toolchain/shims_ui/inc", "-DSYMBIAN_ICL_EXIF_CONSEC_INVALID_TAGS=7"],
                  extra=["src/oss.FCL.sf.os.mmimaging/imaging/imagingplugins/codecs/JPEGCodec/Exif/" + _f for _f in (
                      "exiftransformdataaccessorimpl.cpp", "ExifEditUtility.cpp", "ExifThumbnailGenerator.cpp",
                      "ExifTagHelper.cpp", "ExifJpegTransform.cpp", "ExifJpegTransformExtension.cpp",
                      "exifreaderwriter.cpp", "ifdgeneral.cpp", "ifdgeneralentry.cpp", "ExifEncoder.cpp",
                      "exifdecoder.cpp", "exiftransform.cpp")]),
    "jpegexifplugin": dict(mmp="oss.FCL.sf.os.mmimaging/imaging/imagingfws/group/JPEGExifPlugin.mmp"),
    "jpegimageframeplugin": dict(mmp="oss.FCL.sf.os.mmimaging/imaging/imagingfws/group/JPEGImageFramePlugin.mmp"),
    # the installed MIDlets as applications of their own (apparc's non-native applications): the menu's Applications
    # folder has each one, and fpmidlet starts it (2026-12-03; the user: no separate Java application)
    "fpmidlet": dict(mmp="fpsym.apps/fpmidlet/fpmidlet.mmp", rom="fpmidlet.exe"),
    "fpsysinfo": dict(mmp="fpsym.apps/fpsysinfo/fpsysinfo.mmp", rom="fpsysinfo.exe"),
    # the gallery: pictures (ICL) and the home screen's wallpaper (2026-12-03)
    "fpgallery": dict(mmp="fpsym.apps/fpgallery/fpgallery.mmp", rom="fpgallery.exe"),
    # --- roadmap task 1.4 (2026-12-04): a plain Avkon application as a test of the chrome and the global notes;
    #     hidden from the menu, started from eshell ---
    "fpavtest": dict(mmp="fpsym.apps/fpavtest/fpavtest.mmp", rom="fpavtest.exe"),
    # --- roadmap step 4 (2026-12-05): S60's Settings application (GS, mw.gsprofilesrv), its core only: the framework,
    #     the list, the application and the General, Personalisation, Applications and Admin folders, and About
    #     (app.utils, RCL_3). None of them links a library this build lacks (docs/s60-ui/stage4-scan.md); a plug-in's
    #     missing icon file is trapped by the framework (GSParentContainer.cpp), which shows a default icon ---
    "gsecomplugin": dict(mmp=_GS + "GSFramework/GSEcomPlugin.mmp"),
    "gsframework": dict(mmp=_GS + "GSFramework/GSFramework.mmp"),
    "gslistbox": dict(mmp=_GS + "GSListBox/GSListBox.mmp"),
    "gsapp": dict(mmp=_GS + "GSApplication/GSApplication.mmp", rom="gsapp.exe"),
    "gsgenplugin": dict(mmp=_GS + "GSGenPlugin/GSGenPlugin.mmp"),
    "gsadminplugin": dict(mmp=_GS + "GSAdminPlugin/GSAdminPlugin.mmp"),
    # Personal, Application settings and Device management are out (2026-12-07, the user): Personal held only a second
    # Language, Device management nothing since About went to the main screen, Application settings nothing that works
    # About: its application builds the texts (about_oss_*.rsc) that its Settings plug-in reads from Z:
    "about": dict(mmp=_ABOUT + "group/about.mmp", rom="about.exe", rtti=True),
    "aboutgsplugin": dict(mmp=_ABOUT + "aboutgsplugin/group/aboutgsplugin.mmp"),
    # Language (mw.inputmethods, 2026-12-06): display and writing language, in the Personal and Device folders. Its
    # starter client is ours (apps/platsubst/starterclient_fpsym.cpp: no S60 starter, no restart after a change)
    # aknfep.rsg, which the language plug-in includes (apps/uirsc/aknfeprsc.mmp says why)
    "rsc_aknfep": dict(mmp="fpsym.apps/uirsc/aknfeprsc.mmp", rsc_only=True),
    "gslangplugin": dict(mmp=f"{INP}/textinput/GSLangPlugin/GSLangPlugin.mmp"),
    # our own Settings plug-ins (apps/fpgsplugin): Date and time, in Device (2026-12-06)
    "fpgsplugin": dict(mmp="fpsym.apps/fpgsplugin/fpgsplugin.mmp"),
    # --- S60 applications (2026-12-06, the user's list): Calculator (RCL_3 app.utils), Screen grabber and Perfmon
    # (the N8's open-source release: build/sources-rcl3.lock, n8.app.rndtools). Their icon files and id headers:
    # s60apps.py. commondialogs (Avkon's memory and file selection, classicui): Screen grabber's settings;
    # aknmemorycardui is a stub under it (directorylocalizer is real since File manager, 2026-12-07). The DBMS server and Notepad's database policy
    # (apply.sh) are for S60's Notepad, below
    "edbsrv": dict(mmp=f"{PDATA}/persistentstorage/dbms/bmake/EDBSRV.MMP", rom="edbsrv.exe"),
    # its cstack.h: shims/inc (mw.netprotocols' CStack.h and .inl, from the N8 release, EPL)
    "commondialogs": dict(mmp=f"{CUI}/commonuis/CommonDialogs/group/CommonDialogs.mmp",
                          flags=["-idirafter", "toolchain/shims_ui/inc"]),
    # Calculator: its view's AIW help menu attach never returned (patches_fpsym/oss.FCL.sf.app.utils.patch, which also
    # sizes its operator buttons as the S60 3rd edition one had them); its paper and display frames are in our skin
    "calcsoft": dict(mmp="oss.FCL.sf.app.utils/extras/calcsoft/group/Calcsoft.mmp", rom="calcsoft.exe"),
    # S60's Notepad (2026-12-07): its Send menu and its item finder go to our stand-ins (apps/sendsubst,
    # apps/commonuisubst: no service, nothing found); the N8 headers it includes (SendUI, msvstd, the item finder's
    # observer) in shims/inc; FindItemmenu.rsg from CommonUi's resource (rsc_finditemmenu)
    # Hebrew (2026-12-07, stage 8): the language, Israel's region and the collation (the 3-DLL locale, beside the
    # English ones in Phorepoc's components.py); fpsymstarter loads them at start-up when Device language is Hebrew
    "elocl_language_he": dict(mmp=f"{UIR}/locales/loce32/language/group/elocl_language_he.mmp", rom="elocl_lan.057"),
    "elocl_region_il": dict(mmp=f"{UIR}/locales/loce32/region/group/elocl_region_il.mmp", rom="elocl_reg.376",
                            flags=["-finput-charset=ISO-8859-1"]),
    "elocl_collation_he": dict(mmp=f"{UIR}/locales/loce32/collation/group/elocl_collation_he.mmp", rom="elocl_col.057"),
    "rsc_finditemmenu": dict(mmp="fpsym.apps/uirsc/finditemmenursc.mmp", rsc_only=True),
    # NpdLib.rsg before npdlib compiles (a fresh volume had none: its own build writes it after the sources)
    "rsc_npdlib": dict(mmp="fpsym.apps/uirsc/npdlibrsc.mmp", rsc_only=True),
    "npdlib": dict(mmp="n8.app.organizer/organizer/notepad/notepad1/group/NpdLib.mmp",
                   flags=["-idirafter", "toolchain/shims_ui/inc"]),
    "notepad": dict(mmp="n8.app.organizer/organizer/notepad/notepad1/group/Notepad.mmp", rom="notepad.exe"),
    # Nokia's File Browser is out since 2026-12-07 (the user: S60's File manager is the file manager); its
    # patches stay in patches_fpsym/n8.app.rndtools.patch
    # S60's File manager (2026-12-07, RCL_3 app.files): the phone's memories and the card, folders, copy, move,
    # rename, delete, details and memory details. No IR receiving, no remote drives and no backup to the card: those
    # say "not supported" (patches_fpsym/oss.FCL.sf.app.files.patch; the backup engine needs the secure backup
    # server, which this build does not have). DRM files are told by their extension (.dcf, .odf). The headers it
    # needs from the N8 release in shims/inc (connect/sbtypes.h, aiwbrowserprovider.loc); its icons: s60apps.py.
    # The folder names (Images, Sounds...) from the directory localizer, the memory details from memstatepopup and
    # the memory scan server
    "directorylocalizer": dict(mmp=f"{CUI}/uiutils/Localizer/group/DirectoryLocalizer.mmp"),
    "memscanclient": dict(mmp="oss.FCL.sf.app.files/filesystemuis/memscaneng/group/memscanclient.mmp"),
    "memscanserv": dict(mmp="oss.FCL.sf.app.files/filesystemuis/memscaneng/group/memscanserv.mmp",
                        rom="memscanserv.exe"),
    "memstatepopup": dict(mmp="oss.FCL.sf.app.files/filesystemuis/memstatepopup/group/MemStatePopup.mmp",
                          flags=["-idirafter", "src/oss.FCL.sf.app.files/files_plat/memory_scan_popup_ui_api/inc"]),
    "gflm": dict(mmp="oss.FCL.sf.app.files/filemanager/group/GFLM.mmp"),
    "filemanagerengine": dict(mmp="oss.FCL.sf.app.files/filemanager/group/FileManagerEngine.mmp",
                              flags=["-idirafter", "toolchain/shims_ui/inc"]),
    "filemanagerview": dict(mmp="oss.FCL.sf.app.files/filemanager/group/FileManagerView.mmp",
                            flags=["-idirafter", "toolchain/shims_ui/inc", "-idirafter",
                                   "src/oss.FCL.sf.app.files/files_plat/memory_scan_popup_ui_api/inc"]),
    "filemanager": dict(mmp="oss.FCL.sf.app.files/filemanager/group/FileManager.mmp", rom="filemanager.exe",
                        flags=["-idirafter", "toolchain/shims_ui/inc", "-idirafter",
                               "src/oss.FCL.sf.app.files/files_plat/memory_scan_popup_ui_api/inc"]),
    # Nokia's Screen grabber (a capture key, PNG to C:) and Perfmon (CPU and memory over the screen), from the same
    # package (the user's list, 2026-12-06)
    # Screen grabber: its model's sound (no sound here) left before its environment was set, and the clean-up then
    # crashed (KERN-EXEC 3); patches_fpsym/n8.app.rndtools.patch
    "screengrabber": dict(mmp="n8.app.rndtools/rndtools/screengrabber/group/screengrabber.mmp", rom="screengrabber.exe"),
    # Perfmon: its CPU sampling thread is a loop that never waits (no CPU time in this kernel: "NOPs sampling"); at
    # Nokia's EPriorityLess of a foreground process it starved the system, at the lowest priority it only takes the
    # idle time (patches_fpsym/n8.app.rndtools.patch). On the emulator the loop also starves QEMU's monitor, which
    # sends our test keys: after Perfmon opens there, no key arrives (2026-12-06). The phone has no such monitor
    "perfmon": dict(mmp="n8.app.rndtools/rndtools/perfmon/group/perfmon.mmp", rom="perfmon.exe"),
    "starterclient": {"mmp": "fpsym.apps/platsubst/starterclient.mmp", "rom": "starterclient.dll",
                      "def": f"{DSRV}/sysstatemgmt/systemstatereferenceplugins/clayer/eabi/starterclientu.def"},
    "fppdf": dict(mmp="fpsym.apps/fppdf/fppdf.mmp", rom="fppdf.exe"),
    # --- FP_Symbian's Word editor (fpword, 2026-12-01): rich text with .docx; "Documents" in the menu ---
    "fpword": dict(mmp="fpsym.apps/fpword/fpword.mmp", rom="fpword.exe"),
    # --- the FreeType TrueType rasterizer (2026-12-02, Hebrew: docs/ui-roadmap.md step 7): fbserv's ECOM plug-in, for
    # DejaVu Sans in Z:\resource\fonts (apply.sh), which has the Hebrew letters CEUROPE.GDR lacks. It was out since
    # 2026-11-26 for an EUSRNIMP in fbserv when it found a .ttf; P.I.P.S.' libc, built since, may have been the stub ---
    # 2026-12-03: back. Out on 2026-12-02 for an EUSRNIMP in fbserv at boot: estlib's setjmp/longjmp were written
    # for RVCT, and GCC put a call to abort (estlib's one link stub) after longjmp's return; naked now
    # (patches_fpsym/oss.FCL.sf.os.ossrv.patch, LSIGNAL/JMP_MARM.CPP). FreeType's validator and rasterizer use them
    "freetype": dict(mmp=f"{TXT}/fontservices/freetypefontrasteriser/group/FREETYPE.MMP", c_sources=True),
    # --- S60's Calendar (2026-12-08, the user: "the S60 calendar, if it is in the source"; the N8 release's
    # app/organizer, added to /rcl3/n8.app.organizer). Its services first: the alarm server, versit and the Calendar
    # (agenda) server, then the application. The time zone server is not built (it needs the SQL server): its client
    # answers by itself, one zone at the system's UTC offset (patches_fpsym/oss.FCL.sf.mw.appsupport.patch), and the
    # alarm server runs without the RTC adaptation (the same patch). The regional (lunar, Thai) and home screen
    # plug-ins are left out. Still link stubs: landmarks and maps (an entry's location), the media fetch (attachments),
    # the media file list (choosing an alarm tone) and the touch gestures (guarded, PenEnabled) ---
    "backuprestorenotification": dict(mmp="oss.FCL.sf.mw.appsupport/commonappservices/backuprestorenotification/group/BackupRestoreNotification.mmp"),
    "ssmadaptationcli": dict(mmp="oss.FCL.sf.os.devicesrv/sysstatemgmt/systemstatemgr/sus/group/ssmadaptationcli.mmp"),
    "alarmshared": dict(mmp="oss.FCL.sf.mw.appsupport/commonappservices/alarmserver/Group/AlarmShared.mmp"),
    "alarmclient": dict(mmp="oss.FCL.sf.mw.appsupport/commonappservices/alarmserver/Group/AlarmClient.mmp"),
    "alarmserver": dict(mmp="oss.FCL.sf.mw.appsupport/commonappservices/alarmserver/Group/AlarmServer.mmp", rom="alarmserver.exe"),
    "conarc": dict(mmp="oss.FCL.sf.mw.appsupport/filehandling/fileconverterfw/group/CONARC.MMP"),
    "versit": dict(mmp="n8.app.organizer/organizer/pimappsupport/vcardandvcal/group/VERSIT.MMP"),
    "vcal": dict(mmp="n8.app.organizer/organizer/pimappsupport/vcardandvcal/group/VCal.MMP"),
    "agnmodel": dict(mmp="n8.app.organizer/organizer/pimappservices/calendar/group/agnmodel.mmp"),
    "calinterimapi": dict(mmp="n8.app.organizer/organizer/pimappservices/calendar/group/calinterimapi.mmp"),
    "agsvexe": dict(mmp="n8.app.organizer/organizer/pimappservices/calendar/group/agsvexe.mmp", rom="agsvexe.exe"),
    "agnversit": dict(mmp="n8.app.organizer/organizer/pimappservices/calendarvcalplugin/group/agnversit.mmp"),
    "missedalarmstore": dict(mmp="n8.app.organizer/organizer/alarmengines/missedalarmstore/group/missedalarmstore.mmp"),
    "versit2": dict(mmp="n8.app.organizer/organizer/calendarengines/versit2/group/Versit2.mmp"),
    "agnversit2": dict(mmp="n8.app.organizer/organizer/calendarengines/agnversit2/group/AgnVersit2.mmp"),
    "caleninterimutils2": dict(mmp="n8.app.organizer/organizer/calendarengines/caleninterimutils/group/CalenInterimUtils2.mmp"),
    "calenimp": dict(mmp="n8.app.organizer/organizer/calendarengines/calenimp/group/CalenImp.mmp"),
    "calenlauncher": dict(mmp="n8.app.organizer/organizer/calendarengines/calenlauncher/group/CalenLauncher.mmp"),
    "calencommonutils": dict(mmp="n8.app.organizer/organizer/calendarui/commonutils/group/commonutils.mmp"),
    "calenglobaldata": dict(mmp="n8.app.organizer/organizer/calendarui/globaldata/group/CalenGlobalData.mmp"),
    "calencustomisationmanager": dict(mmp="n8.app.organizer/organizer/calendarui/customisationmanager/group/calencustomisationmanager.mmp"),
    "calensettingsui": dict(mmp="n8.app.organizer/organizer/calendarui/settings/settingsui/group/calensettingsui.mmp"),
    "calenviews": dict(mmp="n8.app.organizer/organizer/calendarui/views/group/calenviews.mmp"),
    "calendefaulteditors": dict(mmp="n8.app.organizer/organizer/calendarui/editors/group/CalenDefaultEditors.mmp"),
    "multicaluidialog": dict(mmp="n8.app.organizer/organizer/calendarui/multicaluidialog/group/multicaluidialog.mmp"),
    "calencontroller": dict(mmp="n8.app.organizer/organizer/calendarui/controller/group/calencontroller.mmp"),
    "calensvrclient": dict(mmp="n8.app.organizer/organizer/calendarui/server/CalenSvrClient/group/CalenSvrClient.mmp"),
    "calensvr": dict(mmp="n8.app.organizer/organizer/calendarui/server/CalenSvr/group/CalenSvr.mmp", rom="calensvr.exe"),
    "calendar": dict(mmp="n8.app.organizer/organizer/calendarui/application/group/Calendar.mmp", rom="calendar.exe"),
    # the alarm on the screen (2026-12-08): eiksrv's alarm alert server makes CEikAlarmControl (eikalert, a link stub
    # until now: an alarm that came due would have panicked eiksrv), which loads AlmAlert.dll, which asks AknCapServer
    # for its alarm service (aknalarmservice.dll, loaded by name). Without the profiles engine and RemCon
    # (patches_fpsym/n8.app.organizer.patch, alarmutils.cpp)
    "eikalert": dict(mmp=f"{CUI}/uifw/EikStd/alertsrc/Eikalert.mmp", rom="eikalert.dll"),
    "almalert": dict(mmp="n8.app.organizer/organizer/alarmui/group/AlmAlert.mmp", rom="almalert.dll"),
    "aknalarmservice": dict(mmp="n8.app.organizer/organizer/alarmui/group/AknAlarmService.mmp", rom="aknalarmservice.dll"),
    # --- resources only (rsc_only: the resources step compiles them, the components step skips them) ---
    # errorres.rsg / \resource\errors\errorres.rsc: the error texts eikcore's eikerror.cpp includes
    "rsc_errorres": dict(mmp=f"{OSSRV}/genericservices/s60compatibilityheaders/commonengineresources/group/"
                             "commonengineresources.mmp", rsc_only=True),
}

# --- global notes (docs/ui-roadmap.md, step 2.1, 2026-12-02): AknCapServer loads its notifier library by name
# (CAknCapServer: AppendNotifierLibNameL) and, without it, every global note, query and soft note failed
# ("a global note was not shown", fpinstall). aknoldstylenotif is that library; aknnfysrv the notifier app server
# its plug-ins run in. After Phorepoc's registry (docs/s60-ui/phorepoc-diff.md); ours are the 2010 tree's
COMPONENTS.update({
    "aknoldstylenotif": dict(mmp=f"{CUI}/uifw/AknGlobalUI/OldStyleNotif/group/AknOldStyleNotif.mmp"),
    "aknnfysrv": dict(mmp=f"{CUI}/uifw/AknGlobalUI/AknNfySrv/group/AknNfySrv.mmp", rom="aknnfysrv.exe"),
    # the keylock notifier creates the keylock policy at load (a link stub was a panic in AknCapServer); the real
    # one finds no configuration (its repository is trapped) and the notifier drops it
    "keylockpolicyapi": dict(mmp="oss.FCL.sf.mw.securitysrv/securitydialogs/keylockpolicyapi/group/keylockpolicyapi.mmp"),
})
# (and Avkon's emergency call detector, which those notifiers create too, gets no phone client: patches_fpsym)

# --- SVG icons (docs/ui-roadmap.md, step 1.2, 2026-12-02): AknIcon's SVG handler renders with the SVG-T engine
# (mw.svgt svgengine) on its software renderer (ESVGRendererSW: VGRenderer -> SWVG), which draws with OpenVG: the
# Khronos reference implementation (os.graphics sfopenvg, on P.I.P.S.' libc and libm) behind the libOpenVG/libEGL/
# libVGI facades. After Phorepoc's registry (docs/s60-ui/phorepoc-diff.md); the reference implementation is built
# without C++ exceptions (try/catch/throw as macros: allocation failures leave), with its own <new> (shims/
# sfopenvg_inc: the STLport ones are kept out by their guards), and fixed in patches_fpsym (riEGLOS.cpp: the pixel
# formats; "/" in the mmps' and vgi.cpp's includes). imut's base64 decoder: shims/inc/imcvcodc.h
_SFVG = "oss.FCL.sf.os.graphics/openvg/openvgrefimplementation/sfopenvg/group/"
COMPONENTS.update({
    "libvgi": dict(mmp=_SFVG + "vgi.mmp", defs=["__declspec(x)=", "__SOFTFP="]),
    "sflibopenvgrefimpl": dict(mmp=_SFVG + "sfopenvg.mmp", libs=["estlib.lib", "centralrepository.lib"], allow_wsd=True,
        defs=["try=if(1)", "catch(x)=else if(0)", "throw=for(User::Leave(-4);;)", "__declspec(x)=", "__SOFTFP=",
              "_STLP_NEW_HEADER", "_SYMCPP_NEW_H_", "_STLP_NEW_H_HEADER"],
        flags=["-iquote", "src/oss.FCL.sf.os.graphics/openvg/openvgrefimplementation/sfopenvg/sfopenvg",
               "-Itoolchain/shims_ui/sfopenvg_inc", "-Iepoc32/include/libc",
               "-include", "toolchain/shims_ui/sfopenvg_inc/new"]),
    "libopenvg_sw": dict(mmp=_SFVG + "openvg.mmp", defs=["__declspec(x)="],
        **{"def": "oss.FCL.sf.os.graphics/openvg/openvginterface/eabi/libopenvg11u.def"}),
    "libopenvgu_sw": dict(mmp=_SFVG + "openvgu.mmp", defs=["__declspec(x)="],
        **{"def": "oss.FCL.sf.os.graphics/openvg/openvginterface/eabi/libopenvgu11u.def"}),
    "libegl_sw": dict(mmp=_SFVG + "egl.mmp", defs=["__declspec(x)="],
        **{"def": "oss.FCL.sf.os.graphics/egl/eglinterface/eabi/libegl13U.def"}),
    "vgrenderer": dict(mmp="oss.FCL.sf.mw.svgt/svgtopt/VGRenderer/group/VGRenderer.mmp"),
    "swvg": dict(mmp="oss.FCL.sf.mw.svgt/svgtopt/VGRenderer/SWVG/group/SWVG.mmp",
        defs=["__int64=long long", "__declspec(x)="]),
    "svgengine": dict(mmp="oss.FCL.sf.mw.svgt/svgtopt/SVG/SVGEngine/group/SVGEngine.mmp", c_sources=True,
        defs=["__int64=long long", "__declspec(x)="]),
})

# --- the Symbian^3 menu (docs/ui-roadmap.md, step 3.0, 2026-12-02): the matrix menu and the hierarchy navigator
# (app.homescreen/menufw), the Menu Content Service (mw.homescreensrv/menucontentsrv) and its LIW provider, LIW itself
# (mw.serviceapifw), and under them libxml2 on P.I.P.S.' libc. The packages are RCL_3 (build/sources-rcl3.lock); how
# each is built follows Phorepoc/core's registry/components.py (docs/s60-ui/phorepoc-diff.md). Not registered here,
# so link stubs: svgengine, mediaclientimage, sisregistryclient, swinstcli, javaregistryclient, widgetregistryclient,
# drm*, commondialogs, favouritesengine (the folder plugin's and the uninstall paths)
_OENV = f"{OSSRV}/genericopenlibs/openenvcore/"
_HS = "oss.FCL.sf.app.homescreen/menufw/"
_HSS = "oss.FCL.sf.mw.homescreensrv/"
_LIW = "oss.FCL.sf.mw.serviceapifw/"
# g++ deletes `&aParam != NULL` checks without it (hnliwutils, Phorepoc's note)
_KEEPNULL = "-fno-delete-null-pointer-checks"
# S^3 code includes the XML Engine DOM headers flat (<xmlengdom.h>); the 2010 xmlsrv exports them under xml/dom/
_XDOM = dict(flags=["-Iepoc32/include/xml/dom", _KEEPNULL], defs=["__SOFTFP=", "__declspec(x)="])
COMPONENTS.update({
    # P.I.P.S. (Open C): libc's stdarg_e.h gets the EABI va_list (patches_fpsym/oss.FCL.sf.os.ossrv.patch); backend's
    # usocket.cpp includes bt_sock.h, which shims/inc stands in for (no Bluetooth in this build)
    "backend": dict(mmp=_OENV + "backend/group/backend.mmp", c_sources=True, allow_wsd=True, defs=["__SOFTFP="]),
    "libc": dict(mmp=_OENV + "libc/group/libc.mmp", c_sources=True, allow_wsd=True, defs=["__SOFTFP="],
                 # a C library must not become calls to itself (memset's loop -> memset, calloc -> calloc)
                 flags=["-fno-tree-loop-distribute-patterns", "-fno-builtin"]),
    "xmlengine": dict(mmp="oss.FCL.sf.os.xmlsrv/xml/libxml2libs/group/xmlengine.mmp", allow_wsd=True, c_sources=True,
                      defs=["__SOFTFP=", "__declspec(x)="]),
    "xmlengineutils": dict(mmp="oss.FCL.sf.os.xmlsrv/xml/libxml2libs/group/xmlengineutils.mmp",
                           defs=["__SOFTFP=", "__declspec(x)="]),
    "xmlenginedom": dict(mmp="oss.FCL.sf.os.xmlsrv/xml/xmldomandxpath/group/xmlenginedom.mmp",
                         defs=["__SOFTFP=", "__declspec(x)="]),
    # LIW (the service API framework): hnengine reaches MCS only through it; liwresolver is its ECOM resolver
    "liwservicehandler": dict(mmp=_LIW + "languageinterworkingfw/servicehandler/group/servicehandler.mmp",
                              flags=[_KEEPNULL]),
    "liwresolver": dict(mmp=_LIW + "languageinterworkingfw/servicehandler/group/liwresolver.mmp", flags=[_KEEPNULL]),
    "rtsecmgrclient": dict(mmp=_LIW + "rtsecuritymanager/rtsecuritymanagerclient/group/rtsecmgrclient.mmp",
                           flags=[_KEEPNULL]),
    "rtsecmgrutil": dict(mmp=_LIW + "rtsecuritymanager/rtsecuritymanagerutil/group/RTSecMgrUtil.mmp", flags=[_KEEPNULL]),
    # xcfw (the menu content's XML) reads it with the legacy mini-DOM parser
    "xmldom": dict(mmp="oss.FCL.sf.os.xmlsrv/xml/legacyminidomparser/XMLDom/GROUP/XMLDOM.mmp"),
    # (its STRINGTABLE, which our emitter does not compile: shims/inc/xmlentityreferences.h and this table)
    "xmlparser": dict(mmp="oss.FCL.sf.os.xmlsrv/xml/legacyminidomparser/XMLParser/GROUP/xmlparser.mmp",
                      extra=["src/fpsym.apps/menusubst/xmlentityreferences.cpp"]),
    "xcfw": dict(mmp=_HSS + "xcfw/group/xcfw.mmp", flags=[_KEEPNULL]),
    # the Menu Content Service: client, engine, server (RMenu starts it by its TARGET name), utilities, handler
    "mcsmenuutils": dict(mmp=_HSS + "menucontentsrv/group/mcsmenuutils.mmp", flags=[_KEEPNULL]),
    "mcsmenu": dict(mmp=_HSS + "menucontentsrv/group/mcsmenu.mmp", flags=[_KEEPNULL]),
    "mcsmenueng": dict(mmp=_HSS + "menucontentsrv/group/mcsmenueng.mmp", flags=[_KEEPNULL]),
    "mcsmenusrv": dict(mmp=_HSS + "menucontentsrv/group/mcsmenusrv.mmp", flags=[_KEEPNULL], rom="mcsmenuserver.exe"),
    # the menu's Uninstall: fpinstall in place of the S60 installer and the SIS registry, which this build has not
    # (apps/menusubst/menuuninstalloperation_fpsym.cpp, 2026-12-02)
    "mcsmenuhandler": dict(mmp=_HSS + "menucontentsrv/group/mcsmenuhandler.mmp",
                           flags=[_KEEPNULL, "-include", "toolchain/shims_ui/inc/fpsym_schemehandler.h"],
                           drop=["menuuninstalloperation.cpp"],
                           extra=["src/fpsym.apps/menusubst/menuuninstalloperation_fpsym.cpp"]),
    "mcsextendedmenu": dict(mmp=_HSS + "menucontentsrv/group/mcsextendedmenu.mmp", flags=[_KEEPNULL]),
    # no SIM toolkit: apps/menusubst/mcssathandler_null.cpp; satclient is real (2010 phonesrv), because the handler's
    # RSatSession member's constructor is imported from it
    "mcssathandler": dict(mmp=_HSS + "menucontentsrv/group/mcssathandler.mmp", flags=[_KEEPNULL],
                          drop=["mcssathandler.cpp"], extra=["src/fpsym.apps/menusubst/mcssathandler_null.cpp"]),
    "satclient": dict(mmp="oss.FCL.sf.mw.phonesrv/satengine/satserver/SatClient/group/SatClient.mmp"),
    "mcsservice": dict(mmp=_HSS + "homescreensrv_plat/sapi_menucontent/mcsservice/group/mcsservice.mmp",
                       flags=[_KEEPNULL]),
    "mcsprovider": dict(mmp=_HSS + "homescreensrv_plat/sapi_menucontent/group/mcsprovider.mmp", flags=[_KEEPNULL]),
    # the menu framework: hierarchy navigator and the matrix menu's UI
    "hnutilities": dict(mmp=_HS + "hierarchynavigator/hnutilities/group/hnutilities.mmp", **_XDOM),
    "hnmetadatamodel": dict(mmp=_HS + "hierarchynavigator/hnmetadatamodel/group/hnmetadatamodel.mmp", **_XDOM),
    "hnpresentationmodel": dict(mmp=_HS + "hierarchynavigator/hnpresentationmodel/group/hnpresentationmodel.mmp",
                                **_XDOM),
    "hnengine": dict(mmp=_HS + "hierarchynavigator/hnengine/group/hnengine.mmp", **_XDOM),
    "mmextensionmanager": dict(mmp=_HS + "menufwui/mmextensions/mmextensionmanager/group/mmextensionmanager.mmp",
                               **_XDOM),
    "mmfolderuiextensionplugin": dict(
        mmp=_HS + "menufwui/mmextensions/mmfolderuiextension/group/mmfolderuiextensionplugin.mmp", **_XDOM),
    # AknListUtils::DrawSeparator (S^3 Avkon only): shims/inc/fpsym_aknlistutils.h
    "mmwidgets": dict(mmp=_HS + "menufwui/mmwidgets/group/mmwidgets.mmp", defs=_XDOM["defs"],
                      flags=_XDOM["flags"] + ["-include", "toolchain/shims_ui/inc/fpsym_aknlistutils.h"]),
    # the 8K default stack overflows in CAknToolbar's layout during the AppUi's construction under g++ -O2 (Phorepoc)
    "matrixmenu": dict(mmp=_HS + "menufwui/matrixmenu/group/matrixmenu.mmp", rom="matrixmenu.exe", stack=0x10000,
                       **_XDOM),
    "foldersuite": dict(mmp=_HS + "menusuites/foldersuite/group/foldersuite.mmp", rsc_only=True),
})

# Every ui layer component: no USIF (shims/no_usif.h) and the ui layer's stand-in headers (shims/inc, searched last);
# apply.sh copies shims/ to toolchain/shims_ui
for _c in COMPONENTS.values():
    _c["flags"] = _c.get("flags", []) + ["-include", "toolchain/shims_ui/no_usif.h",
                                         "-idirafter", "toolchain/shims_ui/inc"]

# Quickoffice's libraries that have no source here: the emitter's stubs (the right name
# and UID3, as the import names give them; every export logs the caller and panics if called). Quickoffice's file
# manager loads with them (2026-11-30); what it calls of them shows in the log.
for _name, _uid in (("bitmaptransforms", 0x101f45ec), ("commdb", 0x10004e1c),
                    ("cryptography", 0x101fd20b), ("esock", 0x10003d3f),
                    ("http", 0x1000a441), ("libgles_cm", 0x101fcabd), ("mgfetch", 0x101f4d8f),
                    ("print", 0x10003a52), ("printserver", 0x102067b8)):
    if _name not in COMPONENTS:
        COMPONENTS[_name] = {"stub": _uid}

