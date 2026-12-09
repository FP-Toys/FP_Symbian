// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fppdftext.h -- fppdf's text (2026-12-09), included by fppdfdoc.h after the syntax helpers:
//   - CPdfFont: a font's codes to Unicode: ToUnicode CMaps (bfchar, bfrange with arrays, several characters, code
//     spaces of 1 to 4 bytes), Type0 fonts (Identity-H/V, UCS2/UTF16 CMaps, embedded CMaps' code spaces), simple
//     fonts' encodings (WinAnsi, MacRoman, Standard) with /Differences (glyph names: uniXXXX, uXXXX, afii57664..,
//     the AGL's Hebrew and Latin-1 names), and the glyphs' widths (/Widths, /W, /DW)
//   - CTextLines: the runs of text of a line, placed by x: sorted by x, a space where there is a gap, and a line that
//     has right-to-left text turned from the PDF's visual order (left to right, as drawn) to logical order
// Not read: CID fonts without ToUnicode and without a Unicode CMap (their codes are glyph ids: nothing is shown),
// embedded fonts' own cmaps, ActualText, vertical writing.
#ifndef FPPDFTEXT_H
#define FPPDFTEXT_H

namespace FpPdf
{
// generated (glyph names to Unicode): Latin-1/WinAnsi names, the Hebrew letters (afii57664.. and AGL names),
// Hebrew points; single letters and digits by rule in the code
struct TGlyphName { const char* iName; TUint16 iUni; };
static const TGlyphName KGlyphNames[] =
	{
	{ "AE", 0x00C6 }, { "Aacute", 0x00C1 }, { "Abreve", 0x0102 }, { "Acircumflex", 0x00C2 }, { "Adieresis", 0x00C4 },
	{ "Agrave", 0x00C0 }, { "Amacron", 0x0100 }, { "Aogonek", 0x0104 }, { "Aring", 0x00C5 }, { "Atilde", 0x00C3 },
	{ "Cacute", 0x0106 }, { "Ccaron", 0x010C }, { "Ccedilla", 0x00C7 }, { "Ccircumflex", 0x0108 },
	{ "Cdotaccent", 0x010A }, { "Dcaron", 0x010E }, { "Delta", 0x2206 }, { "Dslash", 0x0110 }, { "Eacute", 0x00C9 },
	{ "Ebreve", 0x0114 }, { "Ecaron", 0x011A }, { "Ecircumflex", 0x00CA }, { "Edieresis", 0x00CB },
	{ "Edotaccent", 0x0116 }, { "Egrave", 0x00C8 }, { "Emacron", 0x0112 }, { "Eogonek", 0x0118 }, { "Eth", 0x00D0 },
	{ "Euro", 0x20AC }, { "Gbreve", 0x011E }, { "Gcedilla", 0x0122 }, { "Gcircumflex", 0x011C },
	{ "Gdotaccent", 0x0120 }, { "Hcircumflex", 0x0124 }, { "Hslash", 0x0126 }, { "Iacute", 0x00CD },
	{ "Ibreve", 0x012C }, { "Icircumflex", 0x00CE }, { "Idieresis", 0x00CF }, { "Idotaccent", 0x0130 },
	{ "Igrave", 0x00CC }, { "Imacron", 0x012A }, { "Iogonek", 0x012E }, { "Itilde", 0x0128 }, { "Jcircumflex", 0x0134 },
	{ "Kcedilla", 0x0136 }, { "Lacute", 0x0139 }, { "Lcaron", 0x013D }, { "Lcedilla", 0x013B },
	{ "Lmiddledot", 0x013F }, { "Lslash", 0x0141 }, { "Nacute", 0x0143 }, { "Ncaron", 0x0147 }, { "Ncedilla", 0x0145 },
	{ "Ntilde", 0x00D1 }, { "OE", 0x0152 }, { "Oacute", 0x00D3 }, { "Obreve", 0x014E }, { "Ocircumflex", 0x00D4 },
	{ "Odieresis", 0x00D6 }, { "Ograve", 0x00D2 }, { "Ohungarumlaut", 0x0150 }, { "Omacron", 0x014C },
	{ "Omega", 0x03A9 }, { "Oslash", 0x00D8 }, { "Otilde", 0x00D5 }, { "Racute", 0x0154 }, { "Rcaron", 0x0158 },
	{ "Rcedilla", 0x0156 }, { "Sacute", 0x015A }, { "Scaron", 0x0160 }, { "Scedilla", 0x015E },
	{ "Scircumflex", 0x015C }, { "Tcaron", 0x0164 }, { "Tcedilla", 0x0162 }, { "Thorn", 0x00DE }, { "Tslash", 0x0166 },
	{ "Uacute", 0x00DA }, { "Ubreve", 0x016C }, { "Ucircumflex", 0x00DB }, { "Udieresis", 0x00DC },
	{ "Ugrave", 0x00D9 }, { "Uhungarumlaut", 0x0170 }, { "Umacron", 0x016A }, { "Uogonek", 0x0172 },
	{ "Uring", 0x016E }, { "Utilde", 0x0168 }, { "Wcircumflex", 0x0174 }, { "Yacute", 0x00DD },
	{ "Ycircumflex", 0x0176 }, { "Ydieresis", 0x0178 }, { "Zacute", 0x0179 }, { "Zcaron", 0x017D },
	{ "Zdotaccent", 0x017B }, { "aacute", 0x00E1 }, { "abreve", 0x0103 }, { "acircumflex", 0x00E2 },
	{ "acute", 0x00B4 }, { "adieresis", 0x00E4 }, { "ae", 0x00E6 }, { "afii299", 0x200E }, { "afii300", 0x200F },
	{ "afii301", 0x200D }, { "afii57636", 0x20AA }, { "afii57645", 0x05BE }, { "afii57658", 0x05C3 },
	{ "afii57664", 0x05D0 }, { "afii57665", 0x05D1 }, { "afii57666", 0x05D2 }, { "afii57667", 0x05D3 },
	{ "afii57668", 0x05D4 }, { "afii57669", 0x05D5 }, { "afii57670", 0x05D6 }, { "afii57671", 0x05D7 },
	{ "afii57672", 0x05D8 }, { "afii57673", 0x05D9 }, { "afii57674", 0x05DA }, { "afii57675", 0x05DB },
	{ "afii57676", 0x05DC }, { "afii57677", 0x05DD }, { "afii57678", 0x05DE }, { "afii57679", 0x05DF },
	{ "afii57680", 0x05E0 }, { "afii57681", 0x05E1 }, { "afii57682", 0x05E2 }, { "afii57683", 0x05E3 },
	{ "afii57684", 0x05E4 }, { "afii57685", 0x05E5 }, { "afii57686", 0x05E6 }, { "afii57687", 0x05E7 },
	{ "afii57688", 0x05E8 }, { "afii57689", 0x05E9 }, { "afii57690", 0x05EA }, { "afii57716", 0x05F0 },
	{ "afii57717", 0x05F1 }, { "afii57718", 0x05F2 }, { "afii57793", 0x05B4 }, { "afii57794", 0x05B5 },
	{ "afii57795", 0x05B6 }, { "afii57796", 0x05BB }, { "afii57797", 0x05B8 }, { "afii57798", 0x05B7 },
	{ "afii57799", 0x05B0 }, { "afii57800", 0x05B2 }, { "afii57801", 0x05B1 }, { "afii57802", 0x05B3 },
	{ "afii57803", 0x05C2 }, { "afii57804", 0x05C1 }, { "afii57806", 0x05B9 }, { "afii57807", 0x05BC },
	{ "afii57839", 0x05BD }, { "afii57841", 0x05BF }, { "afii57842", 0x05C0 }, { "afii61664", 0x200C },
	{ "agrave", 0x00E0 }, { "alef", 0x05D0 }, { "alefhebrew", 0x05D0 }, { "aleph", 0x05D0 }, { "alephhebrew", 0x05D0 },
	{ "amacron", 0x0101 }, { "ampersand", 0x0026 }, { "aogonek", 0x0105 }, { "aring", 0x00E5 },
	{ "asciicircum", 0x005E }, { "asciitilde", 0x007E }, { "asterisk", 0x002A }, { "at", 0x0040 }, { "atilde", 0x00E3 },
	{ "ayin", 0x05E2 }, { "ayinhebrew", 0x05E2 }, { "backslash", 0x005C }, { "bar", 0x007C }, { "bet", 0x05D1 },
	{ "beth", 0x05D1 }, { "bethebrew", 0x05D1 }, { "bethhebrew", 0x05D1 }, { "braceleft", 0x007B },
	{ "braceright", 0x007D }, { "bracketleft", 0x005B }, { "bracketright", 0x005D }, { "breve", 0x02D8 },
	{ "brokenbar", 0x00A6 }, { "bullet", 0x2022 }, { "cacute", 0x0107 }, { "caron", 0x02C7 }, { "ccaron", 0x010D },
	{ "ccedilla", 0x00E7 }, { "ccircumflex", 0x0109 }, { "cdotaccent", 0x010B }, { "cedilla", 0x00B8 },
	{ "cent", 0x00A2 }, { "chet", 0x05D7 }, { "chethebrew", 0x05D7 }, { "circumflex", 0x02C6 }, { "colon", 0x003A },
	{ "comma", 0x002C }, { "copyright", 0x00A9 }, { "currency", 0x00A4 }, { "dagesh", 0x05BC }, { "dagger", 0x2020 },
	{ "daggerdbl", 0x2021 }, { "dalet", 0x05D3 }, { "daleth", 0x05D3 }, { "dalethebrew", 0x05D3 },
	{ "dalethhebrew", 0x05D3 }, { "dcaron", 0x010F }, { "degree", 0x00B0 }, { "dieresis", 0x00A8 },
	{ "divide", 0x00F7 }, { "dollar", 0x0024 }, { "dotaccent", 0x02D9 }, { "dotlessi", 0x0131 }, { "dslash", 0x0111 },
	{ "eacute", 0x00E9 }, { "ebreve", 0x0115 }, { "ecaron", 0x011B }, { "ecircumflex", 0x00EA },
	{ "edieresis", 0x00EB }, { "edotaccent", 0x0117 }, { "egrave", 0x00E8 }, { "eight", 0x0038 },
	{ "ellipsis", 0x2026 }, { "emacron", 0x0113 }, { "emdash", 0x2014 }, { "endash", 0x2013 }, { "eogonek", 0x0119 },
	{ "equal", 0x003D }, { "eth", 0x00F0 }, { "exclam", 0x0021 }, { "exclamdown", 0x00A1 }, { "ff", 0xFB00 },
	{ "ffi", 0xFB03 }, { "ffl", 0xFB04 }, { "fi", 0xFB01 }, { "finalkaf", 0x05DA }, { "finalkafhebrew", 0x05DA },
	{ "finalmem", 0x05DD }, { "finalmemhebrew", 0x05DD }, { "finalnun", 0x05DF }, { "finalnunhebrew", 0x05DF },
	{ "finalpe", 0x05E3 }, { "finalpehebrew", 0x05E3 }, { "finaltsadi", 0x05E5 }, { "finaltsadihebrew", 0x05E5 },
	{ "finaltsadik", 0x05E5 }, { "finaltsadikhebrew", 0x05E5 }, { "finaltsadiq", 0x05E5 },
	{ "finaltsadiqhebrew", 0x05E5 }, { "five", 0x0035 }, { "fl", 0xFB02 }, { "florin", 0x0192 }, { "four", 0x0034 },
	{ "fraction", 0x2044 }, { "gbreve", 0x011F }, { "gcedilla", 0x0123 }, { "gcircumflex", 0x011D },
	{ "gdotaccent", 0x0121 }, { "geresh", 0x05F3 }, { "germandbls", 0x00DF }, { "gershayim", 0x05F4 },
	{ "gimel", 0x05D2 }, { "gimelhebrew", 0x05D2 }, { "grave", 0x0060 }, { "greater", 0x003E },
	{ "greaterequal", 0x2265 }, { "guillemotleft", 0x00AB }, { "guillemotright", 0x00BB }, { "guilsinglleft", 0x2039 },
	{ "guilsinglright", 0x203A }, { "hatafpatah", 0x05B2 }, { "hatafqamats", 0x05B3 }, { "hatafsegol", 0x05B1 },
	{ "hcircumflex", 0x0125 }, { "he", 0x05D4 }, { "hehebrew", 0x05D4 }, { "het", 0x05D7 }, { "heth", 0x05D7 },
	{ "hethebrew", 0x05D7 }, { "hethhebrew", 0x05D7 }, { "hey", 0x05D4 }, { "heyhebrew", 0x05D4 }, { "hiriq", 0x05B4 },
	{ "holam", 0x05B9 }, { "hslash", 0x0127 }, { "hungarumlaut", 0x02DD }, { "hyphen", 0x002D }, { "iacute", 0x00ED },
	{ "ibreve", 0x012D }, { "icircumflex", 0x00EE }, { "idieresis", 0x00EF }, { "igrave", 0x00EC },
	{ "imacron", 0x012B }, { "infinity", 0x221E }, { "iogonek", 0x012F }, { "itilde", 0x0129 },
	{ "jcircumflex", 0x0135 }, { "kaf", 0x05DB }, { "kafhebrew", 0x05DB }, { "kcedilla", 0x0137 }, { "kof", 0x05E7 },
	{ "kofhebrew", 0x05E7 }, { "lacute", 0x013A }, { "lamed", 0x05DC }, { "lamedh", 0x05DC }, { "lamedhebrew", 0x05DC },
	{ "lamedhhebrew", 0x05DC }, { "lcaron", 0x013E }, { "lcedilla", 0x013C }, { "less", 0x003C },
	{ "lessequal", 0x2264 }, { "lmiddledot", 0x0140 }, { "logicalnot", 0x00AC }, { "lslash", 0x0142 },
	{ "macron", 0x00AF }, { "maqaf", 0x05BE }, { "maqafhebrew", 0x05BE }, { "mem", 0x05DE }, { "memhebrew", 0x05DE },
	{ "meteg", 0x05BD }, { "middot", 0x00B7 }, { "minus", 0x2212 }, { "mu", 0x00B5 }, { "mu1", 0x00B5 },
	{ "multiply", 0x00D7 }, { "nacute", 0x0144 }, { "nbspace", 0x00A0 }, { "ncaron", 0x0148 }, { "ncedilla", 0x0146 },
	{ "newsheqelsign", 0x20AA }, { "nine", 0x0039 }, { "nonbreakingspace", 0x00A0 }, { "notequal", 0x2260 },
	{ "ntilde", 0x00F1 }, { "numbersign", 0x0023 }, { "nun", 0x05E0 }, { "nunhebrew", 0x05E0 }, { "oacute", 0x00F3 },
	{ "obreve", 0x014F }, { "ocircumflex", 0x00F4 }, { "odieresis", 0x00F6 }, { "oe", 0x0153 }, { "ogonek", 0x02DB },
	{ "ograve", 0x00F2 }, { "ohungarumlaut", 0x0151 }, { "omacron", 0x014D }, { "one", 0x0031 }, { "onehalf", 0x00BD },
	{ "onequarter", 0x00BC }, { "onesuperior", 0x00B9 }, { "ordfeminine", 0x00AA }, { "ordmasculine", 0x00BA },
	{ "oslash", 0x00F8 }, { "otilde", 0x00F5 }, { "paragraph", 0x00B6 }, { "parenleft", 0x0028 },
	{ "parenright", 0x0029 }, { "patah", 0x05B7 }, { "pe", 0x05E4 }, { "pehebrew", 0x05E4 }, { "percent", 0x0025 },
	{ "period", 0x002E }, { "periodcentered", 0x00B7 }, { "perthousand", 0x2030 }, { "pi", 0x03C0 }, { "plus", 0x002B },
	{ "plusminus", 0x00B1 }, { "qamats", 0x05B8 }, { "qof", 0x05E7 }, { "qofhebrew", 0x05E7 }, { "qoph", 0x05E7 },
	{ "qophhebrew", 0x05E7 }, { "qubuts", 0x05BB }, { "question", 0x003F }, { "questiondown", 0x00BF },
	{ "quotedbl", 0x0022 }, { "quotedblbase", 0x201E }, { "quotedblleft", 0x201C }, { "quotedblright", 0x201D },
	{ "quoteleft", 0x2018 }, { "quoteright", 0x2019 }, { "quotesinglbase", 0x201A }, { "quotesingle", 0x0027 },
	{ "racute", 0x0155 }, { "rafe", 0x05BF }, { "rcaron", 0x0159 }, { "rcedilla", 0x0157 }, { "registered", 0x00AE },
	{ "resh", 0x05E8 }, { "reshhebrew", 0x05E8 }, { "ring", 0x02DA }, { "sacute", 0x015B }, { "samech", 0x05E1 },
	{ "samechhebrew", 0x05E1 }, { "samekh", 0x05E1 }, { "samekhhebrew", 0x05E1 }, { "scaron", 0x0161 },
	{ "scedilla", 0x015F }, { "scircumflex", 0x015D }, { "section", 0x00A7 }, { "segol", 0x05B6 },
	{ "semicolon", 0x003B }, { "seven", 0x0037 }, { "sfthyphen", 0x00AD }, { "sheqel", 0x20AA }, { "sheva", 0x05B0 },
	{ "shin", 0x05E9 }, { "shindot", 0x05C1 }, { "shinhebrew", 0x05E9 }, { "sindot", 0x05C2 }, { "six", 0x0036 },
	{ "slash", 0x002F }, { "sofpasuq", 0x05C3 }, { "sofpasuqhebrew", 0x05C3 }, { "space", 0x0020 },
	{ "sterling", 0x00A3 }, { "tav", 0x05EA }, { "tavhebrew", 0x05EA }, { "tcaron", 0x0165 }, { "tcedilla", 0x0163 },
	{ "tet", 0x05D8 }, { "teth", 0x05D8 }, { "tethebrew", 0x05D8 }, { "tethhebrew", 0x05D8 }, { "thorn", 0x00FE },
	{ "three", 0x0033 }, { "threequarters", 0x00BE }, { "threesuperior", 0x00B3 }, { "tilde", 0x02DC },
	{ "trademark", 0x2122 }, { "tsadi", 0x05E6 }, { "tsadihebrew", 0x05E6 }, { "tsadik", 0x05E6 },
	{ "tsadikhebrew", 0x05E6 }, { "tsadiq", 0x05E6 }, { "tsadiqhebrew", 0x05E6 }, { "tsere", 0x05B5 },
	{ "tslash", 0x0167 }, { "two", 0x0032 }, { "twosuperior", 0x00B2 }, { "uacute", 0x00FA }, { "ubreve", 0x016D },
	{ "ucircumflex", 0x00FB }, { "udieresis", 0x00FC }, { "ugrave", 0x00F9 }, { "uhungarumlaut", 0x0171 },
	{ "umacron", 0x016B }, { "underscore", 0x005F }, { "uni00A0", 0x00A0 }, { "uogonek", 0x0173 }, { "uring", 0x016F },
	{ "utilde", 0x0169 }, { "vav", 0x05D5 }, { "vavhebrew", 0x05D5 }, { "vaw", 0x05D5 }, { "vawhebrew", 0x05D5 },
	{ "waw", 0x05D5 }, { "wawhebrew", 0x05D5 }, { "wcircumflex", 0x0175 }, { "yacute", 0x00FD },
	{ "ycircumflex", 0x0177 }, { "ydieresis", 0x00FF }, { "yen", 0x00A5 }, { "yod", 0x05D9 }, { "yodhebrew", 0x05D9 },
	{ "zacute", 0x017A }, { "zayin", 0x05D6 }, { "zayinhebrew", 0x05D6 }, { "zcaron", 0x017E },
	{ "zdotaccent", 0x017C }, { "zero", 0x0030 },
	};

static const TUint16 KMacRoman80[128] =
	{
	0x00C4, 0x00C5, 0x00C7, 0x00C9, 0x00D1, 0x00D6, 0x00DC, 0x00E1, 0x00E0, 0x00E2, 0x00E4, 0x00E3, 0x00E5, 0x00E7, 0x00E9, 0x00E8,
	0x00EA, 0x00EB, 0x00ED, 0x00EC, 0x00EE, 0x00EF, 0x00F1, 0x00F3, 0x00F2, 0x00F4, 0x00F6, 0x00F5, 0x00FA, 0x00F9, 0x00FB, 0x00FC,
	0x2020, 0x00B0, 0x00A2, 0x00A3, 0x00A7, 0x2022, 0x00B6, 0x00DF, 0x00AE, 0x00A9, 0x2122, 0x00B4, 0x00A8, 0x2260, 0x00C6, 0x00D8,
	0x221E, 0x00B1, 0x2264, 0x2265, 0x00A5, 0x00B5, 0x2202, 0x2211, 0x220F, 0x03C0, 0x222B, 0x00AA, 0x00BA, 0x03A9, 0x00E6, 0x00F8,
	0x00BF, 0x00A1, 0x00AC, 0x221A, 0x0192, 0x2248, 0x2206, 0x00AB, 0x00BB, 0x2026, 0x00A0, 0x00C0, 0x00C3, 0x00D5, 0x0152, 0x0153,
	0x2013, 0x2014, 0x201C, 0x201D, 0x2018, 0x2019, 0x00F7, 0x25CA, 0x00FF, 0x0178, 0x2044, 0x20AC, 0x2039, 0x203A, 0xFB01, 0xFB02,
	0x2021, 0x00B7, 0x201A, 0x201E, 0x2030, 0x00C2, 0x00CA, 0x00C1, 0x00CB, 0x00C8, 0x00CD, 0x00CE, 0x00CF, 0x00CC, 0x00D3, 0x00D4,
	0xF8FF, 0x00D2, 0x00DA, 0x00DB, 0x00D9, 0x0131, 0x02C6, 0x02DC, 0x00AF, 0x02D8, 0x02D9, 0x02DA, 0x00B8, 0x02DD, 0x02DB, 0x02C7,
	};
static const TUint16 KStandard80[128] =
	{
	0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
	0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
	0x0000, 0x00A1, 0x00A2, 0x00A3, 0x2044, 0x00A5, 0x0192, 0x00A7, 0x00A4, 0x0027, 0x201C, 0x00AB, 0x2039, 0x203A, 0xFB01, 0xFB02,
	0x0000, 0x2013, 0x2020, 0x2021, 0x00B7, 0x0000, 0x00B6, 0x2022, 0x201A, 0x201E, 0x201D, 0x00BB, 0x2026, 0x2030, 0x0000, 0x00BF,
	0x0000, 0x0060, 0x00B4, 0x02C6, 0x02DC, 0x00AF, 0x02D8, 0x02D9, 0x00A8, 0x0000, 0x02DA, 0x00B8, 0x0000, 0x02DD, 0x02DB, 0x02C7,
	0x2014, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
	0x0000, 0x00C6, 0x0000, 0x00AA, 0x0000, 0x0000, 0x0000, 0x0000, 0x0141, 0x00D8, 0x0152, 0x00BA, 0x0000, 0x0000, 0x0000, 0x0000,
	0x0000, 0x00E6, 0x0000, 0x0000, 0x0000, 0x0131, 0x0000, 0x0000, 0x0142, 0x00F8, 0x0153, 0x00DF, 0x0000, 0x0000, 0x0000, 0x0000,
	};

static const TUint16 KWinAnsi80[32] =
	{
	0x20AC, 0x2022, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152,
	0x2022, 0x017D, 0x2022, 0x2022, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122,
	0x0161, 0x203A, 0x0153, 0x2022, 0x017E, 0x0178
	};

inline TInt HexDigitVal(TInt c)
	{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
	}

// a character of the text: white space as a space, no control characters, room left for the rest
inline void PutChar(TDes& aOut, TUint aChar)
	{
	if (aChar == '\t' || aChar == '\n' || aChar == '\r')
		aChar = ' ';
	if (aChar < 0x20 || aChar == 0xFFFE || aChar == 0xFFFF || aOut.Length() >= aOut.MaxLength() - 2)
		return;
	aOut.Append(TChar(aChar));
	}

// ============ glyph names ============
// one name (no '_', no suffix): its characters into aOut, how many (0: not known)
inline TInt GlyphOne(const TDesC8& n, TUint16* aOut, TInt aMax)
	{
	const TInt len = n.Length();
	if (len == 0 || aMax <= 0)
		return 0;
	if (len == 1)
		{
		aOut[0] = n[0];
		return 1;
		}
	// uniXXXX[XXXX...]
	if (len >= 7 && n.Left(3) == _L8("uni") && (len - 3) % 4 == 0)
		{
		TInt k = 0;
		for (TInt i = 3; i + 4 <= len && k < aMax; i += 4)
			{
			TUint v = 0;
			for (TInt j = 0; j < 4; ++j)
				{
				const TInt h = HexDigitVal(n[i + j]);
				if (h < 0)
					return 0;
				v = (v << 4) | h;
				}
			aOut[k++] = (TUint16)v;
			}
		return k;
		}
	// uXXXX to uXXXXXX
	if (len >= 5 && len <= 7 && n[0] == 'u')
		{
		TUint v = 0;
		TBool ok = ETrue;
		for (TInt i = 1; i < len && ok; ++i)
			{
			const TInt h = HexDigitVal(n[i]);
			ok = h >= 0;
			v = (v << 4) | (h & 15);
			}
		if (ok)
			{
			if (v < 0x10000)
				{
				aOut[0] = (TUint16)v;
				return 1;
				}
			if (aMax >= 2 && v <= 0x10FFFF)
				{
				v -= 0x10000;
				aOut[0] = (TUint16)(0xD800 + (v >> 10));
				aOut[1] = (TUint16)(0xDC00 + (v & 0x3FF));
				return 2;
				}
			}
		}
	// the table (sorted by bytes)
	TInt lo = 0, hi = sizeof(KGlyphNames) / sizeof(KGlyphNames[0]) - 1;
	while (lo <= hi)
		{
		const TInt mid = (lo + hi) / 2;
		const TPtrC8 name(reinterpret_cast<const TUint8*>(KGlyphNames[mid].iName));
		const TInt c = name.Compare(n);
		if (c == 0)
			{
			aOut[0] = KGlyphNames[mid].iUni;
			return 1;
			}
		if (c < 0)
			lo = mid + 1;
		else
			hi = mid - 1;
		}
	return 0;
	}

// a glyph name (a_b ligatures, ".alt" suffixes) to characters
inline TInt GlyphNameToUnicode(const TDesC8& aName, TUint16* aOut, TInt aMax)
	{
	TPtrC8 n(aName);
	const TInt dot = n.Locate('.');
	if (dot == 0)
		return 0;
	if (dot > 0)
		n.Set(n.Left(dot));
	TInt k = 0;
	while (n.Length() && k < aMax)
		{
		const TInt us = n.Locate('_');
		const TPtrC8 part(us < 0 ? n : n.Left(us));
		const TInt got = GlyphOne(part, aOut + k, aMax - k);
		if (!got)
			return 0;
		k += got;
		if (us < 0)
			break;
		n.Set(n.Mid(us + 1));
		}
	return k;
	}

// ============ fonts ============
// a range of codes: ToUnicode (iVal the first character and iLen 0, or iLen characters at iVal in iChars, the last
// one counting up through the range), or widths (iVal the width)
struct TCodeRange
	{
	TUint iLo;
	TUint iHi;
	TInt iVal;
	TInt iLen;
	};

inline TInt CompareRange(const TCodeRange& a, const TCodeRange& b)
	{
	return a.iLo < b.iLo ? -1 : (a.iLo > b.iLo ? 1 : 0);
	}

class CPdfFont : public CBase
	{
public:
	enum TBase { EWinAnsi, EMacRoman, EStandard };
	CPdfFont() : iObj(-1), iDW(1000), iMissing(0) {}
	~CPdfFont()
		{
		iMap.Close();
		iChars.Close();
		iWidths.Close();
		}

