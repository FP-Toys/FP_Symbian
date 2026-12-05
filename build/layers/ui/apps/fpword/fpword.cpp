// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpword.cpp -- FP_Symbian's Word editor: rich text with Hebrew (RTL), reads/writes .docx and .txt.
//
// Features:
//   - Rich text: bold, italic, underline, strikethrough, font size, text colour
//   - Paragraph: alignment (left/center/right), heading levels (H1-H3), bullets
//   - .docx reader: paragraphs, runs, tables (rendered as pipe-separated text), images
//     (placeholder), hyperlinks, headings, alignment, colours, font sizes
//   - .docx writer: round-trips all formatting as OOXML
//   - Find & Replace, word count, undo
//   - Hebrew RTL via FreeType + DejaVuSans.ttf; '#' toggles input language
//
// Keys:
//   left soft key / select   Options menu
//   right soft key            Clear (with text) / Back (without)
//   '#'                       toggle input language (Latin / Hebrew)
#include <e32base.h>
#include <e32debug.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <eikrted.h>
#include <eikedwob.h>
#include <eikenv.h>
#include <eikon.hrh>
#include <apacmdln.h>
#include <coeutils.h>
#include <f32file.h>
#include <s32file.h>
#include <s32mem.h>
#include <utf.h>
#include <txtrich.h>
#include <frmtlay.h>
#include <zipfile.h>
#include "fpui.h"

namespace
{
const TUid KUidFpWord = { 0xE0FB0080 };
const TInt KMaxFileBytes = 2 * 1024 * 1024;
const TInt KMessageUs = 3000000;
const TText KParagraph = 0x2029;
_LIT(KUntitled, "Untitled");
_LIT(KDocxExt, ".docx");
_LIT(KTxtExt, ".txt");

// font sizes in twips (1 pt = 20 twips)
const TInt KSizeNormal = 200;   // 10pt
const TInt KSizeSmall  = 160;   // 8pt
const TInt KSizeLarge  = 280;   // 14pt
const TInt KSizeHuge   = 400;   // 20pt
const TInt KSizeH1     = 480;   // 24pt
const TInt KSizeH2     = 360;   // 18pt
const TInt KSizeH3     = 280;   // 14pt

enum TMode { EEdit, EMenu, EPrompt, EPicker, EQuestion };
enum TPromptFor { EPromptFind, EPromptSaveAs, EPromptReplace };
enum TAfter { EAfterNothing, EAfterExit, EAfterOpen, EAfterNew };
enum TQuestion { EQuestionSaveChanges, EQuestionReplace };
enum TMenuItem
	{
	EMenuMark,
	EMenuOpen, EMenuSave, EMenuSaveAs, EMenuNew,
	EMenuSep1,
	EMenuBold, EMenuItalic, EMenuUnderline, EMenuStrike,
	EMenuSep2,
	EMenuAlignL, EMenuAlignC, EMenuAlignR,
	EMenuHeading1, EMenuHeading2, EMenuHeading3, EMenuNormal,
	EMenuBullet,
	EMenuSep3,
	EMenuSizeSmall, EMenuSizeNormal, EMenuSizeLarge, EMenuSizeHuge,
	EMenuColorBlack, EMenuColorRed, EMenuColorBlue, EMenuColorGreen,
	EMenuSep4,
	EMenuFind, EMenuFindNext, EMenuReplace, EMenuWordCount, EMenuUndo,
	EMenuExit, EMenuCount
	};
const TText* const KMenu[EMenuCount] =
	{
	(const TText*)L"Mark text",
	(const TText*)L"Open", (const TText*)L"Save", (const TText*)L"Save as", (const TText*)L"New",
	(const TText*)L"----------",
	(const TText*)L"Bold", (const TText*)L"Italic", (const TText*)L"Underline", (const TText*)L"Strikethrough",
	(const TText*)L"----------",
	(const TText*)L"Align left", (const TText*)L"Align center", (const TText*)L"Align right",
	(const TText*)L"# Heading 1", (const TText*)L"## Heading 2", (const TText*)L"### Heading 3", (const TText*)L"Normal text",
	(const TText*)L"Bullet list",
	(const TText*)L"----------",
	(const TText*)L"Size: Small", (const TText*)L"Size: Normal", (const TText*)L"Size: Large", (const TText*)L"Size: Huge",
	(const TText*)L"Color: Black", (const TText*)L"Color: Red", (const TText*)L"Color: Blue", (const TText*)L"Color: Green",
	(const TText*)L"----------",
	(const TText*)L"Find", (const TText*)L"Find next", (const TText*)L"Replace", (const TText*)L"Word count", (const TText*)L"Undo",
	(const TText*)L"Exit"
	};

const TText* const KTextExts[] =
	{
	(const TText*)L".txt", (const TText*)L".docx", (const TText*)L".doc",
	(const TText*)L".log", (const TText*)L".md", (const TText*)L".xml",
	(const TText*)L".htm", (const TText*)L".html", (const TText*)L".csv"
	};

// --- minimal .docx XML templates ---

_LIT8(KContentTypes,
	"<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
	"<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
	"<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
	"<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
	"<Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>"
	"</Types>");

_LIT8(KRels,
	"<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
	"<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
	"<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"word/document.xml\"/>"
	"</Relationships>");

_LIT8(KDocRels,
	"<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
	"<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
	"</Relationships>");

_LIT8(KDocHead,
	"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
	"<w:document xmlns:wpc=\"http://schemas.microsoft.com/office/word/2010/wordprocessingCanvas\""
	" xmlns:mc=\"http://schemas.openxmlformats.org/markup-compatibility/2006\""
	" xmlns:o=\"urn:schemas-microsoft-com:office:office\""
	" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\""
	" xmlns:m=\"http://schemas.openxmlformats.org/officeDocument/2006/math\""
	" xmlns:v=\"urn:schemas-microsoft-com:vml\""
	" xmlns:wp=\"http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing\""
	" xmlns:w10=\"urn:schemas-microsoft-com:office:word\""
	" xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\""
	" xmlns:wne=\"http://schemas.microsoft.com/office/word/2006/wordml\""
	" mc:Ignorable=\"w14 wp14\">"
	"<w:body>");

_LIT8(KDocTail, "</w:body></w:document>");

// --- simple XML tag scanner for docx ---
TInt FindTag(const TDesC8& aBuf, const TDesC8& aTag, TInt aPos)
	{
	const TInt tl = aTag.Length();
	const TInt bl = aBuf.Length();
	// an element name ("<w:p", "</w:p", "<w:b") matches only as a whole name: not "</w:pPr", "<w:bidi", "<w:rtl"
	const TBool whole = tl > 1 && aTag[0] == '<' && TChar(aTag[tl - 1]).IsAlphaDigit();
	for (TInt i = aPos; i <= bl - tl; ++i)
		{
		if (aBuf.Mid(i, tl).Compare(aTag) != 0)
			continue;
		if (whole && i + tl < bl)
			{
			const TUint8 c = aBuf[i + tl];
			if (c != '>' && c != '/' && c != ' ' && c != '\t' && c != '\r' && c != '\n')
				continue;
			}
		return i;
		}
	return KErrNotFound;
	}

TPtrC8 TagContent(const TDesC8& aBuf, TInt aTagStart)
	{
	TInt gt = -1;
	for (TInt i = aTagStart; i < aBuf.Length(); ++i)
		{
		if (aBuf[i] == '>')
			{ gt = i + 1; break; }
		}
	if (gt < 0) return TPtrC8();
	TInt lt = aBuf.Length();
	for (TInt i = gt; i < aBuf.Length(); ++i)
		{
		if (aBuf[i] == '<')
			{ lt = i; break; }
		}
	return aBuf.Mid(gt, lt - gt);
	}

TBool HasTag(const TDesC8& aBuf, const TDesC8& aTag, TInt aFrom, TInt aTo)
	{
	TInt at = FindTag(aBuf, aTag, aFrom);
	return at >= 0 && at < aTo;
	}

// extract attribute value: given attr name like 'w:val="', return text before next '"'
TPtrC8 AttrValue(const TDesC8& aBuf, const TDesC8& aAttr, TInt aFrom, TInt aTo)
	{
	TInt at = FindTag(aBuf, aAttr, aFrom);
	if (at < 0 || at >= aTo) return TPtrC8();
	TInt valStart = at + aAttr.Length();
	TInt valEnd = valStart;
	while (valEnd < aBuf.Length() && aBuf[valEnd] != '"') ++valEnd;
	return aBuf.Mid(valStart, valEnd - valStart);
	}

// parse hex colour "RRGGBB" -> TRgb
TRgb ParseColor(const TDesC8& aHex)
	{
	if (aHex.Length() < 6) return KRgbBlack;
	TUint32 val = 0;
	for (TInt i = 0; i < 6; ++i)
		{
		TUint8 c = aHex[i];
		TUint8 d;
		if (c >= '0' && c <= '9') d = c - '0';
		else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
		else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
		else d = 0;
		val = (val << 4) | d;
		}
	return TRgb((val >> 16) & 0xFF, (val >> 8) & 0xFF, val & 0xFF);
	}

// parse decimal integer from 8-bit descriptor
TInt ParseInt(const TDesC8& aDes)
	{
	TInt val = 0;
	for (TInt i = 0; i < aDes.Length(); ++i)
		{
		TUint8 c = aDes[i];
		if (c >= '0' && c <= '9') val = val * 10 + (c - '0');
		}
	return val;
	}

HBufC8* DecodeEntitiesLC(const TDesC8& aIn)
	{
	HBufC8* out = HBufC8::NewLC(aIn.Length());
	TPtr8 o = out->Des();
	for (TInt i = 0; i < aIn.Length(); ++i)
		{
		if (aIn[i] == '&' && i + 2 < aIn.Length())
			{
			TPtrC8 rest = aIn.Mid(i);
			if (rest.Left(5).Compare(_L8("&amp;")) == 0) { o.Append('&'); i += 4; }
			else if (rest.Left(4).Compare(_L8("&lt;")) == 0) { o.Append('<'); i += 3; }
			else if (rest.Left(4).Compare(_L8("&gt;")) == 0) { o.Append('>'); i += 3; }
			else if (rest.Left(6).Compare(_L8("&quot;")) == 0) { o.Append('"'); i += 5; }
			else if (rest.Left(6).Compare(_L8("&apos;")) == 0) { o.Append('\''); i += 5; }
			else o.Append(aIn[i]);
			}
		else
			o.Append(aIn[i]);
		}
	return out;
	}

HBufC* Utf8ToUnicodeLC(const TDesC8& aUtf8)
	{
	HBufC* out = HBufC::NewLC(aUtf8.Length() + 1);
	TPtr p = out->Des();
	CnvUtfConverter::ConvertToUnicodeFromUtf8(p, aUtf8);
	return out;
	}

HBufC8* UnicodeToXmlUtf8LC(const TDesC& aText)
	{
	HBufC8* utf8 = CnvUtfConverter::ConvertFromUnicodeToUtf8L(aText);
	CleanupStack::PushL(utf8);
	TInt extra = 0;
	for (TInt i = 0; i < utf8->Length(); ++i)
		{
		TUint8 c = (*utf8)[i];
		if (c == '&') extra += 4;
		else if (c == '<' || c == '>') extra += 3;
		else if (c == '"') extra += 5;
		}
	if (extra == 0)
		return utf8;
	HBufC8* escaped = HBufC8::NewL(utf8->Length() + extra);
	TPtr8 o = escaped->Des();
	for (TInt i = 0; i < utf8->Length(); ++i)
		{
		TUint8 c = (*utf8)[i];
		if (c == '&') o.Append(_L8("&amp;"));
		else if (c == '<') o.Append(_L8("&lt;"));
		else if (c == '>') o.Append(_L8("&gt;"));
		else if (c == '"') o.Append(_L8("&quot;"));
		else o.Append(c);
		}
	CleanupStack::PopAndDestroy(utf8);
	CleanupStack::PushL(escaped);
	return escaped;
	}

// format TRgb as "RRGGBB"
void ColorToHex(TRgb aColor, TDes8& aDes)
	{
	aDes.Zero();
	const TUint8 hex[] = "0123456789ABCDEF";
	aDes.Append(hex[(aColor.Red() >> 4) & 0xF]);
	aDes.Append(hex[aColor.Red() & 0xF]);
	aDes.Append(hex[(aColor.Green() >> 4) & 0xF]);
	aDes.Append(hex[aColor.Green() & 0xF]);
	aDes.Append(hex[(aColor.Blue() >> 4) & 0xF]);
	aDes.Append(hex[aColor.Blue() & 0xF]);
	}

// --- minimal ZIP writer (store method, no compression) ---

class CZipWriter : public CBase
	{
public:
	static CZipWriter* NewLC(RFs& aFs, const TDesC& aPath)
		{
		CZipWriter* self = new (ELeave) CZipWriter;
		CleanupStack::PushL(self);
		User::LeaveIfError(self->iFile.Replace(aFs, aPath, EFileWrite));
		return self;
		}
	~CZipWriter() { iFile.Close(); }

