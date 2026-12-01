# build: בניית ROM של Symbian ללוח שאנחנו בוחרים

מערכת הבנייה של הפורט (משימה 2.2 ב-[`../docs/next-steps.md`](../docs/next-steps.md)). היא מריצה את הבנייה של `Phorepoc/symbian-2010` כמו שהיא, אבל עם קובצי לוח (bootstrap) שאנחנו בוחרים. ל-`~/symbian-2010` היא לא נוגעת.

## שימוש

ב-WSL, מתוך `FP_Symbian`:

```sh
sh build/build.sh <board>                  # בונה build/out/<board>/minigui.rom ו-c_drive.img
sh build/run.sh <board> [MB] [c-drive]     # מאתחל ב-QEMU Syborg, מקליד dir, ושומר צילום מסך
FULL=1 sh build/build.sh <board>           # בנייה מאפס
```

בנייה ראשונה של לוח חדש לוקחת כ-2.5 דקות, כולל העתקת 2.7GB של מקור ל-volume. הרצה לוקחת כ-90 שניות. התוצאות נשמרות ב-`build/out/` (מוחרג מ-git):
- ‏`build/out/<board>/`: ‏`minigui.rom`, ‏`c_drive.img`, ‏`log/` ו-`board.env`.
- ‏`build/out/<board>/run-<MB>mb/`: ‏`fb.png`, ‏`serial.log` ו-`qemu-monitor.log`.

## איך זה עובד

| קובץ | תפקיד |
|---|---|
| `build.sh` | מריץ את תמונת הבנייה (`ghcr.io/phorepoc/base`, נעולה ל-digest). ‏`~/symbian-2010` ממופה **לקריאה בלבד**, ולכל לוח יש volume משלו (‏`fpsymbian-<board>`) |
| `build-in-container.sh` | כמו `scripts/build-in-container.sh` של symbian-2010: מעתיק את המקור ואת הסקריפטים של Phorepoc ל-volume. אחר כך מריץ את `boards/<board>/prepare.sh`, ומשנה **שתי שורות** בעותק של `tools/armasm2gas/build_bootstrap.sh`: ‏`QB` ו-`PSL` נלקחים ממשתני סביבה. כל שינוי נבדק, והבנייה נעצרת אם השורה לא נמצאה בדיוק פעם אחת |
| `boards/<board>/prepare.sh` | מכין את קובצי הלוח ב-`/build/board/` וכותב `board.env` (‏`QB`, ‏`PSL`) |
| `boards/<board>/patch.sh` | אופציונלי. רץ אחרי ההעתקה, ומשנה את העותקים של הסקריפטים של Phorepoc ב-volume. ב-`ums9117` הוא מחליף את `kernel/link_ekern.sh` ומשנה שמות ב-`build_rom.sh` |
| `run.sh`, ‏`run-in-qemu.sh` | אותו דבר כמו `boot.sh` ו-`run-syborg` של symbian-2010, עם גודל RAM כפרמטר (ב-`run-syborg` מקודד `-m 128`). צריך `vsyscall=emulate` |
| `tools/mkfat12.py` | בונה תמונת FAT12 קטנה ודטרמיניסטית לכונן C: (‏1MB במקום 64MB) |

## הלוחות

| לוח | מה | מצב |
|---|---|---|
| `syborg` | ‏Syborg המקורי, בלי שינוי. בדיקת ביקורת למערכת הבנייה | ✅ ה-ROM זהה לזה של `~/symbian-2010/build.sh`, חוץ מ-`iTime` (‏`0x80`) ו-`iCheckSum` (‏`0xA8`), שמשתנים בכל בנייה |
| `syborg64` | ‏Syborg עם `KHwRamSizeMb = 64` (במקום 512), כמו ה-215 | ✅ ‏eshell עולה ב-QEMU עם `-m 64`. ההבדל מ-`syborg` הוא 4 בתים ב-bootstrap (‏`0x1b10`, ‏`0x1c14`) |
| `syborg32` | ‏Syborg עם 32MB. לא יעד, אלא מדידה של המרווח | ✅ ‏eshell עולה גם ב-32MB |
| `ums9117` | ה-215. ה-bootstrap (‏`ums9117.s`, ‏`ums9117.inc` ו-`config.inc`) וה-variant בקרנל (‏`specific/`: ‏GIC-400, ‏tick על pike2, וקונסולה במסך) הם שלנו, ברישיון EPL-1.0, ונגזרים מ-Syborg. ‏`patch.sh` מתקין את `kernel/link_ekern.sh` שלנו (בלי ה-drivers של Syborg) ואת עותק ה-seam, ומשנה את שמות ה-exports ב-`build_rom.sh`. הפירוט ב-[`../docs/variant-design.md`](../docs/variant-design.md) | ‏bootstrap: ✅ רץ על הטלפון (‏v0.1, ‏[`../roms/`](../roms/README.md)). ‏variant: ✅ נבנה (בקרנל אין אף סמל של Syborg) ואומת בפירוק. עוד לא רץ |

## כונן C:

ב-ROM של minigui, הכונן C: מכיל רק גופן (‏`Resource/Fonts/ceurope.gdr`, ‏31KB), כי ב-ROM יש באג ביישור של גופנים. ‏`mkfat.py` של symbian-2010 כותב FAT16 עם clusters של 2KB, ולכן התמונה הקטנה ביותר שלו היא כ-8MB. ‏`tools/mkfat12.py` כותב FAT12 בגודל 1MB:

```sh
python3 build/tools/mkfat12.py build/out/cdrive/c_small.img \
  "Resource/Fonts/ceurope.gdr=$HOME/symbian-2010/src/oss.FCL.sf.os.graphics/graphicstest/uibench/data/CEUROPE.GDR"
sh build/run.sh syborg64c 64 build/out/cdrive/c_small.img   # syborg64c = עותק של build/out/syborg64
```

**למה FAT12 מותר:** ב-`fat_table.cpp` (‏`CFatTable::NewL`) מוגבל ל-FAT16 רק כונן שמצהיר `EMediaRam`. כל סוג מדיה אחר מקבל `CAtaFatTable`, שתומך ב-FAT12. ‏`syborg_mednvmemory.cpp:361` מצהיר `EMediaHardDisk`, ולכן גם הדרייבר של ה-215 (משימה 4.3), שמבוסס עליו, צריך להצהיר כך ולא `EMediaRam`.

**נבדק ✅:** ‏eshell עולה עם 64MB ועם `c_small.img` (‏[`../docs/s0b-64mb-c1mb.png`](../docs/s0b-64mb-c1mb.png)). התאריך של `RESOURCE` ב-`dir` הוא `24/11/2026 12:00:00`, הזמן הקבוע של `mkfat12.py`, כלומר זו התמונה שלנו. הטקסט על המסך מצויר בגופן מהכונן הזה.