	void SetBase(TBase aBase)
		{
		for (TInt c = 0; c < 256; ++c)
			{
			TUint u = c;
			if (aBase == EWinAnsi)
				{
				if (c >= 0x80 && c < 0xA0)
					u = KWinAnsi80[c - 0x80];
				}
			else if (aBase == EMacRoman)
				{
				if (c >= 0x80)
					u = KMacRoman80[c - 0x80];
				}
			else
				{
				if (c == 0x27) u = 0x2019;
				else if (c == 0x60) u = 0x2018;
				else if (c >= 0x80) u = KStandard80[c - 0x80];
				}
			iSimple[c] = (TUint16)u;
			}
		}

	// /Differences: aCode is the glyph aName
	void SetNameL(TInt aCode, const TDesC8& aName)
		{
		if (aCode < 0 || aCode > 255)
			return;
		TUint16 u[8];
		const TInt n = GlyphNameToUnicode(aName, u, 8);
		if (n == 1)
			iSimple[aCode] = u[0];
		else if (n > 1)
			{
			// a ligature: a range of one code with several characters
			TCodeRange r = { aCode, aCode, iChars.Count(), n };
			for (TInt i = 0; i < n; ++i)
				iChars.AppendL((TUint)u[i]);
			iDiffs.AppendL(r);
			}
		}