	void AddEntryL(const TDesC8& aName, const TDesC8& aData)
		{
		TEntry e;
		e.iOffset = iOffset;
		e.iName.Copy(aName.Left(e.iName.MaxLength()));
		e.iSize = aData.Length();
		e.iCrc = Crc32(aData);
		WriteU32L(0x04034b50);
		WriteU16L(20);
		WriteU16L(0);
		WriteU16L(0);
		WriteU16L(0);
		WriteU16L(KDosDate);
		WriteU32L(e.iCrc);
		WriteU32L(e.iSize);
		WriteU32L(e.iSize);
		WriteU16L(aName.Length());
		WriteU16L(0);
		WriteRawL(aName);
		WriteRawL(aData);
		iEntries.AppendL(e);
		}

	void FinaliseL()
		{
		const TInt cdStart = iOffset;
		for (TInt i = 0; i < iEntries.Count(); ++i)
			{
			const TEntry& e = iEntries[i];
			TPtrC8 name8((const TUint8*)e.iName.Ptr(), e.iName.Length());
			WriteU32L(0x02014b50);
			WriteU16L(20);
			WriteU16L(20);
			WriteU16L(0);
			WriteU16L(0);
			WriteU16L(0);
			WriteU16L(KDosDate);
			WriteU32L(e.iCrc);
			WriteU32L(e.iSize);
			WriteU32L(e.iSize);
			WriteU16L(name8.Length());
			WriteU16L(0);
			WriteU16L(0);
			WriteU16L(0);
			WriteU16L(0);
			WriteU32L(0);
			WriteU32L(e.iOffset);
			WriteRawL(name8);
			}
		const TInt cdSize = iOffset - cdStart;
		WriteU32L(0x06054b50);
		WriteU16L(0);
		WriteU16L(0);
		WriteU16L(iEntries.Count());
		WriteU16L(iEntries.Count());
		WriteU32L(cdSize);
		WriteU32L(cdStart);
		WriteU16L(0);
		}

private:
	// 2026-01-01: a zero DOS date is invalid and some readers reject it
	enum { KDosDate = (46 << 9) | (1 << 5) | 1 };
	struct TEntry
		{
		TInt iOffset;
		TBuf8<256> iName;
		TInt iSize;
		TUint32 iCrc;
		};

	static TUint32 Crc32(const TDesC8& aData)
		{
		TUint32 crc = 0xFFFFFFFF;
		for (TInt i = 0; i < aData.Length(); ++i)
			{
			crc ^= aData[i];
			for (TInt b = 0; b < 8; ++b)
				crc = (crc >> 1) ^ (0xEDB88320 & (-(TInt32)(crc & 1)));
			}
		return ~crc;
		}

	void WriteU16L(TUint16 aVal)
		{
		TBuf8<2> b;
		b.Append(aVal & 0xFF);
		b.Append((aVal >> 8) & 0xFF);
		User::LeaveIfError(iFile.Write(b));
		iOffset += 2;
		}

	void WriteU32L(TUint32 aVal)
		{
		TBuf8<4> b;
		b.Append(aVal & 0xFF);
		b.Append((aVal >> 8) & 0xFF);
		b.Append((aVal >> 16) & 0xFF);
		b.Append((aVal >> 24) & 0xFF);
		User::LeaveIfError(iFile.Write(b));
		iOffset += 4;
		}

	void WriteRawL(const TDesC8& aData)
		{
		User::LeaveIfError(iFile.Write(aData));
		iOffset += aData.Length();
		}

	RFile iFile;
	TInt iOffset;
	RArray<TEntry> iEntries;
	};

struct TPickEntry
	{
	TFileName iName;
	TBool iFolder;
	};
}

// ============ the Word view ============

