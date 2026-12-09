# roms: גרסאות של Symbian ל-215 שנשמרו

תמונות ROM שרצו על הטלפון ונשמרות כמו שהן, כדי שאפשר יהיה להריץ אותן שוב גם בעתיד. ‏`build/out/` ו-`probes/run/workdir/ums9117.rom` משתנים בכל בנייה, ולכן הם מוחרגים מ-git. הקבצים כאן לא משתנים.

## הגרסאות

> ‏**`ums9117-v0.5-keys.rom` הוא fp_symbian v0.0.1**, השחרור הראשון (‏[`../release/fp_symbian-v0.0.1/`](../release/fp_symbian-v0.0.1/README.md)). ‏v0.1 עד v0.5 הם המספרים מזמן הפיתוח.
>
> **מספור הגרסאות מ-2026-11-28** (החלטת המשתמש): כל בדיקה מוצלחת על הטלפון מעלה את הגרסה ב-0.0.1 (‏0.0.2, ‏0.0.3...). מעבר של הספרה האמצעית (‏0.1.0) או של הראשונה רק באישור המשתמש. מסך הפתיחה מציג את מספר הגרסה בשיטה הזו (‏"Ver 0.0.2"), החל מהגרסה הבאה. הקבצים נשמרים כאן בשם `fp_symbian-v<גרסה>.rom`.

