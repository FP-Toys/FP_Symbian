# symload: התוצאות מה-Nokia 215 4G (2024)

הורץ ב-2026-11-24. **התוצאה: `RESULT: MMU-off handoff works`** ✅. הלוג המלא נמצא ב-[`log.txt`](log.txt). על המסך הופיעו הפס הצהוב (`MMU OFF`) והפס הסגול (`ran from 80001000`).

```
main 80102be9 fb 8010d9a0
sp 800fffc8 bss 80107de0
SCTLR on  00c5387d
SCTLR off 00c52878 M=0 C=0
SCTLR back 00c5387d
loop: on 3 ms, off 115 ms
LCD refresh (MMU off): ok
stub ran at 80001000
stub fill ok, TTB restored
aborts 0
RESULT: MMU-off handoff works
```

## הפענוח

| שורה | פענוח | מה זה אומר ל-Symbian |
|---|---|---|
| `SCTLR off 00c52878` | הביטים M, ‏C, ‏Z ו-I (‏0, 2, 11, 12) כבויים. כל השאר נשאר כמו שהיה | ✅ ה-bootstrap של Symbian יקבל את המעבד במצב שהוא מצפה לו |
| `SCTLR back 00c5387d` | אחרי החזרה הערך זהה למקורי, ו-FPDoom ו-libc_server המשיכו לעבוד | הכיבוי וההדלקה מחדש בטוחים. אפשר לחזור ל-FPDoom אם ה-bootstrap נכשל מוקדם |
| `LCD refresh (MMU off): ok` | ‏LCDC וה-SPI של המסך עובדים גם כשה-MMU כבוי | ✅ אפשר לצייר "סימני חיים" כבר בתוך ה-bootstrap, לפני שיש טבלאות דפים |
| `stub ran at 80001000`, ‏`fill ok` | קוד שהועתק לתחילת ה-RAM (מעל הטבלה של FPDoom) רץ משם, וכתב בדיוק את מה שהיה צריך | ✅ אפשר לדרוס את תחילת ה-RAM ולקפוץ לשם |
| `TTB restored`, ‏`aborts 0` | אין אף גישה לא מיושרת בקוד שרץ בלי MMU (כולל `gfx_fill`, ‏`gfx_text` ו-`sys_start_refresh` של FPDoom) | הקוד של FPDoom בטוח לשימוש גם כשה-MMU כבוי |
| `loop: on 3 ms, off 115 ms` | ‏**בלי cache המעבד איטי פי 38 בערך** | **השלכה חשובה:** את תמונת ה-ROM מעתיקים למקום כש-MMU ו-cache **עוד דלוקים** (בתוך `symload`/הטוען), ורק אחר כך מכבים וקופצים. ה-bootstrap צריך להדליק cache כמה שיותר מהר |
| `main 801...`, ‏`bss 80107de0`, ‏`fb 8010d9a0` | תמונת FPDoom נמצאת ב-`80100000` ומעלה, וה-heap ממשיך משם (‏66MB, עד `84000000`) | |
| `sp 800fffc8` | **המחסנית של FPDoom נמצאת מתחת ל-`80100000`** | מפת ה-RAM בזמן הטעינה: `80000000`–`80004000` טבלת FPDoom, ‏`800xxxxx`–`80100000` המחסנית, ‏`80100000` והלאה התמונה וה-heap. הטוען צריך לשים את תמונת ה-ROM ב-heap, ולהזיז אותה רק אחרי שהוא מפסיק להשתמש במחסנית של FPDoom |