	void AddWidthL(TUint aLo, TUint aHi, TInt aW)
		{
		if (iWidths.Count() >= 20000 || aHi < aLo)
			return;
		TCodeRange r = { aLo, aHi, aW, 0 };
		iWidths.AppendL(r);
		}

	// a CMap: its code space ranges (when aSpaces), and its bfchar and bfrange lines (when aToUnicode)
	void ParseCMapL(const TDesC8& d, TBool aToUnicode, TBool aSpaces)
		{
		enum { ENone, ESpace, EChar, ERange } mode = ENone;
		const TInt n = d.Length();
		TInt p = 0;
		TUint8 a[8], b[8];
		while (p < n)
			{
			p = SkipWs(d, p);
			if (p >= n)
				break;
			const TInt c = d[p];
			if (c == '<' && !(p + 1 < n && d[p + 1] == '<') && mode != ENone)
				{
				// <src> or <lo> <hi>
				TInt e = SkipValue(d, p, ETrue);
				const TInt la = HexBytes(d.Mid(p, e - p), a, 8);
				p = SkipWs(d, e);
				if (p >= n)
					break;
				if (mode == ESpace || mode == ERange)
					{
					if (d[p] != '<')
						continue;
					e = SkipValue(d, p, ETrue);
					const TInt lb = HexBytes(d.Mid(p, e - p), b, 8);
					p = SkipWs(d, e);
					const TUint lo = BytesVal(a, la), hi = BytesVal(b, lb);
					if (mode == ESpace)
						{
						if (aSpaces && iSpaces < 8 && la >= 1 && la <= 4)
							{
							iCsLo[iSpaces] = lo;
							iCsHi[iSpaces] = hi;
							iCsBytes[iSpaces] = (TUint8)la;
							++iSpaces;
							}
						continue;
						}
					if (p >= n)
						break;
					if (d[p] == '[')
						{
						// one destination for each code
						e = SkipValue(d, p, ETrue);
						const TPtrC8 arr(d.Mid(p, e - p));
						p = e;
						TInt ap = 0;
						TPtrC8 item;
						TUint code = lo;
						while (ArrayNext(arr, ap, item) && code <= hi && aToUnicode)
							{
							TUint8 db[128];
							const TInt ld = HexBytes(item, db, 128);
							AddMapL(code, code, db, ld);
							++code;
							}
						continue;
						}
					if (d[p] == '<')
						{
						e = SkipValue(d, p, ETrue);
						TUint8 db[128];
						const TInt ld = HexBytes(d.Mid(p, e - p), db, 128);
						p = e;
						if (aToUnicode && hi >= lo && hi - lo < 0x10000)
							AddMapL(lo, hi, db, ld);
						continue;
						}
					p = SkipValue(d, p, ETrue);		// a name (old files): not read
					continue;
					}
				// bfchar: <src> <dst>
				if (d[p] == '<')
					{
					e = SkipValue(d, p, ETrue);
					TUint8 db[128];
					const TInt ld = HexBytes(d.Mid(p, e - p), db, 128);
					p = e;
					if (aToUnicode)
						{
						const TUint code = BytesVal(a, la);
						AddMapL(code, code, db, ld);
						}
					}
				else
					p = SkipValue(d, p, ETrue);
				continue;
				}
			const TInt e = SkipValue(d, p, ETrue);
			if (e <= p)
				{
				++p;
				continue;
				}
			const TPtrC8 tok(d.Mid(p, e - p));
			p = e;
			if (tok == _L8("begincodespacerange")) mode = ESpace;
			else if (tok == _L8("beginbfchar")) mode = EChar;
			else if (tok == _L8("beginbfrange")) mode = ERange;
			else if (tok.Length() > 3 && tok.Left(3) == _L8("end")) mode = ENone;
			}
		iMap.Sort(TLinearOrder<TCodeRange>(CompareRange));
		}