| קובץ | מה עושה | נבדק על הטלפון |
|---|---|---|
| `ums9117-v0.1-bootstrap.rom` | ה-bootstrap של Symbian רץ מתחילתו ועד סופו, מצייר פס צבע בכל שלב, ונעצר לפני הקרנל (פס לבן) | ✅ 2026-11-25: כל הפסים, כולל הירוק (‏MMU דלוק). ‏[`../probes/symboot/RESULTS.md`](../probes/symboot/RESULTS.md) |
| `ums9117-v0.2-eshell.rom` | הקרנל, שרת הקבצים, ESTART, שרת החלונות, fbserv ו-**eshell על המסך**. אין עדיין מקשים | ✅ 2026-11-25: ‏eshell מוצג. ‏[`../probes/symboot/log-2026-11-25-eshell.txt`](../probes/symboot/log-2026-11-25-eshell.txt) |
| `ums9117-v0.3-keypad.rom` | כמו v0.2, ועם **מקשים**: הקלדה בהקשה מרובה, Enter וחצים. אפשר להקליד ב-eshell | ✅ 2026-11-25: "עובד היטב" (המשתמש). ‏[`../probes/symboot/log-2026-11-25-keypad.txt`](../probes/symboot/log-2026-11-25-keypad.txt) (קטוע, ראו יומן, המשך 31) |
| `ums9117-v0.4-splash.rom` | כמו v0.3, ועם **מסך פתיחה** ("Ver 0.1"): בלי שורות אתחול ובלי פסי צבע. מקש ההפעלה סוגר את הלוג. **צריך את `probes/symboot/symboot.bin` מאותו קומיט**, שמצייר את מסך הפתיחה מההתחלה | ✅ 2026-11-25: ‏[`../probes/symboot/log-2026-11-25-splash2s.txt`](../probes/symboot/log-2026-11-25-splash2s.txt). ⚠️ באג ידוע, ראו למטה |
| `ums9117-v0.5-keys.rom` | כמו v0.4, ועם **כל התווים של eshell**: מקש `*` נותן `/ * ? + "`, כך שכל המתגים זמינים ([`../docs/eshell-commands.md`](../docs/eshell-commands.md)). **בלי** סגירת הלוג במקש ההפעלה, שהיא הבאג של v0.4 | ✅ 2026-11-25: "עובד" (המשתמש). ‏[`../probes/symboot/log-2026-11-25-v0.5-keys.txt`](../probes/symboot/log-2026-11-25-v0.5-keys.txt) |
| `fp_symbian-v0.0.2.rom` | **ממשק גרפי של S60:** ‏bootui מעלה את שרתי Avkon, ‏**fphome** (מסך הבית שלנו) מציג את רשימת האפליקציות, ו-**DEdit 0.76.3**, אפליקציית SIS של S60 3rd Edition מ-2008, נפתחת ממנו ומציירת כותרת, עורך ומקשים רכים. מסך הפתיחה של הקרנל: "Ver 0.0.2" | ✅ 2026-11-29: "זה עובד מדהים" (המשתמש). ‏[`../probes/symboot/log-2026-11-29-v0.0.2-dedit-phone.txt`](../probes/symboot/log-2026-11-29-v0.0.2-dedit-phone.txt) |
| `fp_symbian-v0.0.3.rom` | **ממשק Symbian^3, הגרסה המאושרת:** תפריט ה-Matrix עם סקין משלנו (רשת ורשימה), עברית בכל המערכת (גופן DejaVu, הקלדה בהקשה מרובה עם מחוון מצב, משחקי Java בעברית ומימין לשמאל), גלריה עם תמונת רקע, ‏MIDlet כיישום עם הסמל שלו, Word ‏(docx), ‏Snake בלי קירות, ‏Exit אחיד; הודעות גלובליות (התקדמות התקנה, "Install to"), ‏"Program closed", ונעילת מקשים (החזקת `*`). בלי X-plore. "Ver 0.0.3" במסך הפתיחה. ‏18.2MB, ולכן **צריך את `probes/symboot/symboot.bin` מאותו קומיט**, שטוען ב-`0x82000000` (עד 31.5MB). תיקיית השחרור: [`../release/fp_symbian-v0.0.3/`](../release/fp_symbian-v0.0.3/) | ✅ 2026-12-04: המשתמש קבע שהרום מהלילה, עם תיקון הגרסה במסך הפתיחה וב-symboot, הוא 0.0.3. הבדיקה בטלפון של הרום הזה ממתינה |
| `fp_symbian-v0.0.4.rom` | **הגרסה של 2026-12-09:** הגדרות של S60 (שפה, תאריך ושעה, מצב כהה, נעילה אוטומטית וקוד), עברית כשפה נוספת למכשיר (ברירת המחדל נשארת אנגלית; בעברית Avkon מימין לשמאל), ‏File manager, ‏Notepad ומחשבון של S60, לוח השנה של S60 עם התראות, ניתוק שמעביר לרקע, יישומים פעילים, ‏Documents בסגנון Quickoffice עם גיליונות ובלי הגבלת גודל, ‏PDF עם תמונות ועברית. בלי X-plore. "Ver 0.0.4" במסך הפתיחה. ‏22.6MB, עם `probes/symboot/symboot.bin` מאותו קומיט. תיקיית השחרור: [`../release/fp_symbian-v0.0.4/`](../release/fp_symbian-v0.0.4/) | ✅ 2026-12-09: "היה מעולה" (המשתמש), על אותו רום לפני ציור הגרסה במסך הפתיחה. הרום הזה, עם "Ver 0.0.4", שונה ממנו רק במסך הפתיחה של הקרנל |

### ‏`fp_symbian-v0.0.4.rom`

| | |
|---|---|
| גודל | 23,715,840 בתים |
| md5 | `91fe25f013716d6882e000991cb6b4f4` |
| sha256 | `b0a80dd47832ea0d137b6f50fb01d32b531214040aee10f0a717f30b08edd356` |
| נבנה מ | ‏FP_Symbian, הקומיט "fp_symbian v0.0.4" שמוסיף את הקובץ הזה (הבנייה הרגילה, ואחריה Java והרום) |
| טוען | ‏`probes/symboot/symboot.bin` מאותו קומיט (‏sha256 `6ef232d45b…`, עם "Ver 0.0.4"). ההרצה: `mac/run_symboot.sh roms/fp_symbian-v0.0.4.rom` |

### ‏`fp_symbian-v0.0.3.rom`

