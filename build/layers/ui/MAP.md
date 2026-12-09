# מפת משנה: שכבת הממשק (`build/layers/ui/`)

חלק מ-[`PROJECT_MAP.md`](../../../PROJECT_MAP.md). השכבה מוסיפה על minigui של symbian-2010 את חבילות ה-UI (‏Avkon ומה שמתחתיו), את התיקונים בהן ואת היישומים שלנו. היא רצה כ-`apply.sh`, בתוך מכולת הבנייה, אחרי קובצי הלוח.

## תיקיות

```
build/layers/ui/
├── apps/                יישומים, תחליפים ומשאבים שלנו. נכנסים לבנייה כחבילת המקור fpsym.apps
├── patches_fpsym/       התיקונים שלנו בקוד של Symbian, קובץ אחד לכל חבילה
├── patches_neosymbian/  התיקונים מ-NeoSymbian (המקורות ב-README שם), ותיקון לכלי הבנייה
├── shims/               קובצי תצורה לרום (bootui.txt, ‏wsini_s60.ini, ‏languages.txt) וכותרות חסרות (inc/)
├── menu/                תפריט ה-Matrix: ‏matrixmenudata.xml (התוכן: היישומים שלנו), ‏matrixmenudata_01/57.dtd (השמות באנגלית ובעברית), ‏fpmenuicons.py (הסמלים, NBMP)
├── i18n/                התרגום לעברית: ‏hebrew.xlsx (אנגלית ← עברית) ו-fpi18n.py, שבונה ממנו `.r57` לכל `.rsc`
├── skin/                ‏fpskin.py: הסקין עם הגרפיקה שלנו (NBMP) לפריטי S60 החשובים, מעל skin_gen.py של NeoSymbian
├── java/                ‏J2ME: בניית phoneME למחשב ול-ARM, מחלקות למשחקים (classes/), ‏MIDlet לבדיקה (test/)
└── sis/                 ‏packages.txt: חבילות SIS ישנות שנכנסות לרום (כרגע אף אחת)
```

## סקריפטים