	// the end of the ranges: sorted
	void DoneL()
		{
		for (TInt i = 0; i < iDiffs.Count(); ++i)
			if (Find(iMap, iDiffs[i].iLo) < 0)
				iMap.AppendL(iDiffs[i]);
		iDiffs.Close();
		iMap.Sort(TLinearOrder<TCodeRange>(CompareRange));
		iWidths.Sort(TLinearOrder<TCodeRange>(CompareRange));
		}

	// the next code of the string at aPos; aBytes its length
	TUint NextCode(const TDesC8& s, TInt& aPos, TInt& aBytes) const
		{
		if (!iCid)
			{
			aBytes = 1;
			return s[aPos++];
			}
		if (iSpaces)
			{
			TUint code = 0;
			for (TInt nb = 1; nb <= 4 && aPos + nb <= s.Length(); ++nb)
				{
				code = (code << 8) | s[aPos + nb - 1];
				for (TInt i = 0; i < iSpaces; ++i)
					if (iCsBytes[i] == nb && code >= iCsLo[i] && code <= iCsHi[i])
						{
						aPos += nb;
						aBytes = nb;
						return code;
						}
				}
			}
		if (aPos + 1 < s.Length())
			{
			const TUint code = (s[aPos] << 8) | s[aPos + 1];
			aPos += 2;
			aBytes = 2;
			return code;
			}
		aBytes = 1;
		return s[aPos++];
		}

