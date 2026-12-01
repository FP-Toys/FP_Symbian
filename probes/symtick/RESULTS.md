# symtick: התוצאות מה-Nokia 215 4G (2024)

הורץ ב-2026-11-24. **התוצאה: `RESULT: tick IRQ works`** ✅. הלוג המלא: `C:\Users\user\FP_Games\Nokia215_4G_2024\symtick_log.txt`.

```
EB0 f411e500 RTC 000380ff
CLK_EB0 0003f300
TMR_CTL before: fault 0
gates on: f411ed00 000380ff 0003fb00
TMR_CTL after: ok 0
VALUE 00000000->fffff335
rate 32750 Hz (3275 in 100 ms)
INT 7 after 101 ms (want ~100)
en 0000ffff 00000000 00000000
ticks 99 in 1000 ms (want ~100)
other 0 last IAR 3c
pend 00080000 act 00000000 hppir 3ff
RESULT: tick IRQ works
```

## הפענוח

| שורה | פענוח | מה זה אומר ל-baseport |
|---|---|---|
| `EB0 ...e500` → `...ed00`, ‏`CLK_EB0 ...f300` → `...fb00` | אחרי הטעינה כבויים שני ביטים: **`EB0` ביט 11** ו-**`CLK_EB0` ביט 11**. ביט 10 ב-`EB0` והביטים 3–4 ב-`RTC_EB` כבר דלוקים | ה-variant חייב לכתוב `0x800` ל-`402e1000` ול-`402e1134` לפני שהוא נוגע בטיימר. אחרת יש data abort |
| `TMR_CTL before: fault` → `after: ok` | ההשערה אוששה: ה-abort נגרם משער כבוי, לא מהמיפוי | |
| `rate 32750 Hz` | ‏32768Hz, בתוך דיוק המדידה (מונה של 1ms) | ‏tick של 1ms ‏(`NKern` ב-Symbian מצפה בדרך כלל ל-1ms): ‏`LOAD = 33`, וזה נותן 1.007ms. אפשר גם לפצות בתוכנה |
| `VALUE 00000000->...` | הקריאה הראשונה, פחות מ-1ms אחרי ההפעלה, עוד החזירה 0. אחר כך המונה ספר כרגיל מ-`ffffffff` | **מלכודת:** הערך של `LOAD` עובר לתחום השעון של 32kHz באיחור של כמה מחזורים. לא סומכים על `VALUE` מיד אחרי ההפעלה |
| `INT 7` | ‏`EN` + ‏`RAW` + ‏`MASKED` | ‏`INT_CLR` (ביט 3) מנקה את הפסיקה, כמו ב-Linux |
| `en 0000ffff` | ה-SGIs ‏(0–15) מופעלים, וכל ה-SPIs כבויים | ב-GIC-400 זה הערך הרגיל אחרי reset |
| `ticks 99 in 1000 ms`, ‏`last IAR 3c`, ‏`other 0` | ‏ID 60 מגיע כ-IRQ, ‏Group 0 ב-Secure, בלי פסיקות זרות | **השרשרת המלאה עובדת:** pike2 → ‏GICD → ‏GICC → ‏IRQ → ‏handler → ‏EOI ✅ |
| `pend 00080000` | ‏**ID 51** (‏SPI 19) תלוי, אבל לא מופעל | לא ידוע מה זה. ההשערה: ה-LCDC, כי FPDoom מדליק את `irq.en` שלו. כשה-variant יפעיל את ה-GIC, הוא צריך לנקות את כל ה-pending (‏`ICPENDR`) ולהפעיל רק את מה שיש לו handler בשבילו |

## מה זה נותן

כל מה שה-tick של EKA2 צריך כבר נבדק על הטלפון: מקור הפסיקה, ההגדרה של ה-GIC, הכניסה ל-IRQ והחזרה ממנה. הקוד של `irq_c` ו-`t_irq` ב-`main.c` הוא בדיוק השלד של ה-ISR ב-variant (שלב ס4).