class CWordView : public CCoeControl, public MEikEdwinObserver
	{
public:
	~CWordView()
		{
		delete iEditor;
		if (iFontFileId)
			iCoeEnv->ScreenDevice()->RemoveFile(iFontFileId);
		delete iInput;
		delete iMessageTimer;
		iPick.ResetAndDestroy();
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		// ClearlyU, the bitmap font with the Hebrew letters, for the document only: from a folder fbserv does not scan
		// at boot (in \resource\fonts it became every application's font: the nearest to what Avkon asks for), added
		// while FP Word runs. Without it the document falls back to the system font
		// (on C:, not in the ROM: the font store's XIP-ROM path has an alignment bug, Phorepoc's build-steps.sh)
		// The ROM carries a copy in Z:\resource\fpfonts (only as a file: fbserv never opens it there). A C: made before
		// the font existed (the phone's E:\FPSYM\C.IMG) gets it the first time FP Word runs (2026-12-02: the phone
		// showed boxes for the Hebrew letters)
		_LIT(KFontC, "C:\\resource\\fpfonts\\clearlyu.gdr");
		_LIT(KFontZ, "Z:\\resource\\fpfonts\\clearlyu.gdr");
		RFs& fs = iCoeEnv->FsSession();
		TEntry entry;
		if (fs.Entry(KFontC, entry) != KErrNone)
			{
			fs.MkDirAll(KFontC);
			CFileMan* fm = NULL;
			TRAPD(err, fm = CFileMan::NewL(fs));
			if (err == KErrNone)
				{
				err = fm->Copy(KFontZ, KFontC);
				delete fm;
				}
			RDebug::Print(_L("fpword: copied the Hebrew font to C: (%d)"), err);
			}
		if (iCoeEnv->ScreenDevice()->AddFile(KFontC, iFontFileId) != KErrNone)
			iFontFileId = 0;
		iEditor = new (ELeave) CEikRichTextEditor;
		iEditor->SetContainerWindowL(*this);
		iEditor->ConstructL(this, 0, 0, CEikEdwin::ENoAutoSelection | CEikEdwin::EAllowUndo, 0, 0);
		iEditor->SetEdwinObserver(this);
		// the document's default text colour: black (2026-12-02: it was the UI's default control text colour, green)
			{
			TCharFormat cf;
			TCharFormatMask cm;
			cf.iFontPresentation.iTextColor = KRgbBlack;
			cm.SetAttrib(EAttColor);
			// ClearlyU (Z:\resource\fonts\clearlyu.gdr): the one font with Hebrew letters as well as Latin ones
			cf.iFontSpec.iTypeface.iName = _L("ClearlyU");
			cm.SetAttrib(EAttFontTypeface);
			CCharFormatLayer* layer = CCharFormatLayer::NewL(cf, cm);
			iEditor->SetCharFormatLayer(layer);	// the editor owns it
			}
		iInput = new (ELeave) CEikEdwin;
		iInput->SetContainerWindowL(*this);
		iInput->ConstructL(CEikEdwin::ENoAutoSelection | CEikEdwin::ENoLineOrParaBreaks, 0, 255, 1);
		iInput->SetEdwinObserver(this);
		iInput->MakeVisible(EFalse);
		// the prompt (a file name, a search) in the system font, which has the Hebrew letters: its default format
		// fell on the bitmap font without them, and a Hebrew file name showed as squares (the phone, 2026-12-03)
		{
		TCharFormat inputFormat;
		TCharFormatMask inputMask;
		inputFormat.iFontSpec = iCoeEnv->NormalFont()->FontSpecInTwips();
		inputMask.SetAttrib(EAttFontTypeface);
		inputMask.SetAttrib(EAttFontHeight);
		iInput->SetCharFormatLayer(CCharFormatLayer::NewL(inputFormat, inputMask));	// the editor owns it
		}
		iMessageTimer = CPeriodic::NewL(CActive::EPriorityStandard);
		SetRect(aRect);
		ActivateL();
		SetMode(EEdit);
		AutoTestL();
		}

	enum { ERunBold = 1, ERunItalic = 2, ERunUnder = 4, ERunStrike = 8, ERunH1 = 16, ERunColor = 32 };

	// every attribute is set explicitly: text inserted at the end would otherwise inherit the previous run's format
	void AppendRunL(CRichText& aRt, const TDesC& aText, TInt aFlags, TRgb aColor = KRgbBlack)
		{
		const TInt pos = aRt.DocumentLength();
		aRt.InsertL(pos, aText);
		TCharFormat f;
		aRt.GlobalCharFormatLayer()->SenseEffective(f);
		TCharFormatMask m;
		f.iFontSpec.iFontStyle.SetStrokeWeight((aFlags & ERunBold) ? EStrokeWeightBold : EStrokeWeightNormal);
		f.iFontSpec.iFontStyle.SetPosture((aFlags & ERunItalic) ? EPostureItalic : EPostureUpright);
		f.iFontPresentation.iUnderline = (aFlags & ERunUnder) ? EUnderlineOn : EUnderlineOff;
		f.iFontPresentation.iStrikethrough = (aFlags & ERunStrike) ? EStrikethroughOn : EStrikethroughOff;
		if (aFlags & ERunH1) f.iFontSpec.iHeight = KSizeH1;
		if (aFlags & ERunColor) f.iFontPresentation.iTextColor = aColor;
		m.SetAttrib(EAttFontStrokeWeight);
		m.SetAttrib(EAttFontPosture);
		m.SetAttrib(EAttFontUnderline);
		m.SetAttrib(EAttFontStrikethrough);
		m.SetAttrib(EAttFontHeight);
		m.SetAttrib(EAttColor);
		aRt.ApplyCharFormatL(f, m, pos, aText.Length());
		}

	void AutoTestL()
		{
		RFs& fs = iCoeEnv->FsSession();
		TEntry e;
		// C:\autotest-open.txt holds a file name (ASCII): that file is opened, as Open would
		RFile f;
		if (f.Open(fs, _L("C:\\autotest-open.txt"), EFileRead) == KErrNone)
			{
			TBuf8<KMaxFileName> name8;
			f.Read(name8);
			f.Close();
			TFileName name;
			name.Copy(name8);
			name.Trim();
			OpenL(name);
			return;
			}
		if (fs.Entry(_L("C:\\autotest.txt"), e) != KErrNone)
			return;
		CRichText& rt = *iEditor->RichText();
		rt.Reset();
		const TChar KPara = CEditableText::EParagraphDelimiter;

		AppendRunL(rt, _L("FP Word Document"), ERunBold | ERunH1);
		rt.InsertL(rt.DocumentLength(), KPara);

		AppendRunL(rt, _L("Normal text, "), 0);
		AppendRunL(rt, _L("bold text"), ERunBold);
		AppendRunL(rt, _L(", "), 0);
		AppendRunL(rt, _L("italic text"), ERunItalic);
		AppendRunL(rt, _L("."), 0);
		rt.InsertL(rt.DocumentLength(), KPara);

		AppendRunL(rt, _L("This text is red"), ERunColor, KRgbRed);
		AppendRunL(rt, _L(" and "), 0);
		AppendRunL(rt, _L("this is blue"), ERunColor, KRgbBlue);
		AppendRunL(rt, _L("."), 0);
		rt.InsertL(rt.DocumentLength(), KPara);

		AppendRunL(rt, _L("Underlined"), ERunUnder);
		AppendRunL(rt, _L(" and "), 0);
		AppendRunL(rt, _L("strikethrough"), ERunStrike);
		AppendRunL(rt, _L("."), 0);

		iEditor->HandleTextChangedL();
		iEditor->SetCursorPosL(0, EFalse);

		_LIT(KOutFile, "C:\\Data\\Documents\\fpword-output.docx");
		fs.MkDirAll(_L("C:\\Data\\Documents\\"));
		iIsDocx = ETrue;
		TInt r = SaveDocxL(KOutFile);
		iFile = KOutFile;
		iModified = EFalse;
		if (r == KErrNone)
			Message(_L("Auto-test: saved docx"));
		else
			{
			TBuf<40> m;
			m.Format(_L("Auto-test err %d"), r);
			Message(m);
			}
		DrawDeferred();
		}

	void OpenL(const TDesC& aFile)
		{
		TParsePtrC p(aFile);
		if (p.Ext().CompareF(KDocxExt) == 0)
			OpenDocxL(aFile);
		else
			OpenTxtL(aFile);
		}

	const TDesC& File() const { return iFile; }

	void ExitL() { AskSaveThenL(EAfterExit); }

private:
	// ---- CCoeControl ----
	TInt CountComponentControls() const { return 2; }
	CCoeControl* ComponentControl(TInt aIndex) const { return aIndex == 0 ? iEditor : iInput; }

	void SizeChanged() { Layout(); }

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey)
			{
			if (iMode == EEdit) return iEditor->OfferKeyEventL(aKey, aType);
			if (iMode == EPrompt) return iInput->OfferKeyEventL(aKey, aType);
			return EKeyWasNotConsumed;
			}
		const TUint code = aKey.iCode;
		switch (iMode)
			{
		case EEdit:
			if (code == EKeyDevice0 || code == EKeyDevice3 || code == EKeyOK)
				{
				iMenuSel = 0;
				iMenuTop = 0;
				SetMode(EMenu);
				return EKeyWasConsumed;
				}
			if (code == EKeyDevice1)
				{
				if (iMarking)
					{
					// Back while marking ends the marking (the selection stays for the next format)
					iMarking = EFalse;
					Message(_L("Marking off"));
					return EKeyWasConsumed;
					}
				ExitL();
				return EKeyWasConsumed;
				}
			if (iMarking && (code == EKeyLeftArrow || code == EKeyRightArrow || code == EKeyUpArrow
					|| code == EKeyDownArrow))
				{
				// marking: the arrows extend the selection, as Shift and the arrows do in an S60 editor
				TKeyEvent shifted = aKey;
				shifted.iModifiers |= EModifierShift | EModifierLeftShift;
				return iEditor->OfferKeyEventL(shifted, aType);
				}
			return iEditor->OfferKeyEventL(aKey, aType);
		case EMenu:
			if (code == EKeyUpArrow || code == EKeyDownArrow)
				{
				// skip separator items
				TInt dir = (code == EKeyUpArrow) ? -1 : 1;
				TInt next = iMenuSel;
				for (TInt tries = 0; tries < EMenuCount; ++tries)
					{
					next = (next + dir + EMenuCount) % EMenuCount;
					if (next != EMenuSep1 && next != EMenuSep2 && next != EMenuSep3 && next != EMenuSep4)
						break;
					}
				iMenuSel = next;
				DrawDeferred();
				}
			else if (code == EKeyDevice0 || FpUi::IsSelect(code))
				MenuItemL(iMenuSel);
			else if (code == EKeyDevice1)
				SetMode(EEdit);
			return EKeyWasConsumed;
		case EPrompt:
			if (code == EKeyDevice0 || FpUi::IsSelect(code))
				{ PromptDoneL(); return EKeyWasConsumed; }
			if (code == EKeyDevice1)
				{ iAfter = EAfterNothing; SetMode(EEdit); return EKeyWasConsumed; }
			return iInput->OfferKeyEventL(aKey, aType);
		case EPicker:
			PickerKeyL(code);
			return EKeyWasConsumed;
		case EQuestion:
			if (code == EKeyDevice0 || FpUi::IsSelect(code))
				AnswerL(ETrue);
			else if (code == EKeyDevice1)
				AnswerL(EFalse);
			return EKeyWasConsumed;
			}
		return EKeyWasNotConsumed;
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont& font = *iCoeEnv->NormalFont();
		TBuf<80> title;
		if (iMessage.Length())
			title = iMessage;
		else
			{
			title = (iFile.Length() ? TParsePtrC(iFile).NameAndExt() : TPtrC(KUntitled)).Left(title.MaxLength() - 1);
			if (iModified) title.Append('*');
			}
		TPtrC left(_L("Options")), right(_L("Exit"));
		switch (iMode)
			{
		case EMenu: case EPicker:
			left.Set(_L("Select"));
			right.Set(iMode == EMenu ? _L("Cancel") : _L("Back"));
			break;
		case EPrompt:
			left.Set(_L("OK"));
			right.Set(iInput->TextLength() ? _L("Clear") : _L("Cancel"));
			break;
		case EQuestion:
			left.Set(_L("Yes")); right.Set(_L("No")); break;
		default: break;
			}
		// formatting indicator
		TBuf<8> fmt;
		if (iFormatBold) fmt.Append('B');
		if (iFormatItalic) fmt.Append('I');
		if (iFormatUnderline) fmt.Append('U');
		if (iFormatStrike) fmt.Append('S');
		const TRect body = FpUi::Frame(gc, Rect(), font, title, left, right, fmt);
		const TInt line = FpUi::LineHeight(font);
		if (iMode == EMenu)
			DrawMenu(gc, font, body, line);
		else if (iMode == EPrompt || iMode == EQuestion)
			{
			const TRect band = PromptBand(body, line);
			FpUi::Fill(gc, band, FpUi::SoftBand());
			FpUi::Text(gc, font, TRect(band.iTl, TSize(band.Width(), line)), iPromptText, -1, FpUi::Accent());
			}
		else if (iMode == EPicker)
			DrawPicker(gc, font, body, line);
		}

	void DrawMenu(CWindowGc& aGc, const CFont& aFont, const TRect& aBody, TInt aLine) const
		{
		// scrollable menu
		const TInt visibleRows = aBody.Height() / aLine;
		const TInt menuItems = EMenuCount;
		CWordView* self = const_cast<CWordView*>(this);
		if (iMenuSel < iMenuTop) self->iMenuTop = iMenuSel;
		else if (iMenuSel >= iMenuTop + visibleRows) self->iMenuTop = iMenuSel - visibleRows + 1;
		const TRect box(aBody.iTl, TSize(aBody.Width(), visibleRows * aLine));
		FpUi::Fill(aGc, box, FpUi::SoftBand());
		for (TInt i = iMenuTop; i < menuItems && i < iMenuTop + visibleRows; ++i)
			{
			const TRect row(TPoint(box.iTl.iX, box.iTl.iY + (i - iMenuTop) * aLine), TSize(box.Width(), aLine));
			if (i == iMenuSel) FpUi::Highlight(aGc, row);
			TBuf<40> item(TPtrC(KMenu[i]));
			TRgb col = (i == iMenuSel) ? FpUi::SelectedText() : FpUi::Text();
			// separators are dim
			if (i == EMenuSep1 || i == EMenuSep2 || i == EMenuSep3 || i == EMenuSep4)
				col = FpUi::Dim();
			FpUi::Text(aGc, aFont, row, item, -1, col);
			}
		}

	// ---- MEikEdwinObserver ----
	void HandleEdwinEventL(CEikEdwin* aEdwin, TEdwinEvent aEvent)
		{
		if (aEdwin == iEditor && aEvent == EEventTextUpdate && !iModified && !iLoading)
			{
			iModified = ETrue;
			Window().Invalidate(TitleRect());
			}
		if (aEdwin == iInput && aEvent == EEventTextUpdate)
			Window().Invalidate(SoftRect());
		if (aEdwin == iEditor && aEvent == EEventTextUpdate)
			Window().Invalidate(SoftRect());
		}

	// ---- modes ----
	void SetMode(TMode aMode)
		{
		iMode = aMode;
		iEditor->MakeVisible(aMode != EPicker);
		iInput->MakeVisible(aMode == EPrompt);
		iEditor->SetFocus(aMode == EEdit);
		iInput->SetFocus(aMode == EPrompt);
		Layout();
		DrawDeferred();
		}

	void Layout()
		{
		if (!iEditor) return;
		const CFont& font = *iCoeEnv->NormalFont();
		const TInt line = FpUi::LineHeight(font);
		const TRect body(TPoint(Rect().iTl.iX, Rect().iTl.iY + line),
						 TPoint(Rect().iBr.iX, Rect().iBr.iY - line));
		TRect edit(body);
		if (iMode == EMenu) edit.SetHeight(0);
		else if (iMode == EPrompt || iMode == EQuestion) edit.iBr.iY = PromptBand(body, line).iTl.iY;
		if (edit.Height() < line && iMode != EMenu) edit.iBr.iY = edit.iTl.iY + line;
		iEditor->SetRect(edit);
		const TRect band = PromptBand(body, line);
		iInput->SetRect(TRect(TPoint(band.iTl.iX + 4, band.iTl.iY + line), TPoint(band.iBr.iX - 4, band.iBr.iY - 4)));
		}

	TRect PromptBand(const TRect& aBody, TInt aLine) const
		{ return TRect(TPoint(aBody.iTl.iX, aBody.iBr.iY - 2 * aLine - 4), aBody.iBr); }

	TRect TitleRect() const
		{ return TRect(Rect().iTl, TSize(Rect().Width(), FpUi::LineHeight(*iCoeEnv->NormalFont()))); }

	TRect SoftRect() const
		{ return TRect(TPoint(Rect().iTl.iX, Rect().iBr.iY - FpUi::LineHeight(*iCoeEnv->NormalFont())), Rect().iBr); }

	void Message(const TDesC& aText)
		{
		iMessage = aText.Left(iMessage.MaxLength());
		iMessageTimer->Cancel();
		iMessageTimer->Start(KMessageUs, KMessageUs, TCallBack(MessageGone, this));
		Window().Invalidate(TitleRect());
		}

	static TInt MessageGone(TAny* aSelf)
		{
		CWordView* self = static_cast<CWordView*>(aSelf);
		self->iMessageTimer->Cancel();
		self->iMessage.Zero();
		self->Window().Invalidate(self->TitleRect());
		return 0;
		}

	// ---- .txt reading ----
	void OpenTxtL(const TDesC& aFile)
		{
		RFs& fs = iCoeEnv->FsSession();
		RFile f;
		User::LeaveIfError(f.Open(fs, aFile, EFileRead | EFileShareReadersOnly));
		CleanupClosePushL(f);
		TInt size = 0;
		User::LeaveIfError(f.Size(size));
		if (size > KMaxFileBytes) { CleanupStack::PopAndDestroy(&f); Message(_L("File too big")); return; }
		HBufC8* bytes = HBufC8::NewLC(Max(size, 1));
		TPtr8 b = bytes->Des();
		User::LeaveIfError(f.Read(b, size));
		CleanupStack::Pop(bytes);
		CleanupStack::PopAndDestroy(&f);
		CleanupStack::PushL(bytes);
		HBufC* text = HBufC::NewLC(Max(size, 1));
		TPtr t = text->Des();
		CnvUtfConverter::ConvertToUnicodeFromUtf8(t, *bytes);
		if (!t.Length()) t.Copy(*bytes);
		iLoading = ETrue;
		CRichText& rt = *iEditor->RichText();
		rt.Reset();
		rt.InsertL(0, *text);
		iEditor->HandleTextChangedL();
		iEditor->SetCursorPosL(0, EFalse);
		iLoading = EFalse;
		CleanupStack::PopAndDestroy(2, bytes);
		iFile = aFile;
		iIsDocx = EFalse;
		iModified = EFalse;
		TBuf<40> m;
		m.Format(_L("%d bytes"), size);
		Message(m);
		}

	// ---- .docx reading ----
	void OpenDocxL(const TDesC& aFile)
		{
		RFs& fs = iCoeEnv->FsSession();
		CZipFile* zip = CZipFile::NewL(fs, aFile);
		CleanupStack::PushL(zip);
		CZipFileMember* member = zip->CaseInsensitiveMemberL(_L("word/document.xml"));
		if (!member)
			{
			CleanupStack::PopAndDestroy(zip);
			Message(_L("Not a valid docx"));
			return;
			}
		CleanupStack::PushL(member);
		RZipFileMemberReaderStream* stream = NULL;
		User::LeaveIfError(zip->GetInputStreamL(member, stream));
		CleanupStack::PushL(stream);
		const TInt xmlSize = member->UncompressedSize();
		if (xmlSize > KMaxFileBytes)
			{
			CleanupStack::PopAndDestroy(3, zip);
			Message(_L("Document too big"));
			return;
			}
		HBufC8* xmlBuf = HBufC8::NewLC(xmlSize);
		TPtr8 xp = xmlBuf->Des();
		User::LeaveIfError(stream->Read(xp, xmlSize));
		iLoading = ETrue;
		ParseDocxXmlL(*xmlBuf);
		iLoading = EFalse;
		CleanupStack::PopAndDestroy(4, zip);
		iFile = aFile;
		iIsDocx = ETrue;
		iModified = EFalse;
		Message(_L("Opened"));
		}

	void ParseDocxXmlL(const TDesC8& aXml)
		{
		CRichText& rt = *iEditor->RichText();
		rt.Reset();
		TInt insertPos = 0;
		TBool firstPara = ETrue;

		// scan for paragraphs: <w:p ... </w:p>
		_LIT8(KWpOpen, "<w:p");
		_LIT8(KWpClose, "</w:p");
		_LIT8(KWtblOpen, "<w:tbl");
		_LIT8(KWtblClose, "</w:tbl");

		TInt pos = 0;
		while (pos < aXml.Length())
			{
			// look for next <w:tbl or <w:p
			TInt tblPos = FindTag(aXml, KWtblOpen, pos);
			TInt pPos = FindTag(aXml, KWpOpen, pos);

			if (tblPos >= 0 && (pPos < 0 || tblPos < pPos))
				{
				// TABLE: extract and render as pipe-separated text
				TInt tblEnd = FindTag(aXml, KWtblClose, tblPos);
				if (tblEnd < 0) tblEnd = aXml.Length();
				insertPos = ParseTableL(rt, aXml, tblPos, tblEnd, insertPos, firstPara);
				firstPara = EFalse;
				pos = tblEnd + 7;
				continue;
				}

			if (pPos < 0) break;

			// find </w:p>
			TInt pEnd = FindTag(aXml, KWpClose, pPos);
			if (pEnd < 0) pEnd = aXml.Length();

			// paragraph break before this one (except the first)
			if (!firstPara)
				{
				rt.InsertL(insertPos, KParagraph);
				++insertPos;
				}
			firstPara = EFalse;

			// check for paragraph properties <w:pPr>
			CParaFormat::TAlignment align = CParaFormat::ELeftAlign;
			TInt headingLevel = 0;
			TBool isBullet = EFalse;
			_LIT8(KPPr, "<w:pPr");
			_LIT8(KPPrEnd, "</w:pPr");
			TInt pprPos = FindTag(aXml, KPPr, pPos);
			if (pprPos >= 0 && pprPos < pEnd)
				{
				TInt pprEnd = FindTag(aXml, KPPrEnd, pprPos);
				if (pprEnd < 0 || pprEnd > pEnd) pprEnd = pEnd;
				// alignment: <w:jc w:val="center"/>
				_LIT8(KJcVal, "w:val=\"");
				_LIT8(KJc, "<w:jc ");
				TInt jcPos = FindTag(aXml, KJc, pprPos);
				if (jcPos >= 0 && jcPos < pprEnd)
					{
					TPtrC8 jcVal = AttrValue(aXml, KJcVal, jcPos, pprEnd);
					if (jcVal.Compare(_L8("center")) == 0) align = CParaFormat::ECenterAlign;
					else if (jcVal.Compare(_L8("right")) == 0) align = CParaFormat::ERightAlign;
					else if (jcVal.Compare(_L8("both")) == 0) align = CParaFormat::EJustifiedAlign;
					}
				// heading style: <w:pStyle w:val="Heading1"/>
				_LIT8(KPStyle, "<w:pStyle ");
				TInt psPos = FindTag(aXml, KPStyle, pprPos);
				if (psPos >= 0 && psPos < pprEnd)
					{
					TPtrC8 styleVal = AttrValue(aXml, KJcVal, psPos, pprEnd);
					if (styleVal.Length() >= 8 && styleVal.Left(7).CompareF(_L8("Heading")) == 0)
						{
						TInt level = 0;
						if (styleVal.Length() > 7) level = styleVal[7] - '0';
						if (level >= 1 && level <= 3) headingLevel = level;
						}
					}
				// bullet: <w:numPr>
				_LIT8(KNumPr, "<w:numPr");
				if (FindTag(aXml, KNumPr, pprPos) >= 0 && FindTag(aXml, KNumPr, pprPos) < pprEnd)
					isBullet = ETrue;
				}

			// apply paragraph format
			TInt paraStart = insertPos;

			// if bullet, insert bullet char
			if (isBullet)
				{
				insertPos += InsertPlainL(rt, insertPos, _L("\x2022 "));
				}

			// extract runs from this paragraph
			insertPos = ParseRunsInParagraphL(rt, aXml, pPos, pEnd, insertPos, headingLevel);

			// check for images and drawings
			_LIT8(KDrawing, "<w:drawing");
			_LIT8(KPict, "<w:pict");
			TInt drawPos = FindTag(aXml, KDrawing, pPos);
			if (drawPos < 0 || drawPos >= pEnd)
				drawPos = FindTag(aXml, KPict, pPos);
			if (drawPos >= 0 && drawPos < pEnd)
				{
				_LIT(KImgPlaceholder, " [Image] ");
				InsertPlainL(rt, insertPos, KImgPlaceholder);
				// apply italic+dim style to placeholder
				TCharFormat imgFmt;
				TCharFormatMask imgMask;
				imgFmt.iFontSpec.iFontStyle.SetPosture(EPostureItalic);
				imgMask.SetAttrib(EAttFontPosture);
				imgFmt.iFontPresentation.iTextColor = TRgb(128, 128, 128);
				imgMask.SetAttrib(EAttColor);
				rt.ApplyCharFormatL(imgFmt, imgMask, insertPos, 9);
				insertPos += 9;
				}

			// paragraph formatting, always: a new paragraph inherits the previous one's
			{
			CParaFormat* pf = CParaFormat::NewLC();
			TParaFormatMask pfMask;
			pf->iHorizontalAlignment = align;
			pfMask.SetAttrib(EAttAlignment);
			pf->iSpaceBeforeInTwips = headingLevel > 0 ? 120 : 0;
			pfMask.SetAttrib(EAttSpaceBefore);
			pf->iSpaceAfterInTwips = headingLevel > 0 ? 60 : 0;
			pfMask.SetAttrib(EAttSpaceAfter);
			rt.ApplyParaFormatL(pf, pfMask, paraStart, Max(1, insertPos - paraStart));
			CleanupStack::PopAndDestroy(pf);
			}

			pos = pEnd + 5;
			}

		iEditor->HandleTextChangedL();
		iEditor->SetCursorPosL(0, EFalse);
		}

	TInt ParseRunsInParagraphL(CRichText& aRt, const TDesC8& aXml, TInt aPStart, TInt aPEnd, TInt aInsertPos, TInt aHeadingLevel)
		{
		TInt insertPos = aInsertPos;
		_LIT8(KWt, "<w:t");
		_LIT8(KWrPr, "<w:rPr");
		_LIT8(KWrPrEnd, "</w:rPr");
		_LIT8(KWr, "<w:r");
		_LIT8(KBold, "<w:b");
		_LIT8(KItalic, "<w:i");
		_LIT8(KUnder, "<w:u ");
		_LIT8(KStrike, "<w:strike");
		_LIT8(KColor, "<w:color ");
		_LIT8(KSz, "<w:sz ");
		_LIT8(KWBr, "<w:br");
		_LIT8(KWTab, "<w:tab");
		_LIT8(KHyperlink, "<w:hyperlink");
		_LIT8(KHyperlinkEnd, "</w:hyperlink");
		_LIT8(KValAttr, "w:val=\"");

		TInt pos = aPStart;
		while (pos < aPEnd)
			{
			// look for <w:br, <w:tab, or <w:t
			TInt brPos = FindTag(aXml, KWBr, pos);
			TInt tabPos = FindTag(aXml, KWTab, pos);
			TInt tPos = FindTag(aXml, KWt, pos);

			// find the nearest element
			TInt nearest = aPEnd;
			if (brPos >= 0 && brPos < aPEnd && brPos < nearest) nearest = brPos;
			if (tabPos >= 0 && tabPos < aPEnd && tabPos < nearest) nearest = tabPos;
			if (tPos >= 0 && tPos < aPEnd && tPos < nearest) nearest = tPos;
			if (nearest >= aPEnd) break;

			if (nearest == brPos)
				{
				// line break
				aRt.InsertL(insertPos, (TText)0x2028);
				++insertPos;
				pos = brPos + 5;
				continue;
				}
			if (nearest == tabPos)
				{
				aRt.InsertL(insertPos, _L("\t"));
				++insertPos;
				pos = tabPos + 6;
				continue;
				}

			// it's a <w:t> text run
			TBool bold = EFalse, italic = EFalse, underline = EFalse, strike = EFalse;
			TRgb color = KRgbBlack;
			TBool hasColor = EFalse;
			TInt fontSize = 0;

			// look back for <w:rPr> in the enclosing <w:r>
			TInt rStart = tPos;
			for (TInt b = tPos - 1; b >= aPStart && b > tPos - 2000; --b)
				{
				if (aXml.Mid(b, Min(4, aXml.Length() - b)).Compare(KWr) == 0)
					{
					if (b + 4 < aXml.Length() && (aXml[b + 4] == '>' || aXml[b + 4] == ' '))
						{ rStart = b; break; }
					}
				}
			TInt rprPos = FindTag(aXml, KWrPr, rStart);
			if (rprPos >= 0 && rprPos < tPos)
				{
				TInt rprEnd = FindTag(aXml, KWrPrEnd, rprPos);
				if (rprEnd < 0 || rprEnd > tPos) rprEnd = tPos;
				bold = HasTag(aXml, KBold, rprPos, rprEnd);
				italic = HasTag(aXml, KItalic, rprPos, rprEnd);
				underline = HasTag(aXml, KUnder, rprPos, rprEnd);
				strike = HasTag(aXml, KStrike, rprPos, rprEnd);
				// text colour
				TInt colorPos = FindTag(aXml, KColor, rprPos);
				if (colorPos >= 0 && colorPos < rprEnd)
					{
					TPtrC8 colorVal = AttrValue(aXml, KValAttr, colorPos, rprEnd);
					if (colorVal.Length() >= 6 && colorVal.CompareF(_L8("auto")) != 0)
						{
						color = ParseColor(colorVal);
						hasColor = ETrue;
						}
					}
				// font size (in half-points)
				TInt szPos = FindTag(aXml, KSz, rprPos);
				if (szPos >= 0 && szPos < rprEnd)
					{
					TPtrC8 szVal = AttrValue(aXml, KValAttr, szPos, rprEnd);
					TInt halfPts = ParseInt(szVal);
					if (halfPts > 0) fontSize = halfPts * 10; // half-points to twips
					}
				}

			// heading level overrides font size and bold
			if (aHeadingLevel == 1) { fontSize = KSizeH1; bold = ETrue; }
			else if (aHeadingLevel == 2) { fontSize = KSizeH2; bold = ETrue; }
			else if (aHeadingLevel == 3) { fontSize = KSizeH3; bold = ETrue; italic = ETrue; }

			// extract text
			TPtrC8 content = TagContent(aXml, tPos);
			HBufC8* decoded = DecodeEntitiesLC(content);
			HBufC* uni = Utf8ToUnicodeLC(*decoded);
			if (uni->Length())
				{
				const TInt runStart = insertPos;
				aRt.InsertL(insertPos, *uni);
				insertPos += uni->Length();
				// every attribute explicitly: text inserted at the end inherits the previous run's format
				TCharFormat fmt;
				aRt.GlobalCharFormatLayer()->SenseEffective(fmt);
				TCharFormatMask mask;
				fmt.iFontSpec.iFontStyle.SetStrokeWeight(bold ? EStrokeWeightBold : EStrokeWeightNormal);
				fmt.iFontSpec.iFontStyle.SetPosture(italic ? EPostureItalic : EPostureUpright);
				fmt.iFontPresentation.iUnderline = underline ? EUnderlineOn : EUnderlineOff;
				fmt.iFontPresentation.iStrikethrough = strike ? EStrikethroughOn : EStrikethroughOff;
				if (hasColor)
					fmt.iFontPresentation.iTextColor = color;
				if (fontSize > 0)
					fmt.iFontSpec.iHeight = fontSize;
				mask.SetAttrib(EAttFontStrokeWeight);
				mask.SetAttrib(EAttFontPosture);
				mask.SetAttrib(EAttFontUnderline);
				mask.SetAttrib(EAttFontStrikethrough);
				mask.SetAttrib(EAttColor);
				mask.SetAttrib(EAttFontHeight);
				aRt.ApplyCharFormatL(fmt, mask, runStart, uni->Length());
				}
			CleanupStack::PopAndDestroy(2, decoded);
			pos = tPos + 4;
			}
		return insertPos;
		}

	// plain text (no attribute from the text before it) at aPos; returns its length
	TInt InsertPlainL(CRichText& aRt, TInt aPos, const TDesC& aText)
		{
		aRt.InsertL(aPos, aText);
		TCharFormat f;
		aRt.GlobalCharFormatLayer()->SenseEffective(f);
		TCharFormatMask m;
		m.SetAttrib(EAttFontStrokeWeight);
		m.SetAttrib(EAttFontPosture);
		m.SetAttrib(EAttFontUnderline);
		m.SetAttrib(EAttFontStrikethrough);
		m.SetAttrib(EAttColor);
		m.SetAttrib(EAttFontHeight);
		aRt.ApplyCharFormatL(f, m, aPos, aText.Length());
		return aText.Length();
		}

	TInt ParseTableL(CRichText& aRt, const TDesC8& aXml, TInt aTblStart, TInt aTblEnd, TInt aInsertPos, TBool aFirstPara)
		{
		TInt insertPos = aInsertPos;
		_LIT8(KTr, "<w:tr");
		_LIT8(KTrEnd, "</w:tr");
		_LIT8(KTc, "<w:tc");
		_LIT8(KTcEnd, "</w:tc");

		// add a blank line before the table
		if (!aFirstPara)
			{
			aRt.InsertL(insertPos, KParagraph);
			++insertPos;
			}

		TInt rowPos = aTblStart;
		while (rowPos < aTblEnd)
			{
			TInt trPos = FindTag(aXml, KTr, rowPos);
			if (trPos < 0 || trPos >= aTblEnd) break;
			TInt trEnd = FindTag(aXml, KTrEnd, trPos);
			if (trEnd < 0) trEnd = aTblEnd;

			// for each row, extract cells
			if (rowPos != aTblStart)
				{
				aRt.InsertL(insertPos, KParagraph);
				++insertPos;
				}

			// pipe at start of row
			insertPos += InsertPlainL(aRt, insertPos, _L("| "));

			TInt cellPos = trPos;
			while (cellPos < trEnd)
				{
				TInt tcPos = FindTag(aXml, KTc, cellPos);
				if (tcPos < 0 || tcPos >= trEnd) break;
				TInt tcEnd = FindTag(aXml, KTcEnd, tcPos);
				if (tcEnd < 0) tcEnd = trEnd;

				// extract text from all paragraphs in this cell
				insertPos = ParseRunsInParagraphL(aRt, aXml, tcPos, tcEnd, insertPos, 0);

				// pipe separator
				insertPos += InsertPlainL(aRt, insertPos, _L(" | "));

				cellPos = tcEnd + 6;
				}
			rowPos = trEnd + 6;
			}
		// table rows to the left: a new paragraph inherits the previous one's alignment
		CParaFormat* pf = CParaFormat::NewLC();
		TParaFormatMask pfMask;
		pf->iHorizontalAlignment = CParaFormat::ELeftAlign;
		pfMask.SetAttrib(EAttAlignment);
		aRt.ApplyParaFormatL(pf, pfMask, aInsertPos, Max(1, insertPos - aInsertPos));
		CleanupStack::PopAndDestroy(pf);
		return insertPos;
		}

	// ---- saving ----
	void SaveOrAskNameL()
		{
		if (iFile.Length())
			SaveToL(iFile);
		else
			PromptL(EPromptSaveAs, _L("Save as:"), KUntitled);
		}

	void SaveToL(const TDesC& aName)
		{
		TParsePtrC p(aName);
		TInt r;
		if (p.Ext().CompareF(KDocxExt) == 0)
			r = SaveDocxL(aName);
		else
			r = SaveTxtL(aName);
		if (r != KErrNone)
			{
			TBuf<40> m;
			m.Format(_L("Error %d"), r);
			Message(m);
			iAfter = EAfterNothing;
			return;
			}
		iFile = aName;
		iModified = EFalse;
		Message(_L("Saved"));
		ContinueL();
		}

	TInt SaveTxtL(const TDesC& aName)
		{
		HBufC* text = iEditor->GetTextInHBufL();
		if (!text) text = KNullDesC().AllocL();
		CleanupStack::PushL(text);
		TPtr p = text->Des();
		for (TInt i = 0; i < p.Length(); ++i)
			if (p[i] == KParagraph || p[i] == 0x2028) p[i] = '\n';
		HBufC8* utf8 = CnvUtfConverter::ConvertFromUnicodeToUtf8L(p);
		CleanupStack::PushL(utf8);
		RFs& fs = iCoeEnv->FsSession();
		TFileName tmp(aName); tmp.Append(_L("~"));
		RFile f;
		TInt r = f.Replace(fs, tmp, EFileWrite);
		if (r == KErrNone)
			{
			r = f.Write(*utf8);
			if (r == KErrNone) r = f.Flush();
			f.Close();
			}
		if (r == KErrNone) r = fs.Replace(tmp, aName);
		else fs.Delete(tmp);
		CleanupStack::PopAndDestroy(2, text);
		return r;
		}

	TInt SaveDocxL(const TDesC& aName)
		{
		RFs& fs = iCoeEnv->FsSession();
		TFileName tmp(aName); tmp.Append(_L("~"));
		CZipWriter* zw = CZipWriter::NewLC(fs, tmp);
		zw->AddEntryL(_L8("[Content_Types].xml"), KContentTypes);
		zw->AddEntryL(_L8("_rels/.rels"), KRels);
		zw->AddEntryL(_L8("word/_rels/document.xml.rels"), KDocRels);
		CBufFlat* docBuf = CBufFlat::NewL(4096);
		CleanupStack::PushL(docBuf);
		docBuf->InsertL(0, KDocHead);
		BuildDocumentXmlL(*docBuf);
		docBuf->InsertL(docBuf->Size(), KDocTail);
		TPtrC8 docData(docBuf->Ptr(0));
		zw->AddEntryL(_L8("word/document.xml"), docData);
		zw->FinaliseL();
		CleanupStack::PopAndDestroy(2, zw);
		TInt r = fs.Replace(tmp, aName);
		if (r != KErrNone) fs.Delete(tmp);
		return r;
		}

	void BuildDocumentXmlL(CBufFlat& aBuf)
		{
		CRichText& rt = *iEditor->RichText();
		TCharFormat base;
		rt.GlobalCharFormatLayer()->SenseEffective(base);
		const TInt len = rt.DocumentLength();
		TInt pos = 0;
		while (pos <= len)
			{
			// find the end of this paragraph
			TInt pEnd = pos;
			while (pEnd < len)
				{
				TPtrC seg = rt.Read(pEnd, Min(256, len - pEnd));
				TInt nl = seg.Locate(KParagraph);
				if (nl == KErrNotFound) nl = seg.Locate((TText)0x2028);
				if (nl != KErrNotFound) { pEnd += nl; break; }
				pEnd += seg.Length();
				}
			if (pEnd > len) pEnd = len;

			// get paragraph format
			CParaFormat* pf = CParaFormat::NewLC();
			TParaFormatMask pfMask;
			rt.GetParaFormatL(pf, pfMask, pos, Max(1, pEnd - pos));

			aBuf.InsertL(aBuf.Size(), _L8("<w:p>"));

			// paragraph properties
			TBool hasPPr = (pf->iHorizontalAlignment != CParaFormat::ELeftAlign);
			if (hasPPr)
				{
				aBuf.InsertL(aBuf.Size(), _L8("<w:pPr>"));
				if (pf->iHorizontalAlignment == CParaFormat::ECenterAlign)
					aBuf.InsertL(aBuf.Size(), _L8("<w:jc w:val=\"center\"/>"));
				else if (pf->iHorizontalAlignment == CParaFormat::ERightAlign)
					aBuf.InsertL(aBuf.Size(), _L8("<w:jc w:val=\"right\"/>"));
				else if (pf->iHorizontalAlignment == CParaFormat::EJustifiedAlign)
					aBuf.InsertL(aBuf.Size(), _L8("<w:jc w:val=\"both\"/>"));
				aBuf.InsertL(aBuf.Size(), _L8("</w:pPr>"));
				}

			CleanupStack::PopAndDestroy(pf);

			// break the paragraph into runs of uniform formatting
			TInt rPos = pos;
			while (rPos < pEnd)
				{
				TPtrC runText;
				TCharFormat fmt;
				rt.GetChars(runText, fmt, rPos);
				TInt runLen = runText.Length();
				if (runLen <= 0) runLen = 1;
				if (rPos + runLen > pEnd) runLen = pEnd - rPos;
				runText.Set(runText.Left(runLen));
				aBuf.InsertL(aBuf.Size(), _L8("<w:r>"));
				TBool isBold = (fmt.iFontSpec.iFontStyle.StrokeWeight() == EStrokeWeightBold);
				TBool isItalic = (fmt.iFontSpec.iFontStyle.Posture() == EPostureItalic);
				TBool isUnder = (fmt.iFontPresentation.iUnderline == EUnderlineOn);
				TBool isStrike = (fmt.iFontPresentation.iStrikethrough == EStrikethroughOn);
				// the editor's base colour comes from the skin: only a colour the user chose is written
				TBool isColored = (fmt.iFontPresentation.iTextColor != base.iFontPresentation.iTextColor);
				TBool isSized = (fmt.iFontSpec.iHeight != 0 && fmt.iFontSpec.iHeight != base.iFontSpec.iHeight);
				TBool hasFmt = isBold || isItalic || isUnder || isStrike || isColored || isSized;
				if (hasFmt)
					{
					aBuf.InsertL(aBuf.Size(), _L8("<w:rPr>"));
					if (isBold)
						aBuf.InsertL(aBuf.Size(), _L8("<w:b/>"));
					if (isItalic)
						aBuf.InsertL(aBuf.Size(), _L8("<w:i/>"));
					if (isUnder)
						aBuf.InsertL(aBuf.Size(), _L8("<w:u w:val=\"single\"/>"));
					if (isStrike)
						aBuf.InsertL(aBuf.Size(), _L8("<w:strike/>"));
					if (isColored)
						{
						TBuf8<32> colorTag;
						colorTag.Append(_L8("<w:color w:val=\""));
						TBuf8<8> hex;
						ColorToHex(fmt.iFontPresentation.iTextColor, hex);
						colorTag.Append(hex);
						colorTag.Append(_L8("\"/>"));
						aBuf.InsertL(aBuf.Size(), colorTag);
						}
					if (isSized)
						{
						TBuf8<24> szTag;
						szTag.Append(_L8("<w:sz w:val=\""));
						TInt halfPts = fmt.iFontSpec.iHeight / 10;
						szTag.AppendNum(halfPts);
						szTag.Append(_L8("\"/>"));
						aBuf.InsertL(aBuf.Size(), szTag);
						}
					aBuf.InsertL(aBuf.Size(), _L8("</w:rPr>"));
					}
				aBuf.InsertL(aBuf.Size(), _L8("<w:t xml:space=\"preserve\">"));
				HBufC8* escaped = UnicodeToXmlUtf8LC(runText);
				aBuf.InsertL(aBuf.Size(), *escaped);
				CleanupStack::PopAndDestroy(escaped);
				aBuf.InsertL(aBuf.Size(), _L8("</w:t></w:r>"));
				rPos += runLen;
				}
			aBuf.InsertL(aBuf.Size(), _L8("</w:p>"));
			pos = pEnd + 1;
			}
		}

	// ---- formatting ----
	void ToggleBoldL()
		{
		iFormatBold = !iFormatBold;
		ApplyCurrentFormatToSelectionL();
		}

	void ToggleItalicL()
		{
		iFormatItalic = !iFormatItalic;
		ApplyCurrentFormatToSelectionL();
		}

	void ToggleUnderlineL()
		{
		iFormatUnderline = !iFormatUnderline;
		ApplyCurrentFormatToSelectionL();
		}

	void ToggleStrikeL()
		{
		iFormatStrike = !iFormatStrike;
		ApplyCurrentFormatToSelectionL();
		}

	// a character format for the selected text; with no selection, for the text typed next at the cursor (the
	// insert format), not the whole document (2026-12-02)
	void ApplyCharFormatHereL(const TCharFormat& aFormat, const TCharFormatMask& aMask)
		{
		CRichText& rt = *iEditor->RichText();
		TCursorSelection sel = iEditor->Selection();
		const TInt lower = Min(sel.iCursorPos, sel.iAnchorPos);
		const TInt length = sel.Length();
		if (length > 0)
			{
			rt.ApplyCharFormatL(aFormat, aMask, lower, length);
			iEditor->HandleTextChangedL();
			iModified = ETrue;
			}
		else
			rt.SetInsertCharFormatL(aFormat, aMask, iEditor->CursorPos());
		DrawDeferred();
		}

	void ApplyCurrentFormatToSelectionL()
		{
		TCharFormat fmt;
		TCharFormatMask mask;
		fmt.iFontSpec.iFontStyle.SetStrokeWeight(iFormatBold ? EStrokeWeightBold : EStrokeWeightNormal);
		mask.SetAttrib(EAttFontStrokeWeight);
		fmt.iFontSpec.iFontStyle.SetPosture(iFormatItalic ? EPostureItalic : EPostureUpright);
		mask.SetAttrib(EAttFontPosture);
		fmt.iFontPresentation.iUnderline = iFormatUnderline ? EUnderlineOn : EUnderlineOff;
		mask.SetAttrib(EAttFontUnderline);
		fmt.iFontPresentation.iStrikethrough = iFormatStrike ? EStrikethroughOn : EStrikethroughOff;
		mask.SetAttrib(EAttFontStrikethrough);
		ApplyCharFormatHereL(fmt, mask);
		}

	void SetAlignmentL(CParaFormat::TAlignment aAlign)
		{
		CRichText& rt = *iEditor->RichText();
		TInt curPos = iEditor->CursorPos();
		CParaFormat* pf = CParaFormat::NewLC();
		TParaFormatMask mask;
		pf->iHorizontalAlignment = aAlign;
		mask.SetAttrib(EAttAlignment);
		rt.ApplyParaFormatL(pf, mask, curPos, 1);
		CleanupStack::PopAndDestroy(pf);
		iEditor->HandleTextChangedL();
		iModified = ETrue;
		DrawDeferred();
		TBuf<24> msg;
		switch (aAlign)
			{
			case CParaFormat::ELeftAlign: msg.Copy(_L("Align: Left")); break;
			case CParaFormat::ECenterAlign: msg.Copy(_L("Align: Center")); break;
			case CParaFormat::ERightAlign: msg.Copy(_L("Align: Right")); break;
			default: msg.Copy(_L("Align: Justify")); break;
			}
		Message(msg);
		}

	void SetHeadingL(TInt aLevel)
		{
		CRichText& rt = *iEditor->RichText();
		TCursorSelection sel = iEditor->Selection();
		TInt from = Min(sel.iCursorPos, sel.iAnchorPos);
		TInt length = sel.Length();
		if (length == 0)
			{
			// no selection: the paragraph of the cursor (2026-12-02: was the whole document)
			const TInt para = rt.CharPosOfParagraph(length, rt.ParagraphNumberForPos(from));
			from = para;
			}
		if (length == 0) length = 1;
		TCharFormat fmt;
		TCharFormatMask mask;
		switch (aLevel)
			{
		case 1:
			fmt.iFontSpec.iHeight = KSizeH1;
			fmt.iFontSpec.iFontStyle.SetStrokeWeight(EStrokeWeightBold);
			mask.SetAttrib(EAttFontHeight);
			mask.SetAttrib(EAttFontStrokeWeight);
			break;
		case 2:
			fmt.iFontSpec.iHeight = KSizeH2;
			fmt.iFontSpec.iFontStyle.SetStrokeWeight(EStrokeWeightBold);
			mask.SetAttrib(EAttFontHeight);
			mask.SetAttrib(EAttFontStrokeWeight);
			break;
		case 3:
			fmt.iFontSpec.iHeight = KSizeH3;
			fmt.iFontSpec.iFontStyle.SetStrokeWeight(EStrokeWeightBold);
			fmt.iFontSpec.iFontStyle.SetPosture(EPostureItalic);
			mask.SetAttrib(EAttFontHeight);
			mask.SetAttrib(EAttFontStrokeWeight);
			mask.SetAttrib(EAttFontPosture);
			break;
		default:
			fmt.iFontSpec.iHeight = KSizeNormal;
			fmt.iFontSpec.iFontStyle.SetStrokeWeight(EStrokeWeightNormal);
			fmt.iFontSpec.iFontStyle.SetPosture(EPostureUpright);
			mask.SetAttrib(EAttFontHeight);
			mask.SetAttrib(EAttFontStrokeWeight);
			mask.SetAttrib(EAttFontPosture);
			break;
			}
		rt.ApplyCharFormatL(fmt, mask, from, length);
		iEditor->HandleTextChangedL();
		iModified = ETrue;
		DrawDeferred();
		TBuf<16> msg;
		if (aLevel) msg.Format(_L("Heading %d"), aLevel);
		else msg.Copy(_L("Normal text"));
		Message(msg);
		}

	void SetFontSizeL(TInt aTwips)
		{
		TCharFormat fmt;
		TCharFormatMask mask;
		fmt.iFontSpec.iHeight = aTwips;
		mask.SetAttrib(EAttFontHeight);
		ApplyCharFormatHereL(fmt, mask);
		TBuf<16> msg;
		msg.Format(_L("Size: %d pt"), aTwips / 20);
		Message(msg);
		}

	void SetTextColorL(TRgb aColor)
		{
		TCharFormat fmt;
		TCharFormatMask mask;
		fmt.iFontPresentation.iTextColor = aColor;
		mask.SetAttrib(EAttColor);
		ApplyCharFormatHereL(fmt, mask);
		}

	void ToggleBulletL()
		{
		CRichText& rt = *iEditor->RichText();
		TInt curPos = iEditor->CursorPos();
		// simple toggle: insert or remove bullet char at paragraph start
		// find paragraph start
		TInt pStart = curPos;
		while (pStart > 0)
			{
			TPtrC c = rt.Read(pStart - 1, 1);
			if (c[0] == KParagraph || c[0] == 0x2028) break;
			--pStart;
			}
		TPtrC first = rt.Read(pStart, Min(2, rt.DocumentLength() - pStart));
		if (first.Length() >= 2 && first[0] == 0x2022 && first[1] == ' ')
			{
			rt.DeleteL(pStart, 2);
			iEditor->HandleTextChangedL();
			Message(_L("Bullet removed"));
			}
		else
			{
			rt.InsertL(pStart, _L("\x2022 "));
			iEditor->HandleTextChangedL();
			Message(_L("Bullet added"));
			}
		iModified = ETrue;
		DrawDeferred();
		}

	void UndoL()
		{
		iEditor->UndoL();
		iModified = ETrue;
		Message(_L("Undo"));
		DrawDeferred();
		}

	void WordCountL()
		{
		HBufC* text = iEditor->GetTextInHBufL();
		if (!text) { Message(_L("0 words")); return; }
		CleanupStack::PushL(text);
		TInt words = 0;
		TInt chars = text->Length();
		TBool inWord = EFalse;
		for (TInt i = 0; i < chars; ++i)
			{
			TChar c = (*text)[i];
			if (c.IsSpace() || c == KParagraph || c == 0x2028)
				{ inWord = EFalse; }
			else if (!inWord)
				{ inWord = ETrue; ++words; }
			}
		CleanupStack::PopAndDestroy(text);
		TBuf<48> msg;
		msg.Format(_L("%d words, %d chars"), words, chars);
		Message(msg);
		}

	// ---- menu ----
	void MenuItemL(TInt aItem)
		{
		// separators do nothing
		if (aItem == EMenuSep1 || aItem == EMenuSep2 || aItem == EMenuSep3 || aItem == EMenuSep4)
			return;
		SetMode(EEdit);
		switch (aItem)
			{
		case EMenuMark:
			iMarking = !iMarking;
			Message(iMarking ? _L("Marking: arrows select") : _L("Marking off"));
			break;
		case EMenuOpen:   AskSaveThenL(EAfterOpen); break;
		case EMenuSave:   SaveOrAskNameL(); break;
		case EMenuSaveAs:
			PromptL(EPromptSaveAs, _L("Save as:"),
				iFile.Length() ? TParsePtrC(iFile).NameAndExt() : TPtrC(KUntitled));
			break;
		case EMenuNew:    AskSaveThenL(EAfterNew); break;
		case EMenuBold:   ToggleBoldL(); break;
		case EMenuItalic: ToggleItalicL(); break;
		case EMenuUnderline: ToggleUnderlineL(); break;
		case EMenuStrike: ToggleStrikeL(); break;
		case EMenuAlignL: SetAlignmentL(CParaFormat::ELeftAlign); break;
		case EMenuAlignC: SetAlignmentL(CParaFormat::ECenterAlign); break;
		case EMenuAlignR: SetAlignmentL(CParaFormat::ERightAlign); break;
		case EMenuHeading1: SetHeadingL(1); break;
		case EMenuHeading2: SetHeadingL(2); break;
		case EMenuHeading3: SetHeadingL(3); break;
		case EMenuNormal:   SetHeadingL(0); break;
		case EMenuBullet:   ToggleBulletL(); break;
		case EMenuSizeSmall:  SetFontSizeL(KSizeSmall); break;
		case EMenuSizeNormal: SetFontSizeL(KSizeNormal); break;
		case EMenuSizeLarge:  SetFontSizeL(KSizeLarge); break;
		case EMenuSizeHuge:   SetFontSizeL(KSizeHuge); break;
		case EMenuColorBlack: SetTextColorL(KRgbBlack); break;
		case EMenuColorRed:   SetTextColorL(KRgbRed); break;
		case EMenuColorBlue:  SetTextColorL(KRgbBlue); break;
		case EMenuColorGreen: SetTextColorL(TRgb(0, 128, 0)); break;
		case EMenuFind:
			if (iFind.Length()) PromptL(EPromptFind, _L("Find:"), iFind);
			else PromptL(EPromptFind, _L("Find:"), KNullDesC);
			break;
		case EMenuFindNext:
			if (iFind.Length()) FindL();
			else PromptL(EPromptFind, _L("Find:"), KNullDesC);
			break;
		case EMenuReplace:
			PromptL(EPromptReplace, _L("Replace:"), KNullDesC);
			break;
		case EMenuWordCount: WordCountL(); break;
		case EMenuUndo:   UndoL(); break;
		case EMenuExit:   ExitL(); break;
			}
		}

	// ---- find / replace ----
	void FindL()
		{
		TInt from = iEditor->CursorPos();
		TInt at = iEditor->FindTextL(&iFind, from, CEikEdwin::ENoBusyMessage);
		if (at == KErrNotFound && from > 0)
			at = iEditor->FindTextL(&iFind, 0, CEikEdwin::ENoBusyMessage);
		if (at == KErrNotFound) { Message(_L("Not found")); return; }
		iEditor->SetSelectionL(at + iFind.Length(), at);
		}

	void ReplaceL()
		{
		if (!iFind.Length() || !iReplace.Length()) return;
		CRichText& rt = *iEditor->RichText();
		TInt count = 0;
		TInt at = 0;
		while (at >= 0 && at <= rt.DocumentLength())
			{
			at = iEditor->FindTextL(&iFind, at, CEikEdwin::ENoBusyMessage);
			if (at == KErrNotFound) break;
			rt.DeleteL(at, iFind.Length());
			rt.InsertL(at, iReplace);
			at += iReplace.Length();
			++count;
			}
		if (count > 0)
			{
			iEditor->HandleTextChangedL();
			iModified = ETrue;
			}
		TBuf<32> msg;
		msg.Format(_L("Replaced %d"), count);
		Message(msg);
		}

	// ---- prompt ----
	void PromptL(TPromptFor aFor, const TDesC& aLabel, const TDesC& aText)
		{
		iPromptFor = aFor;
		iPromptText = aLabel;
		iInput->SetTextL(&aText);
		iInput->SetSelectionL(aText.Length(), 0);
		SetMode(EPrompt);
		}

	void PromptDoneL()
		{
		HBufC* text = iInput->GetTextInHBufL();
		if (!text || !text->Length()) { delete text; return; }
		CleanupStack::PushL(text);
		SetMode(EEdit);
		if (iPromptFor == EPromptFind)
			{
			iFind = text->Left(iFind.MaxLength());
			FindL();
			}
		else if (iPromptFor == EPromptReplace)
			{
			if (!iFind.Length())
				{
				// first prompt was for the search term
				iFind = text->Left(iFind.MaxLength());
				CleanupStack::PopAndDestroy(text);
				PromptL(EPromptReplace, _L("Replace with:"), KNullDesC);
				return;
				}
			else
				{
				iReplace = text->Left(iReplace.MaxLength());
				ReplaceL();
				iFind.Zero();
				}
			}
		else
			{
			TFileName name(Folder());
			name.Append(text->Left(name.MaxLength() - name.Length() - 6));
			if (!TParsePtrC(name).ExtPresent())
				{
				// .docx by default (the user, 2026-12-03); .txt only for a document opened from a .txt
				if (!iIsDocx && iFile.Length() && TParsePtrC(iFile).Ext().CompareF(KTxtExt) == 0)
					name.Append(KTxtExt);
				else
					name.Append(KDocxExt);
				}
			TEntry e;
			if (name.CompareF(iFile) != 0 && iCoeEnv->FsSession().Entry(name, e) == KErrNone)
				{
				iPendingName = name;
				TBuf<80> q(_L("Replace "));
				q.Append(TParsePtrC(name).NameAndExt().Left(60));
				q.Append('?');
				AskL(EQuestionReplace, q);
				}
			else
				SaveToL(name);
			}
		CleanupStack::PopAndDestroy(text);
		}

	// ---- questions ----
	void AskSaveThenL(TAfter aAfter)
		{
		iAfter = aAfter;
		if (iModified) AskL(EQuestionSaveChanges, _L("Save changes?"));
		else ContinueL();
		}

	void AskL(TQuestion aQuestion, const TDesC& aText)
		{
		iQuestion = aQuestion;
		iPromptText = aText.Left(iPromptText.MaxLength());
		SetMode(EQuestion);
		}

	void AnswerL(TBool aYes)
		{
		SetMode(EEdit);
		if (iQuestion == EQuestionReplace)
			{ if (aYes) SaveToL(iPendingName); else iAfter = EAfterNothing; return; }
		if (aYes) SaveOrAskNameL();
		else ContinueL();
		}

	void ContinueL()
		{
		const TAfter after = iAfter;
		iAfter = EAfterNothing;
		switch (after)
			{
		case EAfterExit:
			static_cast<CEikAppUi*>(iCoeEnv->AppUi())->HandleCommandL(EEikCmdExit);
			break;
		case EAfterOpen: OpenPickerL(Folder()); break;
		case EAfterNew:
			{
			CRichText& rt = *iEditor->RichText();
			rt.Reset();
			iEditor->HandleTextChangedL();
			}
			iFile.Zero();
			iIsDocx = EFalse;
			iModified = EFalse;
			DrawDeferred();
			break;
		default: break;
			}
		}

	// ---- file picker ----
	TFileName Folder() const
		{
		if (iFile.Length()) return TParsePtrC(iFile).DriveAndPath();
		TVolumeInfo v;
		return TFileName(iCoeEnv->FsSession().Volume(v, EDriveE) == KErrNone ? _L("E:\\") : _L("C:\\"));
		}

	void OpenPickerL(const TDesC& aFolder)
		{
		iPick.ResetAndDestroy();
		iPickSel = 0; iPickTop = 0;
		iPickFolder = aFolder;
		RFs& fs = iCoeEnv->FsSession();
		if (!aFolder.Length())
			{
			const TText drives[] = { 'C', 'E' };
			for (TInt i = 0; i < 2; ++i)
				{
				TVolumeInfo v;
				if (fs.Volume(v, drives[i] - 'A') != KErrNone) continue;
				TPickEntry* e = new (ELeave) TPickEntry;
				e->iName.Append(drives[i]); e->iName.Append(_L(":"));
				e->iFolder = ETrue;
				iPick.AppendL(e);
				}
			}
		else
			{
			CDir* dir = NULL;
			if (fs.GetDir(aFolder, KEntryAttMaskSupported, ESortByName | EDirsFirst, dir) == KErrNone)
				{
				CleanupStack::PushL(dir);
				for (TInt i = 0; i < dir->Count(); ++i)
					{
					const TEntry& en = (*dir)[i];
					if (en.IsHidden() || en.IsSystem()) continue;
					TBool show = en.IsDir();
					if (!show)
						{
						TInt dot = en.iName.LocateReverse('.');
						if (dot != KErrNotFound)
							{
							TPtrC ext(en.iName.Mid(dot));
							for (TInt k = 0; !show && k < TInt(sizeof(KTextExts) / sizeof(KTextExts[0])); ++k)
								show = ext.CompareF(TPtrC(KTextExts[k])) == 0;
							}
						}
					if (!show) continue;
					TPickEntry* e = new (ELeave) TPickEntry;
					e->iName = en.iName; e->iFolder = en.IsDir();
					iPick.AppendL(e);
					}
				CleanupStack::PopAndDestroy(dir);
				}
			}
		SetMode(EPicker);
		}

	void PickerKeyL(TUint aCode)
		{
		const TInt n = iPick.Count();
		if ((aCode == EKeyUpArrow || aCode == EKeyDownArrow) && n)
			{
			iPickSel = (iPickSel + (aCode == EKeyUpArrow ? n - 1 : 1)) % n;
			DrawDeferred();
			}
		else if ((aCode == EKeyDevice0 || FpUi::IsSelect(aCode)) && n)
			{
			const TPickEntry& e = *iPick[iPickSel];
			TFileName path(iPickFolder);
			path.Append(e.iName);
			if (e.iFolder) { path.Append('\\'); OpenPickerL(path); }
			else { SetMode(EEdit); OpenL(path); }
			}
		else if (aCode == EKeyDevice1)
			{
			if (!iPickFolder.Length()) SetMode(EEdit);
			else
				{
				TFileName up(iPickFolder);
				up.SetLength(up.Length() - 1);
				const TInt slash = up.LocateReverse('\\');
				up.SetLength(slash >= 0 ? slash + 1 : 0);
				OpenPickerL(up.Length() > 3 || (up.Length() == 3 && up[2] == '\\') ? up : TFileName());
				}
			}
		}

	void DrawPicker(CWindowGc& aGc, const CFont& aFont, const TRect& aBody, TInt aLine) const
		{
		FpUi::Text(aGc, aFont, TRect(aBody.iTl, TSize(aBody.Width(), aLine)),
			iPickFolder.Length() ? TPtrC(iPickFolder) : TPtrC(_L("Drives")), -1, FpUi::Accent());
		const TInt rows = aBody.Height() / aLine - 1;
		if (!iPick.Count())
			{
			FpUi::Text(aGc, aFont, TRect(TPoint(aBody.iTl.iX, aBody.iTl.iY + aLine), TSize(aBody.Width(), aLine)),
				_L("(empty)"), 0, FpUi::Dim());
			return;
			}
		CWordView* self = const_cast<CWordView*>(this);
		if (iPickSel < iPickTop) self->iPickTop = iPickSel;
		else if (iPickSel >= iPickTop + rows) self->iPickTop = iPickSel - rows + 1;
		for (TInt i = iPickTop; i < iPick.Count() && i < iPickTop + rows; ++i)
			{
			const TRect row(TPoint(aBody.iTl.iX, aBody.iTl.iY + (i - iPickTop + 1) * aLine), TSize(aBody.Width(), aLine));
			if (i == iPickSel) FpUi::Highlight(aGc, row);
			TFileName name(iPick[i]->iName);
			if (iPick[i]->iFolder && iPickFolder.Length()) name.Insert(0, _L("[ ] "));
			TPtrC shown(name);
			while (shown.Length() > 1 && aFont.TextWidthInPixels(shown) > row.Width() - 12)
				shown.Set(shown.Left(shown.Length() - 1));
			FpUi::Text(aGc, aFont, row, shown, -1, i == iPickSel ? FpUi::SelectedText() : FpUi::Text());
			}
		}

	// ---- data ----
	CEikRichTextEditor* iEditor;
	CEikEdwin* iInput;
	CPeriodic* iMessageTimer;
	TMode iMode;
	TInt iMenuSel;
	TInt iMenuTop;
	TPromptFor iPromptFor;
	TBuf<80> iPromptText;
	TBuf<64> iMessage;
	TBuf<128> iFind;
	TBuf<128> iReplace;
	TFileName iFile;
	TFileName iPendingName;
	TBool iIsDocx;
	TBool iModified;
	TBool iLoading;
	TAfter iAfter;
	TQuestion iQuestion;
	TBool iFormatBold;
	TBool iMarking;			// "Mark text": the arrows extend the selection
	TInt iFontFileId;		// ClearlyU, added to the font server while the view lives (0: not added)
	TBool iFormatItalic;
	TBool iFormatUnderline;
	TBool iFormatStrike;
	RPointerArray<TPickEntry> iPick;
	TFileName iPickFolder;
	TInt iPickSel;
	TInt iPickTop;
	};