	// the glyph's width, in thousandths of the size
	TInt Width(TUint aCode) const
		{
		if (iEstimate)
			return aCode == 32 ? 280 : 520;
		const TInt i = Find(iWidths, aCode);
		if (i >= 0)
			return iWidths[i].iVal;
		return iCid ? iDW : iMissing;
		}

	// the code's characters into aOut
	void Unicode(TUint aCode, TDes& aOut) const
		{
		const TInt i = Find(iMap, aCode);
		if (i >= 0)
			{
			const TCodeRange& r = iMap[i];
			const TUint add = aCode - r.iLo;
			if (!r.iLen)
				PutChar(aOut, r.iVal + add);
			else
				for (TInt k = 0; k < r.iLen; ++k)
					PutChar(aOut, iChars[r.iVal + k] + (k == r.iLen - 1 ? add : 0));
			return;
			}
		if (iUcs2)
			PutChar(aOut, aCode);
		else if (!iCid && aCode < 256)
			PutChar(aOut, iSimple[aCode]);
		// a CID font without a map: its codes are glyphs, nothing to show
		}

	TInt iObj;			// the font's object number; -1 none (an inline dictionary)
	TBool iCid;			// Type0: codes by the code spaces (2 bytes when none), widths by CID
	TBool iUcs2;		// Type0 with a UCS2 / UTF16 CMap: the code is the character
	TBool iEstimate;	// no widths in the file (the standard 14 fonts): guessed
	TBool iHasMap;		// a ToUnicode map was read
	TInt iDW;			// /DW
	TInt iMissing;		// a simple font's width outside /Widths
private:
	static TInt Find(const RArray<TCodeRange>& aArr, TUint aCode)
		{
		TInt lo = 0, hi = aArr.Count() - 1, best = -1;
		while (lo <= hi)
			{
			const TInt mid = (lo + hi) / 2;
			if (aArr[mid].iLo <= aCode)
				{
				best = mid;
				lo = mid + 1;
				}
			else
				hi = mid - 1;
			}
		// ranges that overlap: a few back
		for (TInt i = best; i >= 0 && i > best - 8; --i)
			if (aArr[i].iLo <= aCode && aCode <= aArr[i].iHi)
				return i;
		return -1;
		}
	static TInt HexBytes(const TDesC8& aTok, TUint8* aOut, TInt aMax)
		{
		TInt k = 0, hi = -1;
		for (TInt i = 0; i < aTok.Length() && k < aMax; ++i)
			{
			const TInt v = HexDigitVal(aTok[i]);
			if (v < 0)
				continue;
			if (hi < 0)
				hi = v;
			else
				{
				aOut[k++] = (TUint8)((hi << 4) | v);
				hi = -1;
				}
			}
		if (hi >= 0 && k < aMax)
			aOut[k++] = (TUint8)(hi << 4);
		return k;
		}
	static TUint BytesVal(const TUint8* aB, TInt aLen)
		{
		TUint v = 0;
		for (TInt i = 0; i < aLen && i < 4; ++i)
			v = (v << 8) | aB[i];
		return v;
		}
	// codes aLo..aHi to the UTF-16BE characters in aDst
	void AddMapL(TUint aLo, TUint aHi, const TUint8* aDst, TInt aLen)
		{
		if (iMap.Count() >= 65536)
			return;
		iHasMap = ETrue;
		const TInt units = aLen / 2;
		TCodeRange r = { aLo, aHi, 0, 0 };
		if (units <= 0)
			{
			if (aLen != 1)
				return;
			r.iVal = aDst[0];
			}
		else if (units == 1)
			r.iVal = (aDst[0] << 8) | aDst[1];
		else
			{
			r.iVal = iChars.Count();
			r.iLen = units;
			for (TInt i = 0; i < units; ++i)
				iChars.AppendL((TUint)((aDst[2 * i] << 8) | aDst[2 * i + 1]));
			}
		iMap.AppendL(r);
		}