| | |
|---|---|
| גודל | 19,099,648 בתים |
| md5 | `440ed51896c091452a286c11c0cb79c5` |
| sha256 | `a8a9c21207eb10f0f134f7041830271449fe7c08a4a896e8f45a5626089e52e9` |
| נבנה מ | ‏FP_Symbian, הקומיט "fp_symbian v0.0.3" שמוסיף את הקובץ הזה: `LAYERS=ui sh build/build.sh ums9117`, ואחריו `build/layers/ui/java/build-fpjava.sh` ו-`build/layers/ui/java/rom-fpjava.sh` (‏`build/out/ums9117-ui/minigui.rom`) |
| טוען | ‏`probes/symboot/symboot.bin` מהקומיט "fp_symbian v0.0.3" (‏sha256 `d52fe0bb7a…`, עם "Ver 0.0.3" במסך הפתיחה), שטוען ב-`0x82000000`. ההרצה: `mac/run_symboot.sh roms/fp_symbian-v0.0.3.rom` |
| מה עוד חסר | הודעות גלובליות (חלונות קופצים כמו "מתקין"), נעילת מקשים, טלפוניה. ‏Help לא בתפריט, כי יישום העזרה של S60 לא בקוד הפתוח |

### ‏`fp_symbian-v0.0.2.rom`

| | |
|---|---|
| גודל | 11,714,560 בתים |
| md5 | `8ad8574eb315e4fea3ea87e53feca001` |
| sha256 | `ce904e67082616e44035c71afe657cfe205a3b175c2ad2e359ff3886dfc624c5` |
| נבנה מ | ‏FP_Symbian, הקומיט "fp_symbian v0.0.2" שמוסיף את הקובץ הזה, עם `LAYERS=ui sh build/build.sh ums9117` (‏`build/out/ums9117-ui/minigui.rom`). שכבת הממשק: [`../build/layers/ui/`](../build/layers/ui/) |
| טוען | ‏`probes/symboot/symboot.bin` (‏`1e82a32`, ‏sha256 `0664265742…`), אותו טוען כמו ב-v0.0.1. ההרצה: `mac/run_symboot.sh roms/fp_symbian-v0.0.2.rom` |
| מה נוסף על v0.0.1 | שכבת הממשק: ‏211 רכיבים של S60 ושל Symbian (‏Uikon, ‏CONE, ‏Avkon, השרתים, הפריסה ל-240x320, הסקין והאייקונים, ‏apparc), מ-NeoSymbian ומשלנו. האתחול של Phorepoc (‏bootui), מסך הבית fphome, ו-DEdit שנפרסת ל-Z: מקובץ ה-SIS שלה, עם ספריות זמן הריצה של RVCT 2.2. התיקונים של היום מפורטים ביומן, המשך 50 |
| המקשים | ‏fphome: חיצים לבחירה, ומקש מרכזי או מקש חיוג להפעלה. **ב-DEdit המקשים הרכים לא מגיבים:** הדרייבר שולח Escape ו-Backspace, בשביל eshell. ממשיכים מכאן |
| מה עוד חסר | הקלדה עם שיטת הקלט של S60 (‏AknFep, [`../docs/ui-aknfep-map.md`](../docs/ui-aknfep-map.md)), מקש הניתוק שסוגר אפליקציה, הגרפיקה של נוקיה (האייקונים ותמונות הסקין הם מקומות ריקים, כי הם לא בקוד הפתוח) |
| ⚠️ ‏DEdit | תוכנה של צד שלישי (‏`build/layers/ui/sis/dedit.sis`). הרישיון שלה עוד לא נבדק. הריפו פרטי, ולפני פרסום של הריפו או של הקובץ הזה צריך לבדוק אותו, או להוציא את DEdit מהתמונה |

### ‏`ums9117-v0.5-keys.rom`

