# probes: אפליקציות בדיקה לטלפון

אפליקציות bare-metal קטנות שרצות על ה-215 דרך FPDoom (‏`spd_dump` ו-`libc_server`), כמו `cpuprobe` ב-FP_Games. הן לא כותבות לזיכרון הפנימי (NAND). ‏`symtick` ו-`symload` משנים זמנית מצב של המעבד וה-GIC, ומחזירים אותו בסוף.

## מה יש כאן

התיקייה עומדת בפני עצמה: הקוד, הכלים, קובצי ההרצה והלוגים.

| נתיב | מה | מקור ורישיון |
|---|---|---|
| `<name>/main.c` | קוד המקור של כל בדיקה | שלנו |
| `<name>/<name>.bin` | הבדיקה הבנויה, בדיוק זו שרצה על הטלפון | נבנה מ-`main.c` |
| `<name>/log.txt` | הלוג מהטלפון (ההרצה מ-2026-11-24) | הרצה חדשה דורסת אותו |
| `<name>/RESULTS.md` | פענוח הלוג, שורה אחרי שורה | |
| `common/` (‏`gfx.c`, ‏`gfx.h`, ‏`font8x16.h`) | ציור טקסט ומלבנים על ה-framebuffer | הועתק מ-`FP_Games/Cellular/apps/common` (קומיט `03120f2`). הגופן לקוח מ-fpmenu של FPDoom (‏public domain) |
| `build.sh` | סקריפט הבנייה (ב-WSL) | שלנו |
| `run/run_<name>.bat` | הרצה בלחיצה כפולה. טוען את `../<name>/<name>.bin` וכותב את הלוג ל-`../<name>/log.txt` | שלנו, ‏CRLF |
| `run/spd_dump.exe`, ‏`run/libusb-1.0.dll` | טעינה לטלפון במצב הורדה | ‏[spreadtrum_flash](https://github.com/ilyakurdyukov/spreadtrum_flash), ‏release `1.20260403` (‏Unlicense). ‏libusb ב-LGPL-2.1 |
| `run/t117_fdl1.bin` | ה-loader הראשון ב-RAM של T117 | אותו release של spreadtrum_flash (‏Unlicense) |
| `run/libc_server.exe` | השרת ב-PC שמדבר עם הבדיקה (‏printf, קבצים, המסך) | ‏FPDoom (‏public domain). הועתק מ-`FP_Games/Nokia215_4G_2024` |
| `run/workdir/keymap.bin`, ‏`pinmap.bin` | מפות המקשים והפינים של TA-1618 | מ-`t117_maps.7z`, זהות לחילוץ מה-PAC של הטלפון (‏FP_Games) |
| `tools-src/libc_server/` | קוד המקור של `libc_server` | ‏FPDoom בקומיט `0311a6d` (‏public domain, ‏`LICENSE`) |

**מה לא כאן:**
- **קוד המקור של `spd_dump`** לא נמצא בדיסק. הוא בריפו [spreadtrum_flash](https://github.com/ilyakurdyukov/spreadtrum_flash), תג `1.20260403`. כדי לצרף אותו צריך להוריד, ולכן זה מחכה לאישור.
- **ה-runtime של FPDoom** (‏`fpdoom/ums9117/`, ‏`fpdoom/fpdoom/`), שהבדיקות מקושרות אליו, לא הועתק לכאן. במקום זה הוא נעול לקומיט `0311a6d` ב-`build.sh`. נבדק שבנייה מעותק נקי של הקומיט הזה נותנת קבצים זהים בית-בבית לאלה שרצו על הטלפון.
- **הגרסה המדויקת של `libc_server.exe`** לא ידועה. הוא הגיע מ-FP_Games (‏2026-11-22), ולא נבנה כאן מ-`tools-src`.

## בנייה

ב-WSL:

```sh
cd /mnt/c/Users/user/FP_Symbian/probes
sh build.sh symprobe
```

‏`build.sh` משתמש ב-`common/` שכאן, ב-NDK 30 של Windows, ובעץ של FPDoom ב-`~/fpdoom_bt`. אם העץ חסר, הוא משוכפל ונעול לקומיט `0311a6d`. אם העץ נמצא בקומיט אחר, מוצגת אזהרה. התוצאה נכתבת ל-`probes/<name>/<name>.bin`. אם FP_Games קיים, היא מועתקת גם ל-`FP_Games/Nokia215_4G_2024/`.

**נבדק ב-2026-11-24:** בנייה מחדש של שלוש הבדיקות, מעותק נקי של FPDoom ב-`0311a6d` ועם `common/` המקומי, נתנה קבצים זהים בית-בבית לאלה שרצו על הטלפון. (בעץ `~/fpdoom_bt` יש שינוי מקומי ב-`ums9117/syscode.c`, הפונקציה `sys_display_reinit` מעבודת Libreturn. הבדיקות לא משתמשות בה, והיא לא נכנסת לבינארי.)

## הרצה

לחיצה כפולה על `probes\run\run_<name>.bat`. מוציאים ומחזירים סוללה, מחזיקים `*` ומחברים כבל. הלוג נכתב ל-`probes\<name>\log.txt`.

אותם קבצים קיימים גם ב-`C:\Users\user\FP_Games\Nokia215_4G_2024\run_<name>.bat`, ושם הלוג נשמר ב-`<name>_log.txt`.

## הבדיקות

| שם | שלב | מה הוא בודק | מצב |
|---|---|---|---|
| `symprobe` | ס2 | ‏GIC-400 (‏`GICD_TYPER`, ‏`PIDR2`, ‏GICH/GICV), הטיימר הכללי (‏`CNTFRQ`, והאם `CNTPCT` זז), מונה המערכת ו-pike2 של Spreadtrum, ו-ID registers של המעבד, ה-MMU וה-cache | **הורץ ב-2026-11-24** ✅. ‏[`symprobe/RESULTS.md`](symprobe/RESULTS.md) |
| `symtick` | ס2ב | השרשרת שה-tick של Symbian צריך: מדליק את השערים של pike2, מודד את הקצב שלו מול מונה המערכת, ומריץ אותו ב-100Hz עם פסיקה אמיתית דרך ה-GIC (‏ID 60) במשך שנייה | **הורץ ב-2026-11-24: `tick IRQ works`** ✅. ‏[`symtick/RESULTS.md`](symtick/RESULTS.md) |
| `symload` | ס3א | ההעברה ל-bootstrap: כיבוי ה-MMU, ה-caches וה-branch prediction של FPDoom. במצב הזה הבדיקה מציירת על המסך ועושה refresh, דורסת את טבלת הדפים של FPDoom (‏`80000000`, ‏16KB) בעותק של פונקציה קטנה ומריצה אותה משם, ובסוף מחזירה הכל | **הורץ ב-2026-11-24: `MMU-off handoff works`** ✅. ‏[`symload/RESULTS.md`](symload/RESULTS.md) |
| `symboot` | ס3ב | **הטוען של Symbian.** קורא את `workdir/ums9117.rom` מהמחשב ל-`83000000` (כשה-cache דלוק), בודק את התמונה, ואז מכבה MMU, ‏caches ו-branch prediction וקופץ ל-bootstrap. **לא חוזר ל-FPDoom** | **הורץ ב-2026-11-25: כל פסי ה-bootstrap הופיעו, כולל הירוק (MMU דלוק)** ✅. ‏[`symboot/RESULTS.md`](symboot/RESULTS.md). ‏`ums9117.rom` = ‏`build/out/ums9117/minigui.rom`, מוחרג מ-git |

### `symboot`: פרטים

- **הבדיקות לפני הקפיצה.** אם אחת מהן נכשלת, הוא לא קופץ, וכותב `NOT jumping`:
  - הגודל: לפחות 4KB, כפולה של 4, ומסתיים לפני `83F80000`, ה-framebuffer של ה-bootstrap.
  - סכום כל המילים של 32 ביט הוא 0. כך `rombuild.py` מחשב את `iCheckSum`.
  - המילה הראשונה היא פקודת branch של ARM: ‏`TheRomHeader` מתחיל ב-`b ResetEntry`.
  - ‏`iRomBase` = ‏`80000000`.
  - **ה-bootstrap הוא של ums9117:** הערך `CFG_HWVD` ‏`0x09117001` מופיע ב-8KB הראשונים. ROM של Syborg היה כותב לכתובות של Syborg כשה-MMU כבוי, ולכן הוא נדחה.
- **הקפיצה** (‏`mmu_off_jump`) היא אותו רצף כמו `mmu_off_call` של `symload`, בלי החזרה. נבדק בפירוק: ‏R0 = ‏`0x83000000` לפני הקריאה, והשגרה נגמרת ב-`bx r10`.
- **ה-GIC לא נוגע:** ‏FPDoom לא מדליק אותו (‏`symprobe`: ‏`GICD_CTLR = 0`), והפסיקות נשארות חסומות עד ה-bootstrap.
- **המסך:** ‏`symboot` לא מכין אותו. ה-bootstrap מגדיר ל-LCDC את ה-framebuffer שלו בעצמו. צריך `--rotate 0`, כמו בקובץ ההרצה.
- **הזיכרון:** ה-`malloc` של FPDoom הוא first-fit מלמטה, ולכן ההקצאות הקטנות שלו נשארות סמוך ל-`801xxxxx`. ‏`symboot` בודק את זה ועוצר אם ה-framebuffer שלו מגיע ל-`83000000`.
- ‏**watchdog:** אין. ‏FPDoom מדליק אותו רק ב-`sys_exit` (‏`syscode.c:778`), ולכן ה-bootstrap יכול לעצור בלי שהטלפון יופעל מחדש.
- **מה רואים:** קודם את הבדיקות ואת "Jumping to 83000000". אחרי 1.5 שניות המסך מתחלף לפסי הצבע של ה-bootstrap (‏[`../docs/bootstrap-design.md`](../docs/bootstrap-design.md), סעיף 5). **הלוג נעצר ב-`symboot: jumping`**, כי אחרי הקפיצה אין יותר USB. מה שקרה אחר כך רואים רק על המסך.

בכל תיקייה יש `log.txt`, עותק של הלוג מהטלפון. המקור נמצא ב-`FP_Games/Nokia215_4G_2024/<name>_log.txt`, וב-FP_Games הוא מוחרג מ-git.

### `symload`: פרטים

- **מה רואים על המסך:** פס צהוב עם הכיתוב `MMU OFF`, למשך 1.5 שניות. אחריו פס סגול עם `ran from 80001000`, שאותו צייר הקוד שהועתק לכתובת הזו. בסוף מופיעות שורות התוצאה, ומוסתרות למעלה בשורות של לפני.
- **סדר הכיבוי** (‏`mmu_off_call`, באסמבלי): שמירת הרגיסטרים על המחסנית בזמן שה-cache עוד דלוק, ניקוי מלא (‏L1 ו-L2, לפי CLIDR), כיבוי `SCTLR.C`, ניקוי נוסף **בלי לגעת במחסנית**, ורק אחר כך כיבוי `M`, ‏`I` ו-`Z`. הסדר הזה מונע מצב שבו שורת cache ישנה ומלוכלכת נכתבת מעל המחסנית.
- **הגנה:** כשה-MMU כבוי כל הזיכרון Strongly-ordered, ולכן גישה לא מיושרת גורמת ל-abort. ה-handler רושם את `DFAR`/`DFSR`/`PC`, מדליק את ה-MMU ומנסה שוב, כך שהטלפון לא נתקע. אם זה קרה, הלוג מראה איפה.
- הפסיקות חסומות לכ-3.5 שניות. בזמן הזה `libc_server` לא מקבל כלום, וזה תקין.
- **מה לחפש בלוג:** בסוף צריכה להופיע השורה `RESULT: MMU-off handoff works`. השורה `loop: on N ms, off M ms` מראה כמה איטי המעבד בלי cache. אם יש `aborts`, הכתובת מראה איזו גישה נכשלה.
- **נבדק במחשב:** נבנה בלי אזהרות. ב-disassembly התוצאה נשמרת ב-`r11` ושורדת את הניקוי, המחסנית לא משמשת בזמן שה-cache כבוי, הקוד שמועתק בלתי תלוי במיקום (‏`sub r0, pc, #20` מחזיר את הכתובת שלו), ולכל הכתובות המוחלטות יש relocation. בבדיקה העצמית נמצאו ותוקנו שני באגים: התוצאה נשמרה ב-`r4`, שהניקוי דורס, ו-`sys_wait_refresh` היה נתקע אחרי refresh ידני.
- **הערה על FPDoom:** בלולאת הניקוי של FPDoom (‏`asmcode.s`) מספר ה-ways נקרא מביט 2 של `CCSIDR`, ולא מביט 3. בגלל זה הלולאה עוברת על יותר ways מהנדרש ועם shift אחר, אבל עדיין מכסה את כולם. ב-`symload` הקריאה נעשית מביט 3, כמו שצריך.

### `symtick`: פרטים

שלושה שלבים. כל אחד מהם מוצג על המסך:
- **A, שערים:** קורא את `EB0`, ‏`RTC_EB` ו-`CLK_EB0` ב-AON_APB, מנסה לקרוא את הטיימר (צפוי `fault`), ומדליק את השערים כמו FPLinux (כתיבה לכתובת `+0x1000`). אחר כך קורא שוב. אם הקריאה עדיין נכשלת, הבדיקה נעצרת.
- **B, polling:** מודד את הקצב של הטיימר מול מונה המערכת (צפוי בערך 32768Hz), ובודק שהביט `INT_RAW` עולה אחרי כ-100ms.
- **C, פסיקה:** שומר את מצב ה-GIC, מכבה את כל הפסיקות חוץ מ-ID 60 (‏Group 0, ‏Secure, עדיפות `a0`, ‏level), מגדיר מחסנית למצב IRQ, ומריץ את הטיימר ב-100Hz במשך 1000ms עם `cpsie i`. בסוף מחזיר הכל למצב הקודם.

**מה לחפש בלוג:** בסוף צריכה להופיע השורה `RESULT: tick IRQ works`, עם `ticks` בין 90 ל-110. אם השורה לא מופיעה, השורות `pend`/`act`/`hppir` מראות איפה השרשרת נעצרה: הטיימר, ה-distributor או ה-CPU interface.

**נבדק במחשב:** ב-disassembly טבלת הווקטורים מיושרת, ה-IRQ חוזר עם `subs pc, lr, #4`, והכתובת של `irq_c` עוברת relocation (‏`R_ARM_RELATIVE`). נמצא ותוקן באג: הקומפיילר שם את ערך המחסנית ב-`lr`, ש-banked במצב IRQ. לכן `irq_stack_set` נכתבה מחדש באסמבלי עם רגיסטרים קבועים.

### `symprobe`: פרטים

- ‏FPDoom לא ממפה שום דבר מתחת ל-`20000000`, וה-GIC נמצא ב-`12001000`. לכן הבדיקה כותבת זמנית section אחד (‏`12000000`, ‏strongly ordered) לטבלת הדפים של FPDoom, ואחרי הקריאה מחזירה את הערך הקודם.
- כל גישה מוגנת בטבלת וקטורים זמנית, כמו ב-cpuprobe. ‏UNDEFINED או data abort לא מפילים את הטלפון: מוצג `fault`, והבדיקה ממשיכה.
- במסך נכנסות כ-17 שורות. לכן ה-GIC מוצג ראשון, אחריו הטיימרים ובסוף המעבד. **הלוג המלא נמצא ב-`symprobe_log.txt`**.
- נבדק במחשב: הקוד נבנה בלי אזהרות, וב-disassembly טבלת הווקטורים מיושרת ל-32 בתים וה-abort חוזר לפקודה הבאה.

**מה לחפש בלוג:**

| שורה | מה היא אומרת |
|---|---|
| `PIDR2 ... -> GICv2` | שה-GIC הוא GICv2, ושה-variant של Phorepoc מתאים |
| `lines=...` | כמה פסיקות יש. לפי FPLinux אמורות להיות לפחות 64 (‏SPI 57 בשימוש) |
| `GICH_VTR ... LRs=` | יש ממשק וירטואלי. חשוב גם ל-hypervisor של FP_Games (‏א3) |
| `CNTFRQ` ו-`CNTPCT +N/100ms` | אם N גדול מ-0, הטיימר הכללי רץ ואפשר לעבוד כמו ב-Phorepoc. אם 0, עובדים עם pike2 |
| `SYSCNT ... +100/100ms` | מונה המערכת של 1 kHz עובד (צפוי כ-100) |