	TInt iSpaces;
	TUint8 iCsBytes[8];
	TUint iCsLo[8];
	TUint iCsHi[8];
	TUint16 iSimple[256];
	RArray<TCodeRange> iMap;
	RArray<TCodeRange> iDiffs;
	RArray<TUint> iChars;		// TUint: RArray needs entries of 4 bytes or more
	RArray<TCodeRange> iWidths;
	};

// ============ direction ============
enum TBdClass { EBdNeutral, EBdLeft, EBdRight, EBdNumber, EBdMark };

inline TBdClass BdClass(TUint c)
	{
	if (c < 0x80)
		{
		if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))
			return EBdLeft;
		if (c >= '0' && c <= '9')
			return EBdNumber;
		return EBdNeutral;
		}
	if (c >= 0x0591 && c <= 0x05C7)
		return (c == 0x05BE || c == 0x05C0 || c == 0x05C3 || c == 0x05C6) ? EBdRight : EBdMark;
	if (c >= 0x05D0 && c <= 0x05FF)
		return EBdRight;
	if (c == 0x200F)
		return EBdRight;
	if (c == 0x200E)
		return EBdLeft;
	switch (TChar(c).GetBdCategory())
		{
	case TChar::ELeftToRight: return EBdLeft;
	case TChar::ERightToLeft: case TChar::ERightToLeftArabic: return EBdRight;
	case TChar::EEuropeanNumber: case TChar::EArabicNumber: return EBdNumber;
	case TChar::ENonSpacingMark: return EBdMark;
	default: return EBdNeutral;
		}
	}

