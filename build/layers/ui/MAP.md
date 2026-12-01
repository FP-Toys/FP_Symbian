# מפת משנה: שכבת הממשק (`build/layers/ui/`)

חלק מ-[`PROJECT_MAP.md`](../../../PROJECT_MAP.md). השכבה מוסיפה על minigui של symbian-2010 את חבילות ה-UI (‏Avkon ומה שמתחתיו), את התיקונים בהן ואת היישומים שלנו. היא רצה כ-`apply.sh`, בתוך מכולת הבנייה, אחרי קובצי הלוח.

## תיקיות

```
build/layers/ui/
├── apps/                יישומים, תחליפים ומשאבים שלנו. נכנסים לבנייה כחבילת המקור fpsym.apps
├── patches_fpsym/       התיקונים שלנו בקוד של Symbian, קובץ אחד לכל חבילה
├── patches_neosymbian/  התיקונים מ-NeoSymbian (המקורות ב-README שם), ותיקון לכלי הבנייה
├── shims/               קובצי תצורה לרום (bootui.txt, ‏wsini_s60.ini, ‏languages.txt) וכותרות חסרות (inc/)
├── java/                ‏J2ME: בניית phoneME למחשב ול-ARM, מחלקות למשחקים (classes/), ‏MIDlet לבדיקה (test/)
└── sis/                 ‏packages.txt: חבילות SIS ישנות שנכנסות לרום (כרגע אף אחת)
```

## סקריפטים

| קובץ | תפקיד |
|---|---|
| `apply.sh` | השכבה כולה: סנכרון החבילות, שינויים בעותקי הכלים, שורות `--data` לרום, תיקונים ואבחון |
| `components_ui.py` | רישום הרכיבים של השכבה (‏mmp, ‏rom, ‏defs, ‏flags), שמתווסף ל-`emitter/components.py` |
| `components_neo.py` | הרכיבים שנלקחו מהתצורה של NeoSymbian (2026-11-29). ‏`apply.sh` מעתיק אותו ליד `components_ui.py` |
| `neopatch.py` | עותק נקי של קובץ מקור, ועליו התיקונים משתי תיקיות ה-patches, לפי הסדר |
| `mmp_watchdog.sh` | שלב הרכיבים עם watchdog, כי `build_mmp.py` נתקע לפעמים תחת Rosetta |
| `emitter_typeinfo.py` | ייצוא `_ZTI` אמיתי מספריות שנבנו בלי RTTI (בגלל קריסה ב-dynamic_cast של Quickoffice) |
| `libgcc_symbian.py` | ה-unwinder של libgcc קורא את הטיפוס של catch כמו ב-RVCT, ובלי זה כל TRAP בקוד RVCT קרס |
| `crml2txt.py` | קובצי cenrep (‏`<uid>.txt`) מהגדרות `.crml` של S60 (מ-NeoSymbian, ‏Apache-2.0) |
| `mkfeatures.py` | קובץ המאפיינים של featmgr ברום (‏`features.dat`) |
| `mkmbg.py` | כותרות `.mbg` (מזהי אייקונים) שב-S60 יצר mifconv |
| `sis_rom.py` | פורש חבילת SIS ישנה לתוך הרום (Z:), לפי `sis/packages.txt` |
| `uidcheck.py` | בודק שה-UID בכל ייבוא של אפליקציה תואם לקובץ ברום |
| `diag_*.py` (7 קבצים) | אבחון זמני (‏TEMPORARY): ‏apsexe, ‏CDL, ‏CEikonEnv, ‏FEP, ‏heap, ‏sessions, אירועי מקשים. מוסיפים רישום ל-`serial.log` |
| `java/build-fpjava.sh` | בונה את fpjava (‏Java ל-ARM) על ה-volume, אחרי בנייה מלאה |
| `java/rom-fpjava.sh` | שלב הרום בלבד, עם Java ו-X-plore, ומעתיק ל-`/out` |
| `java/host-build.sh`, ‏`java/host-j3.sh` | החלק של Java שנבנה במחשב (המתכונים j1 עד j3 של Phorepoc/phejrt) |
| `java/fpsym-classes.sh`, ‏`java/phehost-patch.py` | המחלקות שלנו ל-phoneME, ושלושה שינויים ב-phehost למשחקים |
| `apps/xplore/build-xplore.sh` | בונה את X-plore מהמקור ב-`/Volumes/FPSym/xplore/src`. מ-2026-12-01 לא מריצים אותו: X-plore לא ברום |

## התיקונים שלנו (`patches_fpsym/`)

