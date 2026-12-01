# symprobe: התוצאות מה-Nokia 215 4G (2024)

הורץ ב-2026-11-24. הלוג המלא: `C:\Users\user\FP_Games\Nokia215_4G_2024\symprobe_log.txt`.

```
GICD_CTLR 0 TYPER 0000fc04
 lines=160 cpus=1 SecExt=1
GICD_IIDR 0100143b
PIDR2 0000002b -> GICv2
GICC_CTLR 0 IIDR 0102143b
GICH_VTR 90000003 LRs=4
GICV_IIDR 0102143b
CNTFRQ 0 Hz
CNTP_CTL 0 CNTKCTL 0
CNTPCT 0000000000000000 +0/100ms
SYSCNT 3245 +100/100ms
T40050000 @40050000 fault
MIDR 410fc075 MPIDR 80000f00
PFR1 00011011 GT=1
MMFR0 10101105 VMSA=5
CTR 84448003 CLIDR 0a200023
L2CTLR 00800000 cores=1
SCTLR 00c5387d ACTLR 00006040
TTBR0 80000049 TTBCR 0 DACR 00000057
```

## הפענוח

| שורה | פענוח | מה זה אומר ל-Symbian |
|---|---|---|
| `GICD_IIDR 0100143b`, ‏`PIDR2 2b` | יצרן ARM (‏`0x43b`), מוצר `0x01`, ‏GICv2 | **GIC-400 מאומת** ✅. ה-variant עם GICv2 של Phorepoc מתאים |
| `TYPER 0000fc04` | ‏160 קווי פסיקה, CPU interface אחד, ‏Security Extensions קיימות. ‏`LSPI=31` | מספיק בשביל כל ההתקנים (ה-SPI הגבוה ביותר שבשימוש הוא 57, כלומר ID 89) |
| `GICD_CTLR 0`, ‏`GICC_CTLR 0` | ה-GIC כבוי אחרי הטעינה | ה-variant מאתחל אותו מאפס. אין מה לשמור |
| `GICH_VTR 90000003` | ממשק וירטואלי קיים: 4 List Registers, ‏5 ביטים של עדיפות ו-5 של preemption | חשוב ל-hypervisor של FP_Games (שלב א3) ✅ |
| `CNTFRQ 0`, ‏`CNTPCT` תקוע ב-0 | הטיימר הכללי קיים במעבד (‏`GT=1`), אבל **המונה שלו לא רץ** | **אי אפשר להשתמש בטיימר הכללי.** ה-tick ייבנה על pike2, וזה שונה מ-Phorepoc ✅ |
| `SYSCNT +100/100ms` | מונה המערכת של 1 kHz רץ (‏3.2 שניות מאז האתחול) | מקור זמן אמין. מתאים ל-`NKern::TickCount` ולמדידות ✅ |
| `T40050000 fault` | קריאה מ-pike2 נכשלת. המיפוי תקין (‏`40000000` ממופה), ולכן הסיבה היא כנראה שהשעון שלו כבוי | צריך להדליק את השערים ב-AON_APB לפני כן, כמו ש-FPLinux עושה. בודקים ב-`symtick` |
| `MIDR 410fc075` | ‏Cortex-A7 ‏r0p5 | |
| `MPIDR 80000f00` | ‏Aff1 = ‏`0x0f`, ‏Aff0 = 0. ‏`U=0` | אם הקרנל קורא את מספר הליבה מ-MPIDR, צריך לקחת רק את Aff0 |
| `L2CTLR`: ‏cores=1 | ליבה אחת | קרנל **בלי SMP** ✅ |
| `MMFR0 ...5` | ‏VMSAv7 עם LPAE | ‏Symbian משתמשת בטבלאות של 32 ביט (short descriptors). זה נתמך |
| `CTR 84448003` | שורת D-cache של 64 בתים, ושורת I-cache של 32 בתים | ‏EKA2 צריכה לדעת את גודל השורה (ב-`cache_l1.inl`, או ב-CTR בזמן ריצה) |
| `CLIDR 0a200023` | ‏L1 נפרד ל-I ול-D, ‏L2 משותף. ‏LoC=2, ‏LoUU=1 | יש L2. ‏clean ל-PoC צריך לעבור על שתי הרמות (ב-A7 ה-L2 פנימי, ומנוהל דרך CP15) |
| `SCTLR 00c5387d` | ‏MMU, ‏cache ו-branch prediction פועלים, ‏`V=0` (וקטורים ב-VBAR) | ה-bootstrap של Symbian צריך לכבות את כל זה לפני שהוא בונה טבלאות משלו |
| `ACTLR 00006040` | ‏`SMP=1` (ביט 6) | ב-A7 עם ליבה אחת חייבים SMP=1 כדי שה-cache יהיה coherent. משאירים את זה ככה |
| `TTBR0 80000049`, ‏`DACR 57` | הטבלה של FPDoom ב-`80000000`, ‏domain 0 = manager | ‏16KB הראשונים של ה-RAM תפוסים בטבלה הזו. ה-bootstrap צריך לדלג עליהם, או להחליף אותם |