inline TUint Mirror(TUint c)
	{
	switch (c)
		{
	case '(': return ')';
	case ')': return '(';
	case '[': return ']';
	case ']': return '[';
	case '{': return '}';
	case '}': return '{';
	case '<': return '>';
	case '>': return '<';
	case 0xAB: return 0xBB;
	case 0xBB: return 0xAB;
	default: return c;
		}
	}

// s[a..b) reversed; a base letter keeps the marks drawn after it after it; brackets mirrored when aMirror
inline void ReverseRange(TDes& s, TInt a, TInt b, TBool aMirror)
	{
	for (TInt i = a, j = b - 1; i < j; ++i, --j)
		{
		const TText t = s[i];
		s[i] = s[j];
		s[j] = t;
		}
	for (TInt i = a; i < b; )
		{
		if (BdClass(s[i]) != EBdMark)
			{
			++i;
			continue;
			}
		TInt j = i;
		while (j < b && BdClass(s[j]) == EBdMark)
			++j;
		if (j < b)
			{
			// marks then their base: the base first
			const TText base = s[j];
			for (TInt k = j; k > i; --k)
				s[k] = s[k - 1];
			s[i] = base;
			}
		i = j + 1;
		}
	if (aMirror)
		for (TInt i = a; i < b; ++i)
			s[i] = (TText)Mirror(s[i]);
	}