| חבילה | הקבצים שמשתנים |
|---|---|
| `os.kernelhwsrv` | ‏`heap_hybrid` (שחרור כפול אחרי ReAlloc), ‏`drtaeabi.cpp`, ‏`ckernel.cpp`, ‏`xmmu.cpp` ו-`xsched.cia` (‏DACR), ‏`sf_lepoc.cpp` (טעינה מכרטיס בלי hash) |
| `mw.appsupport` | ‏`aplappregfinder.cpp` (רישום מכרטיס בלי SID checker), ‏`timezone.cpp` (בלי שרת אזורי זמן) |
| `mw.classicui` | ‏`AknCapServerEntry.cpp`, ‏`EIKPRIV.RSS` |
| `mw.uiresources` | ‏AknIcon: ‏SVG ו-NVG נכשלים בשגיאה במקום להפיל את השרת, ושני תיקונים בשרת האייקונים |
| `os.devicesrv` | ‏`sensrvchannelfinderimpl.cpp` |
| `os.graphics` | ‏`econswserv.cpp` (הקונסולה, ‏ECONS, דרך שרת החלונות) |

הפירוט של כל שינוי כתוב בהערה בתוך הקטע שלו. לא בדקתי כאן מה כל קטע עושה, מעבר לשם הקובץ ולהערות שצוטטו ב-`docs/work-plan.md`.

## היישומים (`apps/`)

**המערכת:**

| תיקייה | מה |
|---|---|
| `bootui/` | המפעיל של Phorepoc: קורא את `bootui.txt` ומפעיל שרתים ואת fphome |
| `fphome/` | מסך הבית, התפריט (רשת 3x3), הפעלה, הסרה, ומקשי חיוג וניתוק |
| `fpinstall/` | מתקין SIS בלי חתימה (‏`fpinstall.cpp`) ו-MIDlet (‏`fpjinstall.cpp`), והסרה |
| `fpfep/` | ‏FEP: הקשה מרובה, ורך ימני כמחיקה בעורך |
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

**תחליפים ומשאבים:** `commonuisubst/` (‏`CDocumentHandler`), ‏`netsubst/` (‏c32root, ‏esock, ‏commdb, ושרת הרשת `fpnonet.exe`), ‏`oomsubst/` (‏goommonitor, ‏oommonitor: הצד של הלקוח, ‏Connect מחזיר "לא נתמך"), ‏`platsubst/` (‏DRMHelper), ‏`sendsubst/` (‏sendas2), ‏`uirsc/` (משאבים בלבד), ‏`layoutdetail/` (קובץ ה-CDL detail של פריסת QVGA, משאב בלבד).

**יישומים ברום 0.2** (רשימת המשתמש, 2026-12-01; השם בתפריט מ-`KNames` ב-`fphome.cpp`): ‏eshell, ‏Files (‏`fpexplorer`), ‏Calculator (‏`fpcalc`), ‏Clock (‏`fpclock`: שעון, סטופר, טיימר ושעון עולמי), ‏Snake (‏`fpsnake`), ‏Documents (‏`fpword`, עורך עשיר ו-.docx), ‏Notepad (‏`fpedit`), ‏SysInfo (‏`fpsysinfo`), ‏PDF (‏`fppdf`), ומשחקי Java מ-fpjava. ‏Memory ברקע.

**היישומים הנוספים ברום:** רק `fpexplorer`, ‏`fpsysinfo` ו-`fppdf`. שאר המקורות נשארים בתיקייה ולא נבנים. ‏Files הישן (`fpfiles`) נמחק, ו-`fpexplorer` לקח את תפקידו (התקנה של `.sis`/`.jar` דרך fpinstall). **28 היישומים הנוספים** (קומיט `202c3a2`, מ-`native_apps/extra_apps`): ‏`fp2048`, ‏`fpbase`, ‏`fpbattery`, ‏`fpbreaker`, ‏`fpcalendar`, ‏`fpchess`, ‏`fpconvert`, ‏`fpdice`, ‏`fpebook`, ‏`fpexplorer`, ‏`fpflash`, ‏`fpgallery`, ‏`fphabit`, ‏`fphangman`, ‏`fphexview`, ‏`fpkeepass`, ‏`fpmines`, ‏`fppaint`, ‏`fppdf`, ‏`fpscicalc`, ‏`fpshot`, ‏`fpsudoku`, ‏`fpsysinfo`, ‏`fptetris`, ‏`fptodo`, ‏`fpunzip`, ‏`fpwatch`, ‏`fpwclock`. לפי `native_apps/extra_apps/STATUS.md` הם לא נפתחים בטלפון. לא נבדק.

## מבנה של יישום

כל יישום הוא `apps/<name>/<name>.cpp`, ‏`<name>.mmp` (‏`UID 0x100039CE 0xE0FB00xx`) ו-`<name>_reg.rss`, שנכתב ל-`\private\10003a3f\apps` ומכיל רק `app_file`. השם בתפריט נקבע בטבלה `KNames` ב-`fphome.cpp`. היישום נכנס לבנייה בשורה ב-`components_ui.py`: `dict(mmp="fpsym.apps/<name>/<name>.mmp", rom="<name>.exe")`.

---
עודכן: 2026-12-01