| קובץ | תפקיד |
|---|---|
| `apply.sh` | השכבה כולה: סנכרון החבילות, שינויים בעותקי הכלים, שורות `--data` לרום, תיקונים ואבחון |
| `components_ui.py` | רישום הרכיבים של השכבה (‏mmp, ‏rom, ‏defs, ‏flags), שמתווסף ל-`emitter/components.py` |
| `components_neo.py` | הרכיבים שנלקחו מהתצורה של NeoSymbian (2026-11-29). ‏`apply.sh` מעתיק אותו ליד `components_ui.py` |
| `neopatch.py` | עותק נקי של קובץ מקור (מ-`/uisrc`, ‏`/work/src` או `/rcl3`), ועליו התיקונים משתי תיקיות ה-patches, לפי הסדר |
| `s60apps.py` | קובצי הסמלים (‏.mif) וכותרות המזהים (‏.mbg) של אפליקציות S60 מהמקור: ‏Calculator, ‏Notepad, ‏Screen grabber, ‏Perfmon, ‏File manager, לוח השנה (מ-`iconlist.txt`), ‏commondialogs (עם אריחים לסוגי הקבצים), וקישורים לכותרות `.rsg` באותיות מעורבות |
| `skin/fpavkon.py` | הסמלים של ההודעות והשאלות, ואייקוני התיקייה והפתק, ב-`avkon2.mif` (במקום העיגולים והציורים הריקים) |
| `skin/fpskin.py` | הסקין (ועם `--dark` הסקין הכהה, חבילה `e0fb008f` ב-`emitter/skin_dark`): מריץ את skin_gen עם קובץ ריק לכל פריט שאנחנו מציירים, עורך את המתאר (רקע לאזור הסטטוס ולמקשים, ופריטי סרגל ההתקדמות שלא היו בו), וכותב את ה-MIF מחדש עם הציורים |
| `i18n/fpi18n.py` | ‏`extract`: כל המחרוזות מקובצי ה-`.rsc.rpp` לאקסל, והעברית שכבר שם נשמרת. ‏`build` (ב-`rom-fpjava.sh`): מחליף מחרוזות ב-rpp ומהדר `.r57`, ומוסיף אותו ל-`.romfiles`. קובצי רישום (`*_reg`) לא מתורגמים: יש בהם שם קובץ, ותרגום שבר את Notepad. מחרוזת עם `\n` או `\t` נכנסת לטבלה (מאז 2026-12-08), ובעמודה העברית כותבים אותם כמו באנגלית |
| `menu/fpmenuicons.py` | ‏`fpmenuicons.mif`: סמלי התפריט (אריח בגרדיאנט וציור לבן), ‏ID ‏16384 + ‏2n לפי הסדר ב-ICONS |
| `mmp_watchdog.sh` | שלב הרכיבים עם watchdog, כי `build_mmp.py` נתקע לפעמים תחת Rosetta |
| `emitter_typeinfo.py` | ייצוא `_ZTI` אמיתי מספריות שנבנו בלי RTTI (בגלל קריסה ב-dynamic_cast של Quickoffice) |
| `libgcc_symbian.py` | ה-unwinder של libgcc קורא את הטיפוס של catch כמו ב-RVCT, ובלי זה כל TRAP בקוד RVCT קרס |
| `mkmbg.py` | כותרות הסמלים (‏`.mbg`) ש-mifconv היה יוצר: מרשימת סמלים, או (‏`--bldinf`) מבלוקי mifconv בקובצי `bld.inf` (ההגדרות ו-About) |
| `mktemplates.py` | מסמך Writer וגיליון Calc ריקים (‏`Z:\resource\fpsym\new.docx`, ‏`new.xlsx`), ש-File manager מעתיק ב-New file |
| `crml2txt.py` | קובצי cenrep (‏`<uid>.txt`) מהגדרות `.crml` של S60 (מ-NeoSymbian, ‏Apache-2.0), עם ערכים משלנו ב-`OVERRIDES` (למשל מדיניות נעילת המקשים, 10283322) |
| `mkfeatures.py` | קובץ המאפיינים של featmgr ברום (‏`features.dat`) |
| `mkmbg.py` | כותרות `.mbg` (מזהי אייקונים) שב-S60 יצר mifconv |
| `sis_rom.py` | פורש חבילת SIS ישנה לתוך הרום (Z:), לפי `sis/packages.txt` |
| `uidcheck.py` | בודק שה-UID בכל ייבוא של אפליקציה תואם לקובץ ברום |
| `diag_heap.py`, ‏`diag_sessions.py` | אבחון זמני (‏TEMPORARY) של ה-heap ושל הסשנים. לא מופעלים בבנייה. חמשת האחרים (עליית הממשק, מקשים, ‏FEP) הוצאו ב-2026-12-07 |
| `java/build-fpjava.sh` | בונה את fpjava (‏Java ל-ARM) על ה-volume, אחרי בנייה מלאה |
| `java/rom-fpjava.sh` | שלב הרום בלבד, עם Java ו-X-plore, ומעתיק ל-`/out` |
| `java/host-build.sh`, ‏`java/host-j3.sh` | החלק של Java שנבנה במחשב (המתכונים j1 עד j3 של Phorepoc/phejrt) |
| `java/fpsym-classes.sh`, ‏`java/phehost-patch.py`, ‏`java/cldc-patch.py` | המחלקות שלנו ל-phoneME, שישה שינויים ב-phehost (מקשים, סגירה, עדיפות, מדידת זמנים, בלי לולאת ציור, אותיות עבריות בגופנים שלו), ושינוי אחד ב-VM (‏NULL כ-va_list) |
| `java/skin-patch.py`, ‏`java/skin_rom_images.py` | הסקין של MIDlets בצבעי המערכת (‏`skin.bin`, תמונות הרקע והתמונות המקומפלות), והמקשים הרכים מוחלפים: Exit ו-Back מימין, כמו ב-S60 |
| `java/midp-hebrew.py`, ‏`java/hebrew_glyphs.py` | עברית ב-MIDlets: האותיות העבריות (מצוירות ביד, ‏9x14, ומוקטנות לכל גודל) ומחרוזת בסדר תצוגה לפני הציור (‏`gx_draw_chars`) |
| `apps/xplore/build-xplore.sh` | בונה את X-plore מהמקור ב-`/Volumes/FPSym/xplore/src`. מ-2026-12-01 לא מריצים אותו: X-plore לא ברום |

## התיקונים שלנו (`patches_fpsym/`)