// a line in the PDF's visual order (left to right, as drawn) to logical order. A line with right-to-left text has
// the direction of most of its letters; a mark (U+200F, U+200E) first when its first letter says otherwise (the
// viewer takes a paragraph's direction from its first letter)
inline void VisualToLogical(TDes& s)
	{
	const TInt n = s.Length();
	TInt left = 0, right = 0;
	for (TInt i = 0; i < n; ++i)
		{
		const TBdClass c = BdClass(s[i]);
		if (c == EBdLeft) ++left;
		else if (c == EBdRight) ++right;
		}
	if (!right)
		return;
	const TBool rtl = right >= left;
	if (rtl)
		{
		ReverseRange(s, 0, n, ETrue);
		// the left-to-right pieces (Latin, numbers) back in their order
		for (TInt i = 0; i < n; )
			{
			const TBdClass c = BdClass(s[i]);
			if (c != EBdLeft && c != EBdNumber)
				{
				++i;
				continue;
				}
			TInt end = i;
			for (TInt k = i; k < n; ++k)
				{
				const TBdClass ck = BdClass(s[k]);
				if (ck == EBdRight)
					break;
				if (ck == EBdLeft || ck == EBdNumber)
					end = k;
				}
			ReverseRange(s, i, end + 1, ETrue);
			i = end + 1;
			}
		}
	else
		{
		for (TInt i = 0; i < n; )
			{
			if (BdClass(s[i]) != EBdRight)
				{
				++i;
				continue;
				}
			TInt end = i;
			for (TInt k = i; k < n; ++k)
				{
				const TBdClass ck = BdClass(s[k]);
				if (ck == EBdLeft)
					break;
				if (ck == EBdRight)
					end = k;
				}
			while (end + 1 < n && BdClass(s[end + 1]) == EBdMark)
				++end;
			ReverseRange(s, i, end + 1, ETrue);
			// numbers inside it back in their order
			for (TInt k = i; k <= end; )
				{
				if (BdClass(s[k]) != EBdNumber)
					{
					++k;
					continue;
					}
				TInt e = k;
				while (e + 1 <= end && (BdClass(s[e + 1]) == EBdNumber
						|| (e + 2 <= end && BdClass(s[e + 2]) == EBdNumber
							&& (s[e + 1] == '.' || s[e + 1] == ',' || s[e + 1] == ':' || s[e + 1] == '/'
								|| s[e + 1] == '-'))))
					++e;
				ReverseRange(s, k, e + 1, EFalse);
				k = e + 1;
				}
			i = end + 1;
			}
		}
	// the first letter's direction
	for (TInt i = 0; i < n; ++i)
		{
		const TBdClass c = BdClass(s[i]);
		if (c == EBdLeft || c == EBdRight)
			{
			if ((c == EBdLeft) == rtl && s.Length() < s.MaxLength())
				{
				TBuf<1> mark;
				mark.Append(TChar(rtl ? 0x200F : 0x200E));
				s.Insert(0, mark);
				}
			break;
			}
		}
	}

// ============ lines ============
// a run of text: from one string, drawn from iX0 to iX1 (1/64 point, the page's space), its characters in iBuf
struct TTextRun
	{
	TInt iX0;
	TInt iX1;
	TInt iStart;
	TInt iLen;
	TInt iSize;
	TBool iEst;
	TBool iMoved;		// the text position was set (Td, Tm, ...) just before it
	};

class CTextLines : public CBase
	{
public:
	static CTextLines* NewLC()
		{
		CTextLines* self = new (ELeave) CTextLines;
		CleanupStack::PushL(self);
		self->iBuf = HBufC::NewL(512);
		return self;
		}
	~CTextLines()
		{
		iRuns.Close();
		delete iBuf;
		}
	// a run at aY: on this line, or the line is done and a new one starts
	void AddL(TInt aX0, TInt aX1, TInt aY, TInt aSize, TBool aEst, TBool aMoved, const TDesC& aText, TDes& aOut)
		{
		if (!aText.Length())
			return;
		if (iRuns.Count())
			{
			const TInt tol = Max(Max(aSize, iSize) * 4 / 10, 64);
			if (Abs(aY - iY) > tol || iBuf->Length() > 6000)
				FlushL(aOut);
			}
		if (!iRuns.Count())
			{
			iY = aY;
			iSize = aSize;
			}
		if (aX1 < aX0)
			{
			const TInt t = aX0;
			aX0 = aX1;
			aX1 = t;
			}
		if (iBuf->Length() + aText.Length() > iBuf->Des().MaxLength())
			iBuf = iBuf->ReAllocL(iBuf->Length() * 2 + aText.Length());
		TTextRun r = { aX0, aX1, iBuf->Length(), aText.Length(), aSize, aEst, aMoved };
		iRuns.AppendL(r);
		iBuf->Des().Append(aText);
		}

	// the line into aOut: its runs by x, spaces in the gaps, in logical order; on a line of its own
	void FlushL(TDes& aOut)
		{
		const TInt count = iRuns.Count();
		if (!count)
			return;
		for (TInt i = 1; i < count; ++i)
			{
			const TTextRun r = iRuns[i];
			TInt j = i;
			while (j > 0 && iRuns[j - 1].iX0 > r.iX0)
				{
				iRuns[j] = iRuns[j - 1];
				--j;
				}
			iRuns[j] = r;
			}
		HBufC* lineBuf = HBufC::NewLC(iBuf->Length() + count + 4);
		TPtr line = lineBuf->Des();
		TInt last = -1;
		for (TInt i = 0; i < count; ++i)
			{
			const TTextRun& r = iRuns[i];
			const TPtrC t(iBuf->Mid(r.iStart, r.iLen));
			if (last >= 0)
				{
				const TTextRun& p = iRuns[last];
				// the same text drawn again at about the same place (a bold made by drawing twice): once
				if (t == iBuf->Mid(p.iStart, p.iLen) && Abs(r.iX0 - p.iX0) < Max(r.iSize / 4, 32))
					continue;
				const TInt size = Max(r.iSize, p.iSize);
				const TInt gap = r.iX0 - p.iX1;
				// guessed widths: a gap is not reliable, a string placed on its own is a word
				const TBool est = r.iEst || p.iEst;
				const TInt min = est ? size * 3 / 10 : size * 15 / 100;
				if ((gap > min || (est && r.iMoved && gap > -size)) && line.Length() && line[line.Length() - 1] != ' '
						&& t[0] != ' ')
					line.Append(' ');
				}
			line.Append(t);
			last = i;
			}
		VisualToLogical(line);
		const TInt len = aOut.Length();
		if (len && aOut[len - 1] != '\n' && len < aOut.MaxLength())
			aOut.Append('\n');
		aOut.Append(line.Left(Max(0, aOut.MaxLength() - aOut.Length() - 4)));
		CleanupStack::PopAndDestroy(lineBuf);
		iRuns.Reset();
		iBuf->Des().Zero();
		}
private:
	RArray<TTextRun> iRuns;
	HBufC* iBuf;
	TInt iY;
	TInt iSize;
	};
}	// namespace FpPdf

#endif