// ============ Avkon boilerplate ============

class CWordAppUi : public CAknAppUi
	{
public:
	void ConstructL()
		{
		BaseConstructL(ENoAppResourceFile | ENoScreenFurniture);
		iView = new (ELeave) CWordView;
		iView->SetMopParent(this);
		iView->ConstructL(ApplicationRect());
		AddToStackL(iView);
		if (iPendingFile.Length())
			iView->OpenL(iPendingFile);
		}
	~CWordAppUi()
		{
		if (iView) { RemoveFromStack(iView); delete iView; }
		}
	void HandleCommandL(TInt) { Exit(); }
	TBool ProcessCommandParametersL(TApaCommand, TFileName& aDocumentName, const TDesC8&)
		{
		return aDocumentName.Length() && ConeUtils::FileExists(aDocumentName);
		}
	void OpenFileL(const TDesC& aFile)
		{
		if (!iView) iPendingFile = aFile;
		else if (iView->File().CompareF(aFile) != 0) iView->OpenL(aFile);
		}
private:
	CWordView* iView;
	TFileName iPendingFile;
	};

class CWordDocument : public CAknDocument
	{
public:
	CWordDocument(CEikApplication& aApp) : CAknDocument(aApp) {}
	CFileStore* OpenFileL(TBool, const TDesC& aFilename, RFs&)
		{ if (iWordUi) iWordUi->OpenFileL(aFilename); return NULL; }
	void OpenFileL(CFileStore*& aFileStore, RFile& aFile)
		{ aFileStore = NULL; TFileName n; aFile.FullName(n); if (iWordUi) iWordUi->OpenFileL(n); }
private:
	CEikAppUi* CreateAppUiL()
		{ iWordUi = new (ELeave) CWordAppUi; return iWordUi; }
	CWordAppUi* iWordUi;
	};

class CWordApplication : public CAknApplication
	{
	TUid AppDllUid() const { return KUidFpWord; }
	CApaDocument* CreateDocumentL() { return new (ELeave) CWordDocument(*this); }
	};

EXPORT_C CApaApplication* NewApplication() { return new CWordApplication; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
