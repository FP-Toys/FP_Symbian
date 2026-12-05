# מפת משנה: שכבת הממשק (`build/layers/ui/`)

חלק מ-[`PROJECT_MAP.md`](../../../PROJECT_MAP.md). השכבה מוסיפה על minigui של symbian-2010 את חבילות ה-UI (‏Avkon ומה שמתחתיו), את התיקונים בהן ואת היישומים שלנו. היא רצה כ-`apply.sh`, בתוך מכולת הבנייה, אחרי קובצי הלוח.

## תיקיות

```
build/layers/ui/
├── apps/                יישומים, תחליפים ומשאבים שלנו. נכנסים לבנייה כחבילת המקור fpsym.apps
├── patches_fpsym/       התיקונים שלנו בקוד של Symbian, קובץ אחד לכל חבילה
├── patches_neosymbian/  התיקונים מ-NeoSymbian (המקורות ב-README שם), ותיקון לכלי הבנייה
├── shims/               קובצי תצורה לרום (bootui.txt, ‏wsini_s60.ini, ‏languages.txt) וכותרות חסרות (inc/)
├── menu/                תפריט ה-Matrix: ‏matrixmenudata.xml (התוכן: היישומים שלנו), ‏fpmenuicons.py (הסמלים, NBMP)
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
| `skin/fpskin.py` | הסקין: מריץ את skin_gen עם קובץ ריק לכל פריט שאנחנו מציירים, עורך את המתאר (רקע לאזור הסטטוס ולמקשים, ופריטי סרגל ההתקדמות שלא היו בו), וכותב את ה-MIF מחדש עם הציורים |
| `menu/fpmenuicons.py` | ‏`fpmenuicons.mif`: סמלי התפריט (אריח בגרדיאנט וציור לבן), ‏ID ‏16384 + ‏2n לפי הסדר ב-ICONS |
| `mmp_watchdog.sh` | שלב הרכיבים עם watchdog, כי `build_mmp.py` נתקע לפעמים תחת Rosetta |
| `emitter_typeinfo.py` | ייצוא `_ZTI` אמיתי מספריות שנבנו בלי RTTI (בגלל קריסה ב-dynamic_cast של Quickoffice) |
| `libgcc_symbian.py` | ה-unwinder של libgcc קורא את הטיפוס של catch כמו ב-RVCT, ובלי זה כל TRAP בקוד RVCT קרס |
| `crml2txt.py` | קובצי cenrep (‏`<uid>.txt`) מהגדרות `.crml` של S60 (מ-NeoSymbian, ‏Apache-2.0), עם ערכים משלנו ב-`OVERRIDES` (למשל מדיניות נעילת המקשים, 10283322) |
| `mkfeatures.py` | קובץ המאפיינים של featmgr ברום (‏`features.dat`) |
| `mkmbg.py` | כותרות `.mbg` (מזהי אייקונים) שב-S60 יצר mifconv |
| `sis_rom.py` | פורש חבילת SIS ישנה לתוך הרום (Z:), לפי `sis/packages.txt` |
| `uidcheck.py` | בודק שה-UID בכל ייבוא של אפליקציה תואם לקובץ ברום |
| `diag_*.py` (7 קבצים) | אבחון זמני (‏TEMPORARY): ‏apsexe, ‏CDL, ‏CEikonEnv, ‏FEP, ‏heap, ‏sessions, אירועי מקשים. מוסיפים רישום ל-`serial.log` |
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
| `mw.appsupport` | ‏`aplappregfinder.cpp` (רישום מכרטיס בלי SID checker), ‏`timezone.cpp` (בלי שרת אזורי זמן) |
| `mw.classicui` | ‏`AknCapServerEntry.cpp`, ‏`EIKPRIV.RSS`, ‏`eikcba.cpp` (רקע לשורת המקשים), ‏`AknNotifierAppServerSession.cpp` (ההודעות הגלובליות: ה-switch שהיה בהערה), ‏`EIKSRVUI.CPP` (הודעת "Program closed" בכל panic, ושורה ביומן), ‏`AknKeyLock.cpp` (נעילת המקשים דרך ה-notifier של S60), ועוד (הרשימה המלאה: `grep "^+++"` על הקובץ) |
| `mw.uiresources` | ‏AknIcon: ‏SVG ו-NVG נכשלים בשגיאה במקום להפיל את השרת, ושני תיקונים בשרת האייקונים |
| `os.ossrv` | ‏`stdarg_e.h` של libc: ה-va_list של EABI (בלעדיו vfscanf.c לא מתקמפל, ו-va_start הולך על המחסנית) |
| `app.homescreen` (RCL_3) | ‏`hnxmlmodelprovider.cpp` (‏TLex על HBufC), ‏`hnsimplecondition.cpp` (אתחול), ‏`hnmdlocalizationelement.cpp` (‏rsg עם LF) |
| `os.devicesrv` | ‏`sensrvchannelfinderimpl.cpp` |
| `os.graphics` | ‏`econswserv.cpp` (הקונסולה, ‏ECONS, דרך שרת החלונות) |

הפירוט של כל שינוי כתוב בהערה בתוך הקטע שלו. לא בדקתי כאן מה כל קטע עושה, מעבר לשם הקובץ ולהערות שצוטטו ב-`docs/work-plan.md`.

## היישומים (`apps/`)

**המערכת:**

| תיקייה | מה |
|---|---|
| `bootui/` | המפעיל של Phorepoc: קורא את `bootui.txt` ומפעיל שרתים ואת fphome |
| `fphome/` | מסך ההמתנה (שעון, קליטה, סוללה מ-HAL; רכים: Files, תפריט, מחשבון), פתיחת תפריט ה-Matrix (ורשת 3x3 משלו כגיבוי), ומקשי חיוג וניתוק. החזקת `*` שנייה אחת נועלת את המקשים (‏`RAknKeyLock`) |
| `fpgallery/` | ‏Gallery: תמונות JPG, ‏PNG, ‏GIF, ‏BMP ו-MBM מ-E: ומ-C:, תצוגה במסך מלא, ו-"Set as wallpaper" (‏`C:\Data\fpwallpaper.mbm`, ש-fphome מצייר) |
| `fpmidlet/` | כל MIDlet מותקן כאפליקציה משלו ב-apparc (אפליקציה שאינה מקומית), ולכן בתיקיית Applications. ‏`-sync` מעדכן את הרישומים (‏fphome בעלייה, ‏fpinstall אחרי התקנה והסרה), ובלי פרמטר הוא מפעיל את fpjava עם המשחק |
| `menusubst/` | תחליפים לחלקים של תפריט Symbian^3: ‏SAT ריק, ישויות XML, והסרה דרך `fpinstall -remove` (‏`menuuninstalloperation_fpsym`) |
| `fpinstall/` | מתקין SIS בלי חתימה (‏`fpinstall.cpp`) ו-MIDlet (‏`fpjinstall.cpp`), והסרה |
| `fpavtest/` | ‏Avkon רגילה מקובץ משאבים (משימה 1.4): כותרת, לשוניות, רשימה עם סמלים, note ו-query, הודעה, שאלה וחלון התקדמות גלובליים, ו-Panic (הודעת "Program closed"). מוסתרת מהתפריט: מפעילים מ-eshell, ‏`fpavtest` |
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

**תפריט ה-Matrix (Symbian^3, מ-2026-12-02):** נבנה מ-RCL_3 לפי `components_ui.py` (‏libc, ‏libxml2, ‏LIW, ‏xcfw, ‏MCS, ‏hn*, ‏mmwidgets, ‏matrixmenu). ‏`apps/menusubst/`: ‏mcssathandler בלי SIM, וטבלת המחרוזות של xmlparser. ‏`shims/inc/`: כותרות חלופיות inline ל-SenXmlReader, ‏Java ו-widget registry, ‏bt_sock, ‏CSchemeHandler, ‏AknListUtils. ‏fphome פותח אותו במקש המרכזי, וניתוק מחזיר למסך הבית.

**תחליפים ומשאבים:** `commonuisubst/` (‏`CDocumentHandler`), ‏`netsubst/` (‏c32root, ‏esock, ‏commdb, ושרת הרשת `fpnonet.exe`), ‏`oomsubst/` (‏goommonitor, ‏oommonitor: הצד של הלקוח, ‏Connect מחזיר "לא נתמך"), ‏`platsubst/` (‏DRMHelper, תאורה, רטט, ‏RemCon, ו-tacticon: ספריות שמחזירות "לא נתמך" במקום stub), ‏`sendsubst/` (‏sendas2), ‏`uirsc/` (משאבים בלבד), ‏`layoutdetail/` (קובץ ה-CDL detail של פריסת QVGA, משאב בלבד).

**יישומים ברום 0.2** (רשימת המשתמש, 2026-12-01; השם בתפריט מ-`KNames` ב-`fphome.cpp`): ‏eshell, ‏Files (‏`fpexplorer`), ‏Calculator (‏`fpcalc`), ‏Clock (‏`fpclock`: שעון, סטופר, טיימר ושעון עולמי), ‏Snake (‏`fpsnake`), ‏Documents (‏`fpword`, עורך עשיר ו-.docx), ‏Notepad (‏`fpedit`), ‏SysInfo (‏`fpsysinfo`), ‏PDF (‏`fppdf`), ומשחקי Java מ-fpjava. ‏Memory ברקע.

**היישומים הנוספים ברום:** רק `fpexplorer`, ‏`fpsysinfo`, ‏`fppdf` ו-`fpgallery` (מ-2026-12-03, כתוב מחדש). שאר המקורות נשארים בתיקייה ולא נבנים. ‏Files הישן (`fpfiles`) נמחק, ו-`fpexplorer` לקח את תפקידו (התקנה של `.sis`/`.jar` דרך fpinstall). **28 היישומים הנוספים** (קומיט `202c3a2`, מ-`native_apps/extra_apps`): ‏`fp2048`, ‏`fpbase`, ‏`fpbattery`, ‏`fpbreaker`, ‏`fpcalendar`, ‏`fpchess`, ‏`fpconvert`, ‏`fpdice`, ‏`fpebook`, ‏`fpexplorer`, ‏`fpflash`, ‏`fpgallery`, ‏`fphabit`, ‏`fphangman`, ‏`fphexview`, ‏`fpkeepass`, ‏`fpmines`, ‏`fppaint`, ‏`fppdf`, ‏`fpscicalc`, ‏`fpshot`, ‏`fpsudoku`, ‏`fpsysinfo`, ‏`fptetris`, ‏`fptodo`, ‏`fpunzip`, ‏`fpwatch`, ‏`fpwclock`. לפי `native_apps/extra_apps/STATUS.md` הם לא נפתחים בטלפון. לא נבדק.

## מבנה של יישום

כל יישום הוא `apps/<name>/<name>.cpp`, ‏`<name>.mmp` (‏`UID 0x100039CE 0xE0FB00xx`) ו-`<name>_reg.rss`, שנכתב ל-`\private\10003a3f\apps` ומכיל `app_file`. ליישומים שבתפריט יש גם `<name>_loc.rss` עם השם והסמל (‏`fp_<סמל>.mif` מ-`menu/fpmenuicons.py`), שמוצגים ב-Active applications, בשורת המצב ובתפריט שאין לו נתונים עליהם. השם בתפריט נקבע בטבלה `KNames` ב-`fphome.cpp`. היישום נכנס לבנייה בשורה ב-`components_ui.py`: `dict(mmp="fpsym.apps/<name>/<name>.mmp", rom="<name>.exe")`.

---
עודכן: 2026-12-04
