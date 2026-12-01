# NeoSymbian: מה נלקח, מאיפה ובאיזה רישיון

[NeoSymbian](https://github.com/NeoSymbian) פתרו את רוב הבעיות של העלאת הממשק הקלאסי של S60. ב-2026-11-29 המשתמש החליט לממש לפי הפתרונות שלהם, ולהסיר את העקיפות שלנו שיש להן פתרון אצלם (`docs/scan/sources-2026-11-29.md`).

התיקייה הזו מכילה את הקבצים שלהם כמו שהם, בלי שום שינוי, לתיעוד ולהשוואה. הבנייה משתמשת בגרסאות שבשכבת הממשק (`build/layers/ui`).

| קובץ כאן | המקור | רישיון |
|---|---|---|
| `tools/crml2txt.py` | `NeoSymbian/build` @ cb958a2, ‏`tools/crml2txt.py` | ‏Apache-2.0 (כותרת SPDX). הגרסה שלנו, עם רשימת קבצים ונתיבים אחרים: `build/layers/ui/crml2txt.py` |
| `tools/mif.py` | `NeoSymbian/legacy` @ 8aece84, ‏`tools/mif.py` | ‏Apache-2.0 |
| `tools/skin_gen.py` | `NeoSymbian/legacy` @ 8aece84, ‏`tools/skin_gen.py` | ‏Apache-2.0 |
| `ref/legacy-components.py`, ‏`ref/build-steps.sh` | `legacy` @ 8aece84, ‏`build` @ cb958a2 | ‏Apache-2.0 / ‏EPL-1.0. לעיון בלבד |
| `patches/01`–`13` | 13 קומיטים במזלגים `oss.FCL.sf.mw.classicui`, ‏`uiresources`, ‏`appsupport` (שמות הקבצים כוללים את הקומיט) | הקבצים של נוקיה ששינו מסומנים אצלם `SPDX-License-Identifier: EPL-2.0 (changed by the NeoSymbian Authors)`. קובץ חדש (`AknBmpFormatHandler.*`) ב-Apache-2.0 |
| `LICENSE-legacy` | `legacy/LICENSE` | ‏Apache-2.0 |
| `LICENSE-build` | `build/LICENSE` | ‏EPL-1.0 |

**התיקונים בבנייה:** ‏`build/layers/ui/patches_neosymbian/<חבילה>.patch`, אחד לכל חבילה. הם מיוצרים מ-13 הקומיטים, מהגרסה הנקייה שלנו לגרסה הסופית. `build/layers/ui/neopatch.py` מחיל אותם בכל בנייה, על עותק נקי.

**שלושה הבדלים מהקומיטים המקוריים.** NeoSymbian עובדים על ענף RCL_3, ואנחנו על גרסת 2010:
- **קטעים שהוסרו:** הם מסירים קוד של ALF או של נגן קובצי הצליל, שלא קיים בגרסה שלנו (`AknClearer.cpp`, ‏`AknCapServerEntry.h`, וקטע אחד ב-`eikkeysoundserver.cpp`).
- **קטעים שהותאמו ידנית, באותו נוסח:** המעקב אחרי שרת ההתראות ב-`EIKSRVUI.CPP::HandleThreadExitL`, והסרת שרשור זיכרון הנמוך ב-`AknCapServerEntry.cpp`.
- **הקומיט 4d3016f (המאגר 2001844B):** לא נלקח. המאגר מיוצר אצלנו מקובץ התצורה המקורי, דרך `crml2txt.py`.

**רישיונות:**
- EPL-1.0, סעיף 7, מתיר להשתמש בקוד של נוקיה לפי גרסה מאוחרת יותר של הרישיון. לכן הקבצים ש-NeoSymbian שינו ומסומנים EPL-2.0 נשארים ב-EPL-2.0 בבנייה שלנו.
- הקבצים ב-Apache-2.0 נשארים ב-Apache-2.0, עם הכותרת שלהם. העותק של הרישיון: `build/layers/ui/LICENSE-Apache-2.0-NeoSymbian`.

## השלב השני: התצורה מ-21 בנובמבר (2026-11-29, ערב)

אחרי ההחלטה על ממשק משלנו (‏`README.md` הראשי, סעיף 8.2), עברנו לתצורה של NeoSymbian מ-21 בנובמבר: ‏`build@c6c1fe2` ו-`legacy@e7b00bb`. זו הנקודה האחרונה לפני שהם עברו ל-ARMv8 (‏`US2`, ‏`50cf33c`). באותה נקודה Avkon אצלם עוד רץ על Syborg, ב-ARMv5, כמונו.

| קובץ כאן | המקור | מה נעשה בו בבנייה | רישיון |
|---|---|---|---|
| `patches/build-f464fbd-emitter-toolchain.patch` | `build`: ‏f464fbd, ‏a4a54ed, ‏0c18b9d, ‏bfc3f64, ‏60b392c, ‏14d272e | ‏`build/layers/ui/patches_neosymbian/build-emitter-toolchain.patch`: רכיבי `stub`, ‏`c_sources`, ‏`cxx_runtime`, ‏`export_archives`, טבלאות unwind, ו-`rom_args.py` לרכיבי stub. **התוספת שלנו באותו קובץ:** ‏`-D__MARM_INTERWORK__` ב-symcc (‏README שם) | ‏EPL-1.0 |
| `patches/kernel-e65d68812.patch`, ‏`patches/kernel-3bc924619.patch` | המזלג שלהם של `oss.FCL.sf.os.kernelhwsrv` | ‏`oss.FCL.sf.os.kernelhwsrv.patch`: ‏euser זורק `XLeaveException`, כך ש-TRAP של אפליקציה ישנה (‏C++ catch) תופס leave. גם `sf_lepoc.cpp` (מחסנית מינימלית) | ‏EPL-2.0 בקבצים ששונו |
| `compsupp_gcce/` | `legacy` | ‏`drtaeabi.dll` ו-`dfpaeabi.dll` מ-libgcc ומ-libsupc++, באורדינלים של RVCT. אפליקציות RVCT מייבאות אותן | ‏Apache-2.0 |
| `tools/sis.py` | `legacy` | ‏`build/layers/ui/sis_rom.py` (פריסת `.sis` ל-Z:), ‏`uidcheck.py`, ו-`romcheck` אחרי שלב התמונה | ‏Apache-2.0 |
| `ref/legacy-components.py` | `legacy@e7b00bb`, ‏`components.py` | ‏`build/layers/ui/components_neo.py`: ‏81 רכיבים, פחות מה שהוצא (מחסנית התקשורת, ‏OpenVG, ‏backend, ‏libc, ‏svgengine). ‏imageprocessorperf נכנס לתוך imageconversion | ‏Apache-2.0 |
| (לא בתיקייה) | `build@c6c1fe2`, ‏`src/oss.FCL.sf.mw.inputmethods` | המראה של Symbian Foundation, ‏Revision 201045. ממנה ‏`inputmethods` שלנו (‏`build/sources-ui.lock`), כי בזו של Phorepoc אין את AknFep | ‏EPL-1.0 (נוקיה) |

**מה לא לקחנו:** את `neoui` (הממשק שלהם ב-Rust) ואת `LEGACY.EXE`, שמריץ את Avkon כ"אורח" בתוך neoui. אצלנו ‏Avkon רץ על שרת החלונות של 2010, ומעליו מסך הבית שלנו.

**מה הם לא עשו, ועשינו בעצמנו:** אפליקציות Thumb של RVCT (ממצא 9 ביומן, המשך 50), ‏sendui ו-sendas2 אמיתיים (‏`apps/sendsubst`), ההמרה של סמלי SVG בחבילות ל-NBMP (‏`sis_rom.py`), ‏`rt_2_2.zip` (‏drtrvct2_2, ‏dfprvct2_2), מסך הבית, והמיפוי של AknFep (‏`docs/ui-aknfep-map.md`). הם בנו רק את קובצי המשאבים של AknFep.