| חבילה | הקבצים שמשתנים |
|---|---|
| `os.kernelhwsrv` | ‏`heap_hybrid` (שחרור כפול אחרי ReAlloc), ‏`drtaeabi.cpp`, ‏`ckernel.cpp`, ‏`xmmu.cpp` ו-`xsched.cia` (‏DACR), ‏`sf_lepoc.cpp` (טעינה מכרטיס בלי hash) |
| `mw.appsupport` | ‏`aplappregfinder.cpp` (רישום מכרטיס בלי SID checker), ‏`timezone.cpp` (בלי שרת אזורי זמן: הלקוח עונה בעצמו, אזור אחד לפי היסט השעון; מזהה האזור מתחת ל-`0x8000`, כי ביומן הסיבית העליונה מסמנת זמן צף), ‏`ASSrvAlarmQueue.cpp` (שרת ההתראות בלי שעון השכמה) |
| `mw.classicui` | ‏`AknCapServerEntry.cpp`, ‏`EIKPRIV.RSS`, ‏`eikcba.cpp` (רקע לשורת המקשים), ‏`AknNotifierAppServerSession.cpp` (ההודעות הגלובליות: ה-switch שהיה בהערה), ‏`EIKSRVUI.CPP` (הודעת "Program closed" בכל panic, ושורה ביומן), ‏`AknKeyLock.cpp` (נעילת המקשים דרך ה-notifier של S60), ועוד (הרשימה המלאה: `grep "^+++"` על הקובץ) |
| `mw.uiresources` | ‏AknIcon: ‏SVG ו-NVG נכשלים בשגיאה במקום להפיל את השרת, ושני תיקונים בשרת האייקונים |
| `os.ossrv` | ‏`stdarg_e.h` של libc: ה-va_list של EABI (בלעדיו vfscanf.c לא מתקמפל, ו-va_start הולך על המחסנית) |
| `app.homescreen` (RCL_3) | ‏`hnxmlmodelprovider.cpp` (‏TLex על HBufC), ‏`hnsimplecondition.cpp` (אתחול), ‏`hnmdlocalizationelement.cpp` (‏rsg עם LF) |
| `app.utils` (RCL_3) | ‏`about.loc`: הטקסט של About (‏FP_Symbian במקום נוקיה); ‏Calculator: ‏`CalcView.cpp` (בלי תפריט העזרה של AIW), ‏`CalcFunc.cpp` (גודל הסמלים בלחצנים); ‏`aboutgsplugin`: ‏About בתחתית המסך הראשי של ההגדרות, ונפתח רגיל (לא משובץ) |
| `mw.gsprofilesrv` | ‏`GSMainContainer.cpp`: סמל ברירת מחדל לתוסף שהסמל שלו לא נטען (במקור משתנה לא מאותחל, וההגדרות קרסו) |
| `os.devicesrv` | ‏`sensrvchannelfinderimpl.cpp` |
| `os.graphics` | ‏`econswserv.cpp` (הקונסולה, ‏ECONS, דרך שרת החלונות; ומ-2026-12-06 גם המצב הכהה), ‏`econswserv.mmp` (‏efsrv) |
| `app.files` (RCL_3) | ‏File manager: ‏IR, כוננים מרוחקים וגיבוי לכרטיס "לא נתמך", ‏DRM לפי סיומת, התפריט בלי Help, ופתיחת קובץ לא "משובצת"; שרת סריקת הזיכרון בלי רישום SIS; ‏New folder ו-New file (טקסט, ‏Writer, ‏Calc, מ-`mktemplates.py`), ‏Details בלי תפריט משנה |
| `mw.inputmethods` | ‏`GSLangPlugin`: שפת הכתיבה היא רשימת תיבות סימון (‏English, ‏Hebrew, ‏123) ב-`C:\System\Data\fpwritelangs.ini`, ש-fpfep קורא ב-`#` |
| `n8.app.organizer` (מה-N8) | ‏Notepad (יישור לימין ברשימה), ולוח השנה: יצירת `c:calendar`, ‏IMEI קבוע במקום טלפוניה, בלי MD5, בלי מפות, צירוף קבצים ובחירת צליל, פריסה וצבעים של 2010, ותצוגת ההתראה (‏`alarmutils.cpp`) בלי פרופילים, ‏RemCon וחיישנים |
| `n8.app.rndtools` (מה-N8) | ‏Perfmon ו-Screen grabber: הרישום בלי `group_name`, תהליכון הדגימה של Perfmon בעדיפות הנמוכה ביותר, וסדר האתחול של Screen grabber |

הפירוט של כל שינוי כתוב בהערה בתוך הקטע שלו. לא בדקתי כאן מה כל קטע עושה, מעבר לשם הקובץ ולהערות שצוטטו ב-`docs/work-plan.md`.