| | |
|---|---|
| גודל | 2,924,544 בתים |
| md5 | `066bf2099d81c9211b2c44a733cf4ac2` |
| sha256 | `037df5d55869fd4014f127b1ecd0b732ae7f39c6b15516faac1d64a866b605c8` |
| נבנה מ | ‏FP_Symbian `f0f4cb7` (‏`build/boards/ums9117`), עם `sh build/build.sh ums9117`. משתמשים ב-`probes/symboot/symboot.bin` מאותו קומיט |
| מה נוסף על v0.4 | ‏`keypad.cpp`: מקש `*` הוא הקשה מרובה, `/ * ? + "`, בשני המצבים. מקש 1: `. \ : - _ 1`. ‏מקש ההפעלה לא בשימוש |
| סיום הרצה | מנתקים את הכבל. ‏libc_server יוצא ב-`LIBUSB_ERROR_PIPE`, וזה תקין. לפני הרצה חוזרת מנתקים כבל וסוללה |
| בלוג של ההרצה | יש רק את השורות של symboot, ואין אף שורה של הקרנל (ראו יומן, המשך 38). הסיבה עוד לא נבדקה |

**הדרך מ-v0.4 ל-v0.5** (יומן, המשכים 36–38):
1. ‏v0.4 על הטלפון: הלוג נסגר מעצמו אחרי `create ESHELL.EXE`, בלי לחיצה, ו-libc_server יצא בזמן שסימביאן המשיך לרוץ: [`log-2026-11-25-powerkey-autoclose.txt`](../probes/symboot/log-2026-11-25-powerkey-autoclose.txt).
2. ההרצה הבאה פגשה את הטלפון שעדיין רץ, ונכשלה כבר בלחיצת היד של spd_dump: [`log-2026-11-25-ver-expected.txt`](../probes/symboot/log-2026-11-25-ver-expected.txt).
3. סגירת הלוג במקש ההפעלה הוסרה. אחרי ניתוק של הכבל והסוללה ההרצה עבדה: [`log-2026-11-25-v0.5-keys.txt`](../probes/symboot/log-2026-11-25-v0.5-keys.txt).

שני הקבצים הראשונים הם הפלט של חלון הסקריפט, כפי שנקרא מלשונית הטרמינל. השלישי הוא `log.txt` של libc_server.

### ‏`ums9117-v0.4-splash.rom`

| | |
|---|---|
| גודל | 2,924,544 בתים |
| md5 | `def704562e5ab2fede1576977e3f10a4` |
| sha256 | `70146d2fda5374ea29d1b156a07136f1d7da01d26462a943a1395a2fe793ac9b` |
| נבנה מ | ‏FP_Symbian, הקומיט שמוסיף את הקובץ הזה, עם `sh build/build.sh ums9117` |
| מה נוסף על v0.3 | מסך פתיחה (‏`specific/splash.h`, מ-`tools/mksplash.ps1`) למשך 2 שניות. הקונסולה לא מציירת על המסך, רק בעצירה. פסי ה-bootstrap כבויים (‏`CFG_UmsLifeSign`). מקש ההפעלה סוגר את לוג ה-USB. מעקב ה-IPC לא רושם שגיאות שגרתיות |
| ⚠️ באג ידוע (תוקן ב-v0.5) | בלי סוללה, מקש ההפעלה "נלחץ" מעצמו. הלוג נסגר, ו-libc_server יוצא בזמן שסימביאן ממשיך לרוץ, ולכן ההרצה הבאה נכשלת ב-`ver expected`. **לפני הרצה חוזרת מנתקים את הכבל ואת הסוללה.** תוקן אחרי v0.4 (יומן, המשך 37) |

### ‏`ums9117-v0.3-keypad.rom`

| | |
|---|---|
| גודל | 2,908,160 בתים |
| md5 | `6268287b80dec827807e0f9d49189fff` |
| sha256 | `f40d6cb55e3f26724ee64755e790e3ab7ad049691d5a76208faf67a048075acf` |
| נבנה מ | ‏FP_Symbian, הקומיט שמוסיף את הקובץ הזה, עם `sh build/build.sh ums9117` |
| מה נוסף על v0.2 | ‏`specific/keypad.cpp`: דגימה של לוח המקשים ושל מקש 8 (‏EIC9 דרך ADI) כל 20ms, הקשה מרובה, ‏`#` למעבר בין אותיות לספרות, ‏Enter, ‏Backspace, ‏Escape וחצים |