## היישומים (`apps/`)

**המערכת:**

| תיקייה | מה |
|---|---|
| `bootui/` | המפעיל של Phorepoc: קורא את `bootui.txt` ומפעיל שרתים ואת fphome. ‏`+language` (שלנו): השפה מ-Device language, ‏locale של עברית ו-Avkon מימין לשמאל |
| `fphome/` | מסך ההמתנה (שעון, קליטה, סוללה מ-HAL; רכים: Files, תפריט, מחשבון), פתיחת תפריט ה-Matrix (ורשת 3x3 משלו כגיבוי), ומקשי חיוג וניתוק (ניתוק מעביר לרקע). החזקת `*` שנייה אחת נועלת את המקשים (‏`RAknKeyLock`) |
| `fpgallery/` | ‏Gallery: תמונות JPG, ‏PNG, ‏GIF, ‏BMP ו-MBM מ-E: ומ-C:, ו-"Set as wallpaper" (‏`C:\Data\fpwallpaper.mbm`, ש-fphome מצייר). מ-2026-12-09 יישום Avkon עם `fpgallery.rss`: רשימת S60 בשתי שורות (שם; תאריך וגודל), ‏Options/Exit, ובתמונה Options/Back ו-"3/12" בשורת הניווט. הטעינה ברקע (תמונה ממוזערת של EXIF, קריאה בחלקים, פענוח מוקטן) |
| `fppdf/` | קורא ה-PDF (מוסתר מהתפריט, נפתח מ-Documents). המנוע ב-`fppdf/fppdfdoc.h` (מ-2026-12-09): הקובץ נקרא בחלקים בלי הגבלת גודל, ‏xref רגיל וזרמי xref, זרמי אובייקטים, עץ העמודים, ותמונות בעמוד (‏JPEG דרך ICL, ‏Flate בגווני אפור, RGB, ‏CMYK ופלטה). הטקסט ב-`fppdf/fppdftext.h`: ‏ToUnicode, ‏Type0/Identity-H, קידודים עם `/Differences` (שמות afii ו-uniXXXX), רוחבי הגליפים; כל שורה ממוינת לפי x, רווח לפי פער, ושורה עם עברית מסדר התצוגה של ה-PDF לסדר לוגי (מ-2026-12-09, נבדק באמולטור). פסקה בעברית מצוירת מימין |
| `fpmidlet/` | כל MIDlet מותקן כאפליקציה משלו ב-apparc (אפליקציה שאינה מקומית), ולכן בתיקיית Applications. ‏`-sync` מעדכן את הרישומים (‏fphome בעלייה, ‏fpinstall אחרי התקנה והסרה), ובלי פרמטר הוא מפעיל את fpjava עם המשחק |
| `menusubst/` | תחליפים לחלקים של תפריט Symbian^3: ‏SAT ריק, ישויות XML, והסרה דרך `fpinstall -remove` (‏`menuuninstalloperation_fpsym`) |
| `fpinstall/` | מתקין SIS בלי חתימה (‏`fpinstall.cpp`) ו-MIDlet (‏`fpjinstall.cpp`), והסרה |
| `fpavtest/` | ‏Avkon רגילה מקובץ משאבים (משימה 1.4): כותרת, לשוניות, רשימה עם סמלים, note ו-query, הודעה, שאלה וחלון התקדמות גלובליים, ו-Panic (הודעת "Program closed"). מוסתרת מהתפריט: מפעילים מ-eshell, ‏`fpavtest` |
| `fpgsplugin/` | תוספים משלנו להגדרות של S60 (‏GS), ב-Device: ‏Date and time, ‏Security (נעילה אוטומטית וקוד), ‏Display (‏Dark mode: מחליף לסקין הכהה `e0fb008f` ושומר ב-cenrep ‏`101F876F`; ‏Brightness: ‏20 עד 100%, דרך HAL ‏`0x46500003` של `lcd.cpp`). הערכים ב-`common/fpsettings.h` |
| `fpfep/` | ‏FEP: הקשה מרובה (abc, ‏Abc, ‏ABC, ‏123, עברית; מעבר ב-`#`), ורך ימני כמחיקה בעורך |
| `fpjava/` | ‏Java (‏phehost של Phorepoc כ-EXE) |
| `fptime/` | קובע את השעה בעלייה, מהזמן ש-`settime.py` כתב לרום |
| `fptasks/` | מנהל משימות: מעבר וסגירה. לא ברום מ-2026-12-01, יחזור ב-0.3 |
| `fpmem/` | ‏Memory ברקע: בלי מסך ובלי קובץ רישום. ‏fphome מפעיל אותו בכל עלייה, והוא יוצר את `E:\FPSYM\C.IMG` כשאין |
| `fpsymstarter/` | מפעיל מינימלי מוקדם. לא מופיע ב-`bootui.txt` |
| `fpsymlaunchcheck/` | תוסף ECOM לבדיקת הפעלה (‏`CAppLaunchChecker`) |
| `xplore/` | ‏X-plore מהמקור: הכנה (`xplore-prep.py`), תיקון, ותחליפים (`fpsym_xplore.cpp`). לא ברום מ-2026-12-01 |
| `fpmuid/` | מציג את `HAL EMachineUid`. לא ברום מ-2026-12-01 |
| `hellocone/` | בדיקה של שכבה 1: התוכנית הקטנה ביותר שמשתמשת ב-CONE. לא ברום מ-2026-12-01 |
| `common/fpui.h` | ציור משותף ליישומים שלנו (בלי status pane ובלי סרגל מקשים של S60) |
| `common/fptext.h` | הטקסטים של היישומים שלנו בעברית: ‏`FPTXT("English", "עברית")` לפי `User::Language()`. מי שלא כולל את `fpui.h` כולל `"../common/fptext.h"` |

**תפריט ה-Matrix (Symbian^3, מ-2026-12-02):** נבנה מ-RCL_3 לפי `components_ui.py` (‏libc, ‏libxml2, ‏LIW, ‏xcfw, ‏MCS, ‏hn*, ‏mmwidgets, ‏matrixmenu). ‏`apps/menusubst/`: ‏mcssathandler בלי SIM, וטבלת המחרוזות של xmlparser. ‏`shims/inc/`: כותרות חלופיות inline ל-SenXmlReader, ‏Java ו-widget registry, ‏bt_sock, ‏CSchemeHandler, ‏AknListUtils. ‏fphome פותח אותו במקש המרכזי, וניתוק מחזיר למסך הבית.

**תחליפים ומשאבים:** `commonuisubst/` (‏`CErrorUI`: הודעת שגיאה גלובלית; ‏`CDocumentHandler`, שפותח קבצים לפי סיומת ביישומים שלנו, ושולח את הקובץ ליישום שכבר פתוח, ו-`CAiwGenericParamConsumer`; כל 120 הייצואים ממומשים), ‏`netsubst/` (‏c32root, ‏esock, ‏commdb, ושרת הרשת `fpnonet.exe`), ‏`oomsubst/` (‏goommonitor, ‏oommonitor: הצד של הלקוח, ‏Connect מחזיר "לא נתמך"), ‏`platsubst/` (‏DRMHelper, תאורה, רטט, ‏RemCon, ו-tacticon: ספריות שמחזירות "לא נתמך" במקום stub), ‏`sendsubst/` (‏sendas2 ו-sendui, כל הייצואים ממומשים: "שלח" נוסף לתפריט מוסתר), ‏`mgfetchsubst/` (‏MGFetch: בחירת קובץ בדיאלוג של המערכת, לצירוף בלוח השנה), ‏`uirsc/` (משאבים בלבד), ‏`layoutdetail/` (קובץ ה-CDL detail של פריסת QVGA, משאב בלבד).

**יישומים ברום 0.2** (רשימת המשתמש, 2026-12-01; השם בתפריט מ-`KNames` ב-`fphome.cpp`): ‏eshell, ‏File manager (של S60, מ-2026-12-07 במקום Files), ‏Calculator (של S60, ‏`calcsoft`; ‏`fpcalc` נמחק ב-2026-12-06), ‏Clock (‏`fpclock`: שעון, סטופר, טיימר ושעון עולמי), ‏Snake (‏`fpsnake`), ‏Documents (‏`fpword`: מ-2026-12-09 המסך הראשי בסגנון Quickoffice: קבצים אחרונים, מסמך חדש, זיכרון הטלפון וכרטיס; עורך עשיר ו-.docx, וגיליונות .xlsx ו-.csv מ-`fpsheet.h`. מ-2026-12-09 בלי הגבלת גודל: ‏docx, ‏xlsx, ‏csv ו-txt נקראים בחלקים (`CByteWindow`; מתוך docx נפרס רק `document.xml`, והתמונות לא נקראות), עד שנשארים פחות מ-3MB פנויים בערימה או 3 מיליון תווים; קובץ שנפתח בחלקו מקבל הודעה ולא נשמר על המקור. מ-2026-12-08 יישום Avkon רגיל עם `fpword.rss`: כותרת בשורת המצב, Options/Back, תפריט עם תפריטי משנה, שאילתות והודעות של Avkon; וכך גם `fppdf` עם `fppdf.rss`; ומ-2026-12-09 גם `fpclock` (ארבע לשוניות בשורת הניווט, שאילתת משך לטיימר, ערים לבחירה ב-`cities.txt`), ‏`fpsnake` (הניקוד בכותרת, הלוח מצויר על רקע הסקין) ו-`fpsysinfo` (רשימה של שתי שורות), כל אחד עם `.rss` ו-`.hrh` משלו. העברית מ-`hebrew.xlsx`), ‏Notepad (של S60; ‏`fpedit` ו-`fppdf` מוסתרים מהתפריט ונפתחים מ-Documents), ‏SysInfo (‏`fpsysinfo`), ומשחקי Java מ-fpjava. ‏Memory ברקע.