**הקלדה:**
- **2–9:** אותיות. לחיצה חוזרת על אותו מקש תוך שנייה עוברת לאות הבאה.
- **0:** רווח.
- **1:** ‏`.` `\` `:` `-` `_` `*`.
- **`#`:** מעבר בין אותיות לספרות.
- **אמצע או חיוג:** ‏Enter.
- **מקש רך ימני:** מחיקה.
- **חצים:** החצים (למעלה ולמטה מחזירים פקודות קודמות ב-eshell).

### ‏`ums9117-v0.2-eshell.rom`

| | |
|---|---|
| גודל | 2,904,064 בתים |
| md5 | `c780f0a84e44770a8bf4c47e18ba59df` |
| sha256 | `22427b1b2ff2a9bd22a37790e64e0889ce3811336e7a410da4c90fde61f4dbb9` |
| נבנה מ | ‏FP_Symbian, הקומיט שמוסיף את הקובץ הזה (‏`build/boards/ums9117`), עם `sh build/build.sh ums9117` |
| ‏symbian-2010 ותמונת הבנייה | כמו ב-v0.1 |
| מה בפנים | ‏variant ‏ums9117 (‏GIC-400, טיק pike2, קונסולה על המסך ולוג ב-USB), ‏`lcd.cpp` (‏framebuffer), ‏`memdisk.cpp` (כונן C: עם הגופן), ‏`ldrex`/`strex` במקום SWP, ומעקב לוג (תהליכים, יציאות, שגיאות IPC) |
| הלוג | יוצא ב-USB ל-libc_server, ונשמר ב-`probes\symboot\log.txt` |

### ‏`ums9117-v0.1-bootstrap.rom`

| | |
|---|---|
| גודל | 2,834,432 בתים |
| md5 | `7b8dc62f6cade7f74ea84bf26fba0123` |
| sha256 | `fe6cc10d3defaa7eb4439fb2d374d68e3f64bf73b19e3c6f411f6bee6cbf2182` |
| נבנה מ | ‏FP_Symbian `663084e` (‏`build/boards/ums9117`), עם `sh build/build.sh ums9117` |
| ‏symbian-2010 | ‏`aed9b5cc761c7ea4dfad24b09b20e57289c91328`, והמקור בקומיטים הנעולים של `sources.lock` |
| תמונת בנייה | `ghcr.io/phorepoc/base@sha256:65ea2d646a312c0e42a95bf5b960ec77d903fc560472c810512f2692d3add4c5` |
| ‏bootstrap | `ums9117.s` עם `CFG_UmsStopBeforeKernel`. בקרנל עדיין ה-variant וה-drivers של Syborg, והוא לא מגיע אליהם |

**בנייה מחדש** לא תיתן קובץ זהה בית-בבית: ב-ROM נשמרים זמן הבנייה (‏`iTime`, היסט `0x80`) וסכום הביקורת (‏`iCheckSum`, היסט `0xA8`), ושניהם משתנים בכל בנייה (‏[`../build/README.md`](../build/README.md)).

## איך מריצים

1. מעתיקים את הקובץ ל-`probes\run\workdir\ums9117.rom` (הוא מחליף את מה שנמצא שם):
   ```powershell
   Copy-Item C:\Users\user\FP_Symbian\roms\ums9117-v0.1-bootstrap.rom C:\Users\user\FP_Symbian\probes\run\workdir\ums9117.rom
   ```
2. לחיצה כפולה על `probes\run\run_symboot.bat`. מוציאים ומחזירים סוללה, מחזיקים `*` ומחברים כבל.
3. אחרי הבדיקה: מוציאים כבל וסוללה. הטלפון לא חוזר לבד, ושום דבר לא נכתב לזיכרון הפנימי.

## רישיון

הקובץ מכיל קוד בינארי של Symbian מ-2010 (‏EPL-1.0), את ה-bootstrap שלנו (‏EPL-1.0, נגזר מ-Syborg) ואת התוספות של Phorepoc (‏EPL-2.0). קוד המקור של כל אלה זמין: ‏`build/boards/ums9117/` בריפו הזה, ‏`Phorepoc/symbian-2010` בקומיט שלמעלה, והחבילות ב-`sources.lock` שלו.