**היישומים הנוספים ברום:** רק `fpsysinfo`, ‏`fppdf` ו-`fpgallery` (מ-2026-12-03, כתוב מחדש). ‏`fpexplorer` (‏Files) ו-File Browser של נוקיה הוצאו ב-2026-12-07: ‏File manager של S60 הוא סייר הקבצים. שאר המקורות נשארים בתיקייה ולא נבנים. ‏Files הישן (`fpfiles`) נמחק, ו-`fpexplorer` לקח את תפקידו (התקנה של `.sis`/`.jar` דרך fpinstall). **28 היישומים הנוספים** (קומיט `202c3a2`, מ-`native_apps/extra_apps`): ‏`fp2048`, ‏`fpbase`, ‏`fpbattery`, ‏`fpbreaker`, ‏`fpcalendar`, ‏`fpchess`, ‏`fpconvert`, ‏`fpdice`, ‏`fpebook`, ‏`fpexplorer`, ‏`fpflash`, ‏`fpgallery`, ‏`fphabit`, ‏`fphangman`, ‏`fphexview`, ‏`fpkeepass`, ‏`fpmines`, ‏`fppaint`, ‏`fppdf`, ‏`fpscicalc`, ‏`fpshot`, ‏`fpsudoku`, ‏`fpsysinfo`, ‏`fptetris`, ‏`fptodo`, ‏`fpunzip`, ‏`fpwatch`, ‏`fpwclock`. לפי `native_apps/extra_apps/STATUS.md` הם לא נפתחים בטלפון. לא נבדק.

## מבנה של יישום

כל יישום הוא `apps/<name>/<name>.cpp`, ‏`<name>.mmp` (‏`UID 0x100039CE 0xE0FB00xx`) ו-`<name>_reg.rss`, שנכתב ל-`\private\10003a3f\apps` ומכיל `app_file`. ליישומים שבתפריט יש גם `<name>_loc.rss` עם השם והסמל (‏`fp_<סמל>.mif` מ-`menu/fpmenuicons.py`), שמוצגים ב-Active applications, בשורת המצב ובתפריט שאין לו נתונים עליהם. השם בתפריט ה-Matrix הוא ישות (‏`&fp_menu_...;`) ב-`menu/matrixmenudata.xml`, והטקסט שלה ב-`matrixmenudata_01.dtd` ו-`_57.dtd`; בתפריט של fphome, בטבלה `KNames`. היישום נכנס לבנייה בשורה ב-`components_ui.py`: `dict(mmp="fpsym.apps/<name>/<name>.mmp", rom="<name>.exe")`.

**מוקש:** הגרסה שמוצגת במידע מערכת נקראת מ-`Z:\resource\versions\sw.txt`. את הקובץ כותב `apply.sh` מ-`boards/ums9117/VERSION`, רק בבנייה מלאה. בבנייה חלקית אחרי שינוי גרסה, כותבים אותו מחדש (כמו `scratch/mb-version.sh`).

**מוקש:** לרשימה מוסתרת (`MakeVisible(EFalse)`) נשאר פס גלילה גלוי מעל הפקד שלידה, ובממשק העברי הוא נמצא בצד שמאל. ‏`SetScrollBarVisibilityL(EOff)` לא מסתיר אותו. צריך גם `VerticalScrollBar()->MakeVisible(EFalse)`, כמו ב-`ShowScrollBar` של fpword.

---
עודכן: 2026-12-09
