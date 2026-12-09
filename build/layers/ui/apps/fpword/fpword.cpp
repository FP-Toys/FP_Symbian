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
// The look (2026-12-08, the user: "Documents should look like S60"): a plain Avkon application with its own resource
// file (fpword.rss): the status pane's title, Options/Exit or Options/Back, the Options menu with cascades, Avkon's
// queries and notes, and standard lists (the home list, the file picker). Only the document (the rich text editor)
// and the sheet's grid are the application's own drawing.
// The home list (2026-12-09, the user: "make it look like Quickoffice's"): as Quickoffice's file manager on S60 3rd,
// a single list with small icons: Recent files, New document (a "Create:" list: Writer, Calc, Text), and the drives
// (C: Phone memory, E: Memory card), each opening the file list of that drive.
//
// Keys:
//   left soft key / select   Options menu (select in a sheet: edit the cell)
//   right soft key            Clear (with text, fpfep) / Back (without)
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
#include <aknlists.h>
#include <akntitle.h>
#include <aknnotewrappers.h>
#include <aknquerydialog.h>
#include <aknlistquerydialog.h>
#include <fbs.h>
#include <bitdev.h>
#include <bitstd.h>
#include <eikmenub.h>
#include <eikmenup.h>
#include <eikbtgpc.h>
#include <eikclbd.h>
#include <eikfrlbd.h>
#include <barsread.h>
#include <badesca.h>
#include <AknIconArray.h>
#include <AknIconUtils.h>
#include <gulicon.h>
#include <avkon.hrh>
#include <avkon.rsg>
#include <avkon.mbg>
#include <fpword.rsg>
#include "fpword.hrh"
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
// No limit on a file's size (2026-12-09; it was 2 MB, the file or its XML read whole into memory): a file is read a
// piece at a time (CByteWindow), and a document stops growing only when the heap has no room left for it
// (HeapHasRoom), showing what it has and saying so (EFpStrPartDoc)
const TInt KWindow = 64 * 1024;				// the reading window
const TInt KMaxWindow = 1024 * 1024;		// the window grows to this for one element (a paragraph, a row) larger than it
const TInt KHeadroom = 3 * 1024 * 1024;		// the heap kept free while a document is read: its layout, editing, a save
const TInt KMaxDocChars = 3 * 1024 * 1024;	// a document's text at most (6 MB of the 16 MB heap)
const TInt KCheckEvery = 16 * 1024;			// chars read between two looks at the heap
const TInt KMessageUs = 3000000;
const TText KParagraph = 0x2029;
// an unnamed file is titled after its kind (2026-12-07, the user: Word is "Writer", Excel "Calc"): EFpStrWriter, EFpStrCalc
_LIT(KDocxExt, ".docx");
_LIT(KTxtExt, ".txt");
_LIT(KXlsxExt, ".xlsx");
_LIT(KCsvExt, ".csv");

// font sizes in twips (1 pt = 20 twips)
const TInt KSizeNormal = 200;   // 10pt
const TInt KSizeSmall  = 160;   // 8pt
const TInt KSizeLarge  = 280;   // 14pt
const TInt KSizeHuge   = 400;   // 20pt
const TInt KSizeH1     = 480;   // 24pt
const TInt KSizeH2     = 360;   // 18pt
const TInt KSizeH3     = 280;   // 14pt

enum TMode { EEdit, EPicker, ESheet, EHome };
// the home list's rows (iHomeKinds: the drives only when they are there)
enum THomeRow { EHomeRecent, EHomeNew, EHomePhone, EHomeCard };
// the small icons of the lists (CWordView::MakeIconL draws them: a page for each kind of file, a folder, the phone, a
// memory card, a clock, a new page)
enum TIcon { EIcFolder, EIcWriter, EIcCalc, EIcPdf, EIcText, EIcPhone, EIcCard, EIcRecent, EIcNew, EIcCount };
const TInt KIconPx = 20;
const TInt KMaxRecent = 10;
_LIT(KPdfExt, ".pdf");
_LIT(KRecentFile, "recent.txt");	// in the private folder (C:\private\E0FB0080): a full path a line, UTF-8
enum TAfter { EAfterNothing, EAfterExit, EAfterOpen, EAfterNew, EAfterNewSheet, EAfterHome };

const TText* const KTextExts[] =
	{
	(const TText*)L".txt", (const TText*)L".docx", (const TText*)L".doc",
	(const TText*)L".log", (const TText*)L".md", (const TText*)L".xml",
	(const TText*)L".htm", (const TText*)L".html", (const TText*)L".csv", (const TText*)L".xlsx",
	(const TText*)L".pdf"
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
	if (tl <= 0 || aPos < 0) return KErrNotFound;
	const TUint8 first = aTag[0];
	const TUint8* p = aBuf.Ptr();
	for (TInt i = aPos; i <= bl - tl; ++i)
		{
		// the first byte alone first: this runs over every byte of a document's XML
		if (p[i] != first || Mem::Compare(p + i, tl, aTag.Ptr(), tl) != 0)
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
// Everything goes through a buffer (iOut), so many small writes (a document's tags) are one file write in 16 KB. An
// entry is either given whole (AddEntryL) or written as it is made (BeginEntryL, AppendL..., EndEntryL: 2026-12-09,
// a big document is not built in memory first), its CRC and size patched into its local header at the end.
class CZipWriter : public CBase
	{
public:
	static CZipWriter* NewLC(RFs& aFs, const TDesC& aPath)
		{
		CZipWriter* self = new (ELeave) CZipWriter;
		CleanupStack::PushL(self);
		User::LeaveIfError(self->iFile.Replace(aFs, aPath, EFileWrite));
		self->iOut = HBufC8::NewL(KOutBuf);
		for (TUint32 n = 0; n < 256; ++n)
			{
			TUint32 c = n;
			for (TInt b = 0; b < 8; ++b)
				c = (c >> 1) ^ (0xEDB88320 & (-(TInt32)(c & 1)));
			self->iCrcTable[n] = c;
			}
		return self;
		}
	~CZipWriter() { iFile.Close(); delete iOut; iEntries.Close(); }

	void AddEntryL(const TDesC8& aName, const TDesC8& aData)
		{
		BeginEntryL(aName);
		AppendL(aData);
		EndEntryL();
		}

	void BeginEntryL(const TDesC8& aName)
		{
		iCur.iOffset = iOffset;
		iCur.iName.Copy(aName.Left(iCur.iName.MaxLength()));
		iCur.iSize = 0;
		iCur.iCrc = 0xFFFFFFFF;
		WriteU32L(0x04034b50);
		WriteU16L(20);
		WriteU16L(0);
		WriteU16L(0);
		WriteU16L(0);
		WriteU16L(KDosDate);
		WriteU32L(0);	// CRC, sizes: EndEntryL
		WriteU32L(0);
		WriteU32L(0);
		WriteU16L(iCur.iName.Length());
		WriteU16L(0);
		WriteRawL(iCur.iName);
		}

	// the current entry's data, a piece at a time
	void AppendL(const TDesC8& aData)
		{
		TUint32 crc = iCur.iCrc;
		for (TInt i = 0; i < aData.Length(); ++i)
			crc = iCrcTable[(crc ^ aData[i]) & 0xFF] ^ (crc >> 8);
		iCur.iCrc = crc;
		iCur.iSize += aData.Length();
		WriteRawL(aData);
		}

	void EndEntryL()
		{
		iCur.iCrc = ~iCur.iCrc;
		FlushL();
		TBuf8<12> b;
		const TUint32 v[3] = { iCur.iCrc, (TUint32)iCur.iSize, (TUint32)iCur.iSize };
		for (TInt i = 0; i < 3; ++i)
			for (TInt s = 0; s < 32; s += 8)
				b.Append((v[i] >> s) & 0xFF);
		User::LeaveIfError(iFile.Write(iCur.iOffset + 14, b));
		TInt end = 0;
		User::LeaveIfError(iFile.Seek(ESeekEnd, end));
		iEntries.AppendL(iCur);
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
		FlushL();
		User::LeaveIfError(iFile.Flush());
		}

private:
	// 2026-01-01: a zero DOS date is invalid and some readers reject it
	enum { KDosDate = (46 << 9) | (1 << 5) | 1, KOutBuf = 16 * 1024 };
	struct TEntry
		{
		TInt iOffset;
		TBuf8<256> iName;
		TInt iSize;
		TUint32 iCrc;
		};

	void FlushL()
		{
		if (iOut->Length()) User::LeaveIfError(iFile.Write(*iOut));
		iOut->Des().Zero();
		}

	void WriteU16L(TUint16 aVal)
		{
		TBuf8<2> b;
		b.Append(aVal & 0xFF);
		b.Append((aVal >> 8) & 0xFF);
		WriteRawL(b);
		}

	void WriteU32L(TUint32 aVal)
		{
		TBuf8<4> b;
		b.Append(aVal & 0xFF);
		b.Append((aVal >> 8) & 0xFF);
		b.Append((aVal >> 16) & 0xFF);
		b.Append((aVal >> 24) & 0xFF);
		WriteRawL(b);
		}

	void WriteRawL(const TDesC8& aData)
		{
		iOffset += aData.Length();
		TPtr8 out = iOut->Des();
		if (out.Length() + aData.Length() > out.MaxLength())
			{
			FlushL();
			if (aData.Length() >= out.MaxLength())
				{
				User::LeaveIfError(iFile.Write(aData));
				return;
				}
			}
		iOut->Des().Append(aData);
		}

	RFile iFile;
	HBufC8* iOut;
	TInt iOffset;
	TEntry iCur;
	RArray<TEntry> iEntries;
	TUint32 iCrcTable[256];
	};

// --- reading a big file a piece at a time (2026-12-09) ---
// A window on a stream of bytes: a zip member, inflated as it is read (RZipFileMemberReaderStream: CZipFile itself
// reads only the central directory, and a member's compressed bytes 1 KB at a time), or a plain file. The readers take
// one element (a paragraph, a table row, a cell, a line) at a time from it, so neither the file nor its XML is ever in
// memory whole: a .docx of 30 MB of pictures costs its document.xml's window, not 30 MB.
class CByteWindow : public CBase
	{
public:
	static CByteWindow* NewLC(RZipFileMemberReaderStream* aStream, RFile* aFile, TInt aTotal)
		{
		CByteWindow* self = new (ELeave) CByteWindow;
		CleanupStack::PushL(self);
		self->iStream = aStream;
		self->iFile = aFile;
		self->iTotal = Max(aTotal, 0);
		self->iBuf = HBufC8::NewL(KWindow);
		return self;
		}
	~CByteWindow() { delete iBuf; }
	// what is read and not yet taken; a pointer into it holds only until the next MoreL
	TPtrC8 Data() const { return iBuf->Mid(iStart); }
	void Consume(TInt aBytes) { iStart = Min(iStart + Max(aBytes, 0), iBuf->Length()); }
	TBool Eof() const { return iRead >= iTotal; }
	TInt Total() const { return iTotal; }
	// how far through the source, 0..100
	TInt Percent() const { return iTotal ? TInt(TInt64(iRead) * 100 / iTotal) : 100; }
	// more bytes after Data(); EFalse at the end of the source, or when one element would need more than KMaxWindow
	TBool MoreL()
		{
		if (Eof()) return EFalse;
		if (iStart)
			{
			iBuf->Des().Delete(0, iStart);
			iStart = 0;
			}
		if (iBuf->Length() == iBuf->Des().MaxLength())
			{
			if (iBuf->Length() >= KMaxWindow) return EFalse;
			iBuf = iBuf->ReAllocL(Min(iBuf->Length() * 2, KMaxWindow));
			}
		TPtr8 all = iBuf->Des();
		const TInt want = Min(all.MaxLength() - all.Length(), iTotal - iRead);
		TPtr8 tail((TUint8*)all.Ptr() + all.Length(), 0, want);
		TInt err = iStream ? iStream->Read(tail, want) : iFile->Read(tail, want);
		if (err == KErrEof) err = KErrNone;
		User::LeaveIfError(err);
		if (!tail.Length())
			{
			iRead = iTotal;		// the source ended before its stated size
			return EFalse;
			}
		iRead += tail.Length();
		all.SetLength(all.Length() + tail.Length());
		return ETrue;
		}
private:
	RZipFileMemberReaderStream* iStream;	// not owned
	RFile* iFile;							// not owned
	HBufC8* iBuf;
	TInt iStart;
	TInt iRead;
	TInt iTotal;
	};

// room for KHeadroom more bytes on the heap: looked at as a document is read, so that it stops before the editor
// (its layout, an edit, a save) has nothing left. On the phone the heap's 16 MB may be more than the RAM can give: an
// allocation that fails says so either way
TBool HeapHasRoom()
	{
	TAny* p = User::Alloc(KHeadroom);
	if (!p) return EFalse;
	User::Free(p);
	return ETrue;
	}

// a tag name at aBuf[aAt] ('<' there) is aName, as a whole name (followed by '>', '/' or a space)
TBool IsTag(const TDesC8& aBuf, TInt aAt, const TDesC8& aName)
	{
	const TInt end = aAt + aName.Length();
	if (end >= aBuf.Length() || aBuf.Mid(aAt, aName.Length()).Compare(aName) != 0) return EFalse;
	const TUint8 c = aBuf[end];
	return c == '>' || c == '/' || c == ' ' || c == '\t' || c == '\r' || c == '\n';
	}

struct TPickEntry
	{
	TFileName iName;		// in Recent files: the full path
	TBool iFolder;
	};

// a file's icon by its extension
TInt IconOf(const TDesC& aName)
	{
	const TPtrC ext(TParsePtrC(aName).Ext());
	if (ext.CompareF(KXlsxExt) == 0 || ext.CompareF(KCsvExt) == 0) return EIcCalc;
	if (ext.CompareF(KPdfExt) == 0) return EIcPdf;
	if (ext.CompareF(KDocxExt) == 0 || ext.CompareF(_L(".doc")) == 0) return EIcWriter;
	return EIcText;
	}
}

#include "fpsheet.h"

// ============ the Word view ============

// what the view asks of the application UI
class MWordHost
	{
public:
	virtual void Quit() = 0;
	};

class CWordView : public CCoeControl, public MEikEdwinObserver
	{
public:
	CWordView(MWordHost& aHost) : iHost(aHost) {}
	~CWordView()
		{
		delete iEditor;
		if (iFontFileId)
			iCoeEnv->ScreenDevice()->RemoveFile(iFontFileId);
		delete iHomeList;
		delete iPickList;
		delete iStrings;
		iHomeKinds.Close();
		iPick.ResetAndDestroy();
		delete iSheet;
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		iStrings = iCoeEnv->ReadDesCArrayResourceL(R_FPWORD_STRINGS);
		ConstructListsL();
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
		SetRect(aRect);
		ActivateL();
		SetRect(aRect);
		ActivateL();
		// the home screen first (2026-12-07, the user): Writer, Calc, PDF and Text; a file named on the command line
		// is opened over it (CWordAppUi::ConstructL)
		SetMode(EHome);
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
		if (p.Ext().CompareF(KXlsxExt) == 0 || p.Ext().CompareF(KCsvExt) == 0)
			{
			OpenSheetL(aFile);
			if (iSheet && iFile.CompareF(aFile) == 0) AddRecentL(aFile);
			return;
			}
		CloseSheet();
		SetMode(EEdit);
		iDocImages = EFalse;
		iLoadTicks = User::NTickCount();
		iLoadingFile = aFile;
		iShownPercent = -1;
		iRunFlags = -1;
		iParaKey = -1;
		ShowPercent(0);
		if (p.Ext().CompareF(KDocxExt) == 0)
			OpenDocxL(aFile);
		else
			OpenTxtL(aFile);
		UpdateTitleL();
		if (iFile.CompareF(aFile) == 0) AddRecentL(aFile);
		RDebug::Printf("fpword: opened after %d ms", TInt(User::NTickCount() - iLoadTicks));
		}

	// ---- spreadsheets (fpsheet.h) ----
	void OpenSheetL(const TDesC& aFile)
		{
		RFs& fs = iCoeEnv->FsSession();
		CSheet* sheet = CSheet::NewL();
		CleanupStack::PushL(sheet);
		TInt err = KErrNone;
		if (TParsePtrC(aFile).Ext().CompareF(KXlsxExt) == 0)
			{
			TRAP(err, sheet->ReadXlsxL(fs, aFile));	// its own sheets, in place of the model's "Sheet1"
			}
		else
			{
			RFile f;
			err = f.Open(fs, aFile, EFileRead | EFileShareReadersOnly);
			if (err == KErrNone)
				{
				TRAP(err, sheet->ReadCsvL(f));
				f.Close();
				if (err == KErrNoMemory && sheet->Page().iCells.Count())
					{
					err = KErrNone;
					sheet->iPartial = ETrue;	// what was read is shown
					}
				}
			}
		if (err != KErrNone)
			{
			CleanupStack::PopAndDestroy(sheet);
			RDebug::Printf("fpword: cannot open the sheet (%d)", err);
			Message(Str(EFpStrCannotOpen));
			return;
			}
		CleanupStack::Pop(sheet);
		delete iSheet;
		iSheet = sheet;
		iFile = aFile;
		iIsDocx = EFalse;
		iDocImages = EFalse;
		iModified = EFalse;
		iNumberActive = EFalse;
		iPartialSource.Zero();
		RDebug::Printf("fpword: sheet read, %d cells in %d rows%s, heap %d", sheet->Page().iCells.Count(),
			sheet->Page().Rows(), sheet->iPartial ? " (in part)" : "", User::Heap().Size());
		SetMode(ESheet);
		if (sheet->iPartial)
			{
			// more rows (or columns) than a sheet has, or than the heap holds: shown as far as read, never saved over
			iPartialSource = aFile;
			Message(Str(EFpStrPartSheet));
			}
		}

	void NewSheetL()
		{
		CSheet* sheet = CSheet::NewL();
		delete iSheet;
		iSheet = sheet;
		iFile.Zero();
		iPartialSource.Zero();
		iDocImages = EFalse;
		iIsDocx = EFalse;
		iModified = EFalse;
		iNumberActive = EFalse;
		SetMode(ESheet);
		}

	void CloseSheet()
		{
		delete iSheet;
		iSheet = NULL;
		}

	TInt SaveSheetL(const TDesC& aName)
		{
		RFs& fs = iCoeEnv->FsSession();
		if (TParsePtrC(aName).Ext().CompareF(KCsvExt) == 0)
			{
			if (iSheet->PageCount() > 1) Message(Str(EFpStrCsvOneSheet));
			HBufC8* csv = iSheet->CsvLC();
			RFile f;
			TInt r = f.Replace(fs, aName, EFileWrite);
			if (r == KErrNone)
				{
				r = f.Write(*csv);
				f.Close();
				}
			CleanupStack::PopAndDestroy(csv);
			return r;
			}
		TRAPD(r, iSheet->WriteXlsxL(fs, aName));
		return r;
		}

	void EditCellL(const TDesC& aStart, TBool aKeep)
		{
		TBuf<8> label;
		FpSheet::CellName(iSheet->iRow, iSheet->iCol, label);
		label.Append(':');
		const CSheetCell* c = iSheet->Page().Find(iSheet->iRow, iSheet->iCol);
		TBuf<255> text(aKeep && c ? c->iRaw->Left(255) : aStart.Left(255));
		if (QueryTextL(label, text, ETrue))
			CellDoneL(text);
		}

	void CellDoneL(const TDesC& aText)
		{
		iSheet->Page().SetL(iSheet->iRow, iSheet->iCol, aText);
		iSheet->MoveBy(1, 0);
		SetModified();
		SetMode(ESheet);
		}

	// a number typed straight into the current cell: the keys stay with the view (no editor, so no letters from
	// the keypad's taps): digits, * the decimal point, # the sign; select or an arrow puts it in, Clear deletes
	TKeyResponse NumberKeyL(TUint aCode)
		{
		if (aCode >= '0' && aCode <= '9')
			{ if (iNumber.Length() < iNumber.MaxLength()) iNumber.Append(TChar(aCode)); }
		else if (aCode == '*')
			{ if (iNumber.Locate('.') < 0 && iNumber.Length() < iNumber.MaxLength()) iNumber.Append('.'); }
		else if (aCode == '#')
			{ if (iNumber.Length() && iNumber[0] == '-') iNumber.Delete(0, 1); else iNumber.Insert(0, _L("-")); }
		else if (aCode == EKeyBackspace)
			{
			iNumber.SetLength(Max(0, iNumber.Length() - 1));
			if (!iNumber.Length()) { iNumberActive = EFalse; UpdateCbaL(); }
			}
		else if (FpUi::IsSelect(aCode) || aCode == EKeyUpArrow || aCode == EKeyDownArrow
				|| aCode == EKeyLeftArrow || aCode == EKeyRightArrow)
			{
			iNumberActive = EFalse;
			UpdateCbaL();
			iSheet->Page().SetL(iSheet->iRow, iSheet->iCol, iNumber);
			SetModified();
			switch (aCode)
				{
			case EKeyUpArrow:    iSheet->MoveBy(-1, 0); break;
			case EKeyLeftArrow:  iSheet->MoveBy(0, -1); break;
			case EKeyRightArrow: iSheet->MoveBy(0, 1); break;
			default:             iSheet->MoveBy(1, 0); break;
				}
			}
		else
			return EKeyWasConsumed;
		DrawDeferred();
		return EKeyWasConsumed;
		}

	TKeyResponse SheetKeyL(TUint aCode)
		{
		if (iNumberActive) return NumberKeyL(aCode);
		switch (aCode)
			{
		case EKeyUpArrow:    iSheet->MoveBy(-1, 0); break;
		case EKeyDownArrow:  iSheet->MoveBy(1, 0); break;
		case EKeyLeftArrow:  iSheet->MoveBy(0, -1); break;
		case EKeyRightArrow: iSheet->MoveBy(0, 1); break;
		case EKeyBackspace: case EKeyDelete:
			if (iSheet->Page().Find(iSheet->iRow, iSheet->iCol))
				{
				iSheet->Page().SetL(iSheet->iRow, iSheet->iCol, KNullDesC);
				SetModified();
				}
			break;
		default:
			if (FpUi::IsSelect(aCode)) { EditCellL(KNullDesC, ETrue); return EKeyWasConsumed; }
			// a digit starts a number in the cell, * a formula
			if (aCode >= '0' && aCode <= '9')
				{
				iNumber.Zero();
				iNumberActive = ETrue;
				UpdateCbaL();
				return NumberKeyL(aCode);
				}
			if (aCode == '*') { EditCellL(_L("="), EFalse); return EKeyWasConsumed; }
			return EKeyWasNotConsumed;
			}
		DrawDeferred();
		return EKeyWasConsumed;
		}

	TMode HomeMode() const { return iSheet ? ESheet : EEdit; }

	const TDesC& File() const { return iFile; }

	void ExitL() { AskSaveThenL(EAfterExit); }

private:
	// ---- CCoeControl ----
	TInt CountComponentControls() const { return 3; }
	CCoeControl* ComponentControl(TInt aIndex) const
		{
		if (aIndex == 0) return iEditor;
		return aIndex == 1 ? static_cast<CCoeControl*>(iHomeList) : static_cast<CCoeControl*>(iPickList);
		}

	void SizeChanged() { Layout(); }

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		const TUint code = aKey.iCode;
		switch (iMode)
			{
		case EHome:
			if (aType == EEventKey && FpUi::IsSelect(code))
				{
				HomeChooseL(iHomeList->CurrentItemIndex());
				return EKeyWasConsumed;
				}
			return iHomeList->OfferKeyEventL(aKey, aType);
		case EPicker:
			if (aType == EEventKey && FpUi::IsSelect(code))
				{
				PickOpenL();
				return EKeyWasConsumed;
				}
			return iPickList->OfferKeyEventL(aKey, aType);
		case ESheet:
			return aType == EEventKey ? SheetKeyL(code) : EKeyWasConsumed;
		default:
			break;
			}
		// the document (the soft keys are the CBA's: CommandL)
		if (aType != EEventKey)
			return iEditor->OfferKeyEventL(aKey, aType);
		if (code == EKeyDevice3 || code == EKeyOK)
			{
			// the selection key opens Options, as in S60's Notepad
			iEikonEnv->AppUiFactory()->MenuBar()->TryDisplayMenuBarL();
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
		}

	// only the sheet's grid is drawn here: the lists and the editor cover the rest
	void Draw(const TRect& aRect) const
		{
		CWindowGc& gc = SystemGc();
		if (iMode != ESheet || !iSheet)
			{
			gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
			gc.SetBrushColor(KRgbWhite);
			gc.Clear(aRect);
			return;
			}
		const CFont& font = *iCoeEnv->NormalFont();
		const TInt line = FpUi::LineHeight(font);
		iSheet->Draw(gc, font, Rect(), line);
		if (iNumberActive)
			{
			// the number being typed, over the address band
			const TRect band(Rect().iTl, TSize(Rect().Width(), line));
			FpUi::Fill(gc, band, FpUi::Band());
			TBuf<48> typed;
			FpSheet::CellName(iSheet->iRow, iSheet->iCol, typed);
			typed.Append(_L(": "));
			typed.Append(iNumber);
			typed.Append('_');
			FpUi::Text(gc, font, band, typed, FpUi::Leading(), FpUi::Accent());
			}
		}

	// ---- the lists: the home list (2026-12-09: Quickoffice's, a single list with small icons) and the file picker
	// (also Recent files), both with the icons drawn here ----
	void ConstructListsL()
		{
		iHomeList = new (ELeave) CAknSingleGraphicStyleListBox;
		iHomeList->SetContainerWindowL(*this);
		iHomeList->ConstructL(this, EAknListBoxSelectionList);
		iHomeList->CreateScrollBarFrameL(ETrue);
		iHomeList->ScrollBarFrame()->SetScrollBarVisibilityL(CEikScrollBarFrame::EOff, CEikScrollBarFrame::EAuto);
		iHomeList->ItemDrawer()->ColumnData()->SetIconArray(IconsL());
		FillHomeL();

		iPickList = new (ELeave) CAknSingleGraphicStyleListBox;
		iPickList->SetContainerWindowL(*this);
		iPickList->ConstructL(this, EAknListBoxSelectionList);
		iPickList->CreateScrollBarFrameL(ETrue);
		iPickList->ScrollBarFrame()->SetScrollBarVisibilityL(CEikScrollBarFrame::EOff, CEikScrollBarFrame::EAuto);
		iPickList->View()->SetListEmptyTextL(Str(EFpStrNoFiles));
		iPickList->ItemDrawer()->ColumnData()->SetIconArray(IconsL());
		}

	// the home list's rows, as Quickoffice's: Recent files (when there are any), New document, then each drive that is
	// there (C: the phone, E: the card). Made again each time the list comes back (a file opened since: Recent files)
	void FillHomeL()
		{
		RFs& fs = iCoeEnv->FsSession();
		const TInt current = iHomeKinds.Count() ? iHomeKinds[Max(0, iHomeList->CurrentItemIndex())] : -1;
		iHomeKinds.Reset();
		CDesCArray* recent = ReadRecentL();
		if (recent->Count()) iHomeKinds.AppendL(EHomeRecent);
		delete recent;
		iHomeKinds.AppendL(EHomeNew);
		iHomeKinds.AppendL(EHomePhone);
		TVolumeInfo v;
		if (fs.Volume(v, EDriveE) == KErrNone)
			iHomeKinds.AppendL(EHomeCard);
		CDesCArray* items = static_cast<CDesCArray*>(iHomeList->Model()->ItemTextArray());
		items->Reset();
		for (TInt i = 0; i < iHomeKinds.Count(); ++i)
			{
			TBuf<96> text;
			TInt icon = EIcRecent;
			switch (iHomeKinds[i])
				{
			case EHomeRecent: text.Copy(Str(EFpStrRecent).Left(80)); break;
			case EHomeNew: text.Copy(Str(EFpStrNewDocument).Left(80)); icon = EIcNew; break;
			case EHomePhone: Format(text, EFpStrPhoneMemory, _L("C")); icon = EIcPhone; break;
			default: Format(text, EFpStrMemoryCard, _L("E")); icon = EIcCard; break;
				}
			TBuf<100> row;
			row.AppendNum(icon);
			row.Append('\t');
			row.Append(text);
			items->AppendL(row);
			}
		iHomeList->HandleItemRemovalL();	// the rows may be fewer than before
		iHomeList->HandleItemAdditionL();
		const TInt at = iHomeKinds.Find(current);
		iHomeList->SetCurrentItemIndex(at >= 0 ? at : 0);
		}

	// every icon (TIcon order), for one list (the list owns the array)
	CArrayPtr<CGulIcon>* IconsL()
		{
		CAknIconArray* icons = new (ELeave) CAknIconArray(EIcCount);
		CleanupStack::PushL(icons);
		for (TInt i = 0; i < EIcCount; ++i)
			{
			CGulIcon* icon = MakeIconL(i);
			CleanupStack::PushL(icon);
			icons->AppendL(icon);
			CleanupStack::Pop(icon);
			}
		CleanupStack::Pop(icons);
		return icons;
		}

	// an icon, drawn: small and plain, as the file type icons of an S60 list (no SVG engine in this build, and the
	// menu's tiles are the applications'). The mask is the same drawing in white on black
	// a colour written as 0xRRGGBB (TRgb(TUint32) reads 0xBBGGRR)
	static TRgb Rgb(TUint32 aRgb) { return TRgb((aRgb >> 16) & 0xFF, (aRgb >> 8) & 0xFF, aRgb & 0xFF); }

	static CGulIcon* MakeIconL(TInt aKind)
		{
		const TSize size(KIconPx, KIconPx);
		CFbsBitmap* bitmap = new (ELeave) CFbsBitmap;
		CleanupStack::PushL(bitmap);
		User::LeaveIfError(bitmap->Create(size, EColor16MU));
		CFbsBitmap* mask = new (ELeave) CFbsBitmap;
		CleanupStack::PushL(mask);
		User::LeaveIfError(mask->Create(size, EGray256));
		DrawIconL(*bitmap, aKind, EFalse);
		DrawIconL(*mask, aKind, ETrue);
		CGulIcon* icon = CGulIcon::NewL(bitmap, mask);
		CleanupStack::Pop(2, bitmap);
		return icon;
		}

	static void DrawIconL(CFbsBitmap& aBitmap, TInt aKind, TBool aMask)
		{
		CFbsBitmapDevice* dev = CFbsBitmapDevice::NewL(&aBitmap);
		CleanupStack::PushL(dev);
		CFbsBitGc* gc = NULL;
		User::LeaveIfError(dev->CreateContext(gc));
		CleanupStack::PushL(gc);
		gc->SetBrushStyle(CGraphicsContext::ESolidBrush);
		gc->SetBrushColor(aMask ? KRgbBlack : KRgbWhite);
		gc->SetPenStyle(CGraphicsContext::ENullPen);
		gc->DrawRect(TRect(0, 0, KIconPx, KIconPx));
		gc->SetPenStyle(CGraphicsContext::ESolidPen);
		TIconPainter p(*gc, aMask);
		switch (aKind)
			{
		case EIcFolder:
			p.Box(TRect(2, 4, 9, 8), Rgb(0xB07010), Rgb(0xF6B73C));			// the tab
			p.Box(TRect(2, 6, 19, 17), Rgb(0xB07010), Rgb(0xF6B73C));		// the folder
			p.Box(TRect(3, 9, 18, 16), Rgb(0xF8CF70), Rgb(0xF8CF70));
			break;
		case EIcPhone:
			p.Box(TRect(6, 1, 15, 20), Rgb(0x2B3446), Rgb(0x4B5879));
			p.Box(TRect(7, 3, 14, 10), Rgb(0x9FD0F0), Rgb(0xBFE4FF));		// the screen
			for (TInt y = 12; y <= 17; y += 2)
				for (TInt x = 8; x <= 12; x += 2)
					p.Box(TRect(x, y, x + 1, y + 1), Rgb(0xE0E4EC), Rgb(0xE0E4EC));
			break;
		case EIcCard:
			{
			const TPoint card[] = { TPoint(5, 1), TPoint(13, 1), TPoint(16, 4), TPoint(16, 19), TPoint(5, 19) };
			p.Poly(card, 5, Rgb(0x1F2733), Rgb(0x3E4A5C));
			for (TInt x = 7; x <= 13; x += 2)
				p.Box(TRect(x, 2, x + 1, 5), Rgb(0xE8B830), Rgb(0xE8B830));	// the contacts
			p.Box(TRect(7, 9, 15, 17), Rgb(0x4F8DF0), Rgb(0x4F8DF0));		// the label
			}
			break;
		case EIcRecent:
			p.Round(TRect(1, 1, 19, 19), Rgb(0x1E86C4), Rgb(0x46C1E8));
			p.Round(TRect(3, 3, 17, 17), Rgb(0xFFFFFF), Rgb(0xFFFFFF));
			p.Line(TPoint(10, 10), TPoint(10, 5), Rgb(0x1F2733));				// the hands
			p.Line(TPoint(10, 10), TPoint(13, 12), Rgb(0x1F2733));
			break;
		default:
			{
			// a page with its corner folded, and the kind's mark on it
			const TPoint page[] = { TPoint(3, 1), TPoint(13, 1), TPoint(17, 5), TPoint(17, 19), TPoint(3, 19) };
			p.Poly(page, 5, Rgb(0x7A8494), Rgb(0xFFFFFF));
			const TPoint fold[] = { TPoint(13, 1), TPoint(13, 5), TPoint(17, 5) };
			p.Poly(fold, 3, Rgb(0x7A8494), Rgb(0xD8DDE6));
			if (aKind == EIcWriter || aKind == EIcText || aKind == EIcNew)
				{
				const TRgb ink = aKind == EIcWriter ? Rgb(0x2457C5) : Rgb(0x9AA3B2);
				for (TInt y = 7; y <= 16; y += 3)
					p.Line(TPoint(5, y), TPoint(y == 16 ? 11 : 15, y), ink);
				if (aKind == EIcWriter)
					p.Box(TRect(5, 3, 11, 6), Rgb(0x2457C5), Rgb(0x2457C5));
				}
			else if (aKind == EIcCalc)
				{
				p.Box(TRect(5, 7, 16, 18), Rgb(0x2E9C45), Rgb(0xE6F5E9));		// the grid
				p.Line(TPoint(5, 10), TPoint(15, 10), Rgb(0x2E9C45));
				p.Line(TPoint(5, 13), TPoint(15, 13), Rgb(0x2E9C45));
				p.Line(TPoint(9, 7), TPoint(9, 17), Rgb(0x2E9C45));
				p.Line(TPoint(12, 7), TPoint(12, 17), Rgb(0x2E9C45));
				}
			else if (aKind == EIcPdf)
				{
				p.Line(TPoint(5, 5), TPoint(11, 5), Rgb(0x9AA3B2));
				p.Line(TPoint(5, 8), TPoint(15, 8), Rgb(0x9AA3B2));
				p.Box(TRect(4, 11, 17, 17), Rgb(0xC22F2F), Rgb(0xF0604D));		// the red band
				}
			if (aKind == EIcNew)
				{
				p.Round(TRect(9, 9, 20, 20), Rgb(0x1E7A34), Rgb(0x3DB55A));		// the green plus
				p.Box(TRect(14, 11, 15, 18), Rgb(0xFFFFFF), Rgb(0xFFFFFF));
				p.Box(TRect(11, 14, 18, 15), Rgb(0xFFFFFF), Rgb(0xFFFFFF));
				}
			}
			break;
			}
		CleanupStack::PopAndDestroy(2, dev);
		}

	// draws in colour, or (the mask) in white, except the marks drawn inside a shape, which the mask already covers
	class TIconPainter
		{
	public:
		TIconPainter(CFbsBitGc& aGc, TBool aMask) : iGc(aGc), iMask(aMask) {}
		void Box(const TRect& aRect, TRgb aPen, TRgb aFill)
			{
			Set(aPen, aFill);
			iGc.DrawRect(aRect);
			}
		void Round(const TRect& aRect, TRgb aPen, TRgb aFill)
			{
			Set(aPen, aFill);
			iGc.DrawEllipse(aRect);
			}
		void Poly(const TPoint* aPoints, TInt aCount, TRgb aPen, TRgb aFill)
			{
			Set(aPen, aFill);
			iGc.DrawPolygon(aPoints, aCount, CGraphicsContext::EAlternate);
			}
		void Line(const TPoint& aFrom, const TPoint& aTo, TRgb aPen)
			{
			iGc.SetPenColor(iMask ? KRgbWhite : aPen);
			iGc.DrawLine(aFrom, aTo);
			iGc.Plot(aTo);
			}
	private:
		void Set(TRgb aPen, TRgb aFill)
			{
			iGc.SetPenColor(iMask ? KRgbWhite : aPen);
			iGc.SetBrushColor(iMask ? KRgbWhite : aFill);
			iGc.SetBrushStyle(CGraphicsContext::ESolidBrush);
			}
		CFbsBitGc& iGc;
		TBool iMask;
		};

	void HomeChooseL(TInt aItem)
		{
		if (aItem < 0 || aItem >= iHomeKinds.Count()) return;
		switch (iHomeKinds[aItem])
			{
		case EHomeRecent:
			iPickReturn = EHome;
			OpenRecentL();
			break;
		case EHomeNew:
			NewDocumentL();
			break;
		case EHomePhone:
			iPickReturn = EHome;
			OpenPickerL(_L("C:\\"));
			break;
		default:
			iPickReturn = EHome;
			OpenPickerL(_L("E:\\"));
			break;
			}
		}

	// New document: "Create:" (Writer, Calc, Text), as Quickoffice's
	enum { ENewWriter, ENewCalc, ENewText };
	void NewDocumentL()
		{
		TInt choice = 0;
		CAknListQueryDialog* dlg = new (ELeave) CAknListQueryDialog(&choice);
		dlg->PrepareLC(R_FPWORD_NEW_QUERY);
		CDesCArray* names = iCoeEnv->ReadDesCArrayResourceL(R_FPWORD_NEW_ITEMS);
		CleanupStack::PushL(names);
		CDesCArrayFlat* rows = new (ELeave) CDesCArrayFlat(3);
		CleanupStack::PushL(rows);
		const TInt icons[] = { EIcWriter, EIcCalc, EIcText };
		for (TInt i = 0; i < names->Count() && i < 3; ++i)
			{
			TBuf<80> row;
			row.AppendNum(icons[i]);
			row.Append('\t');
			row.Append((*names)[i].Left(70));
			rows->AppendL(row);
			}
		CleanupStack::Pop(rows);
		CleanupStack::PopAndDestroy(names);
		dlg->SetItemTextArray(rows);
		dlg->SetOwnershipType(ELbmOwnsItemArray);
		dlg->SetIconArrayL(IconsL());
		if (!dlg->RunLD())
			return;
		if (choice == ENewWriter)
			{
			CloseSheet();
			CRichText& rt = *iEditor->RichText();
			rt.Reset();
			iEditor->HandleTextChangedL();
			iFile.Zero();
			iPartialSource.Zero();
			iDocImages = EFalse;
			iIsDocx = EFalse;
			iModified = EFalse;
			SetMode(EEdit);
			}
		else if (choice == ENewCalc)
			NewSheetL();
		else
			StartAppL(_L("fpedit.exe"), KNullDesC);	// the text editor is an application of its own
		}

	// an application of our own (fppdf, fpedit), with a file to open or none
	void StartAppL(const TDesC& aExe, const TDesC& aFile)
		{
		RProcess p;
		TInt r = p.Create(aExe, KNullDesC);
		if (r == KErrNone && aFile.Length())
			{
			CApaCommandLine* cmd = CApaCommandLine::NewLC();
			cmd->SetExecutableNameL(aExe);
			cmd->SetDocumentNameL(aFile);
			cmd->SetCommandL(EApaCommandOpen);
			TRAP(r, cmd->SetProcessEnvironmentL(p));
			CleanupStack::PopAndDestroy(cmd);
			if (r != KErrNone) p.Kill(0);
			}
		if (r == KErrNone)
			{
			p.Resume();
			p.Close();
			if (aFile.Length()) AddRecentL(aFile);
			return;
			}
		p.Close();
		RDebug::Printf("fpword: the application did not start (%d)", r);
		Message(Str(EFpStrCannotOpen));
		}

	// ---- Recent files: the last KMaxRecent files opened or saved, newest first (the private folder's recent.txt) ----
	CDesCArray* ReadRecentL()
		{
		CDesCArrayFlat* list = new (ELeave) CDesCArrayFlat(KMaxRecent);
		CleanupStack::PushL(list);
		RFs& fs = iCoeEnv->FsSession();
		TFileName path;
		fs.PrivatePath(path);
		path.Insert(0, _L("C:"));
		path.Append(KRecentFile);
		RFile f;
		if (f.Open(fs, path, EFileRead | EFileShareReadersOnly) == KErrNone)
			{
			CleanupClosePushL(f);
			TInt size = 0;
			f.Size(size);
			if (size > 0 && size < 16384)
				{
				HBufC8* bytes = HBufC8::NewLC(size);
				TPtr8 b(bytes->Des());
				User::LeaveIfError(f.Read(b, size));
				HBufC* text = HBufC::NewLC(size);
				TPtr t(text->Des());
				CnvUtfConverter::ConvertToUnicodeFromUtf8(t, b);
				TPtrC rest(t);
				while (rest.Length() && list->Count() < KMaxRecent)
					{
					TInt nl = rest.Locate('\n');
					TPtrC line(nl >= 0 ? rest.Left(nl) : rest);
					rest.Set(nl >= 0 ? rest.Mid(nl + 1) : TPtrC());
					if (line.Length() && line.Length() <= KMaxFileName) list->AppendL(line);
					}
				CleanupStack::PopAndDestroy(2, bytes);
				}
			CleanupStack::PopAndDestroy(&f);
			}
		CleanupStack::Pop(list);
		return list;
		}

	void WriteRecentL(const CDesCArray& aList)
		{
		RFs& fs = iCoeEnv->FsSession();
		fs.CreatePrivatePath(EDriveC);
		TFileName path;
		fs.PrivatePath(path);
		path.Insert(0, _L("C:"));
		path.Append(KRecentFile);
		RFile f;
		User::LeaveIfError(f.Replace(fs, path, EFileWrite));
		CleanupClosePushL(f);
		for (TInt i = 0; i < aList.Count(); ++i)
			{
			HBufC8* utf8 = CnvUtfConverter::ConvertFromUnicodeToUtf8L(aList[i]);
			CleanupStack::PushL(utf8);
			User::LeaveIfError(f.Write(*utf8));
			User::LeaveIfError(f.Write(_L8("\n")));
			CleanupStack::PopAndDestroy(utf8);
			}
		CleanupStack::PopAndDestroy(&f);
		}

	// a file opened or saved goes to the top
	void AddRecentL(const TDesC& aFile)
		{
		if (!aFile.Length()) return;
		CDesCArray* list = ReadRecentL();
		CleanupStack::PushL(list);
		for (TInt i = list->Count() - 1; i >= 0; --i)
			if ((*list)[i].CompareF(aFile) == 0) list->Delete(i);
		list->InsertL(0, aFile);
		while (list->Count() > KMaxRecent) list->Delete(list->Count() - 1);
		TRAPD(err, WriteRecentL(*list));
		if (err != KErrNone) RDebug::Printf("fpword: recent files not saved (%d)", err);
		CleanupStack::PopAndDestroy(list);
		}

	void RemoveRecentL(const TDesC& aFile)
		{
		CDesCArray* list = ReadRecentL();
		CleanupStack::PushL(list);
		for (TInt i = list->Count() - 1; i >= 0; --i)
			if ((*list)[i].CompareF(aFile) == 0) list->Delete(i);
		WriteRecentL(*list);
		CleanupStack::PopAndDestroy(list);
		}

	// Recent files in the picker's list: the files still there, by name, with their icons
	void OpenRecentL()
		{
		iPick.ResetAndDestroy();
		iPickFolder.Zero();
		iPickRecent = ETrue;
		CDesCArray* list = ReadRecentL();
		CleanupStack::PushL(list);
		RFs& fs = iCoeEnv->FsSession();
		for (TInt i = 0; i < list->Count(); ++i)
			{
			TEntry e;
			if (fs.Entry((*list)[i], e) != KErrNone) continue;
			TPickEntry* p = new (ELeave) TPickEntry;
			p->iName = (*list)[i];
			p->iFolder = EFalse;
			CleanupStack::PushL(p);
			iPick.AppendL(p);
			CleanupStack::Pop(p);
			}
		CleanupStack::PopAndDestroy(list);
		FillPickListL();
		}

	// ---- MEikEdwinObserver ----
	void HandleEdwinEventL(CEikEdwin* aEdwin, TEdwinEvent aEvent)
		{
		if (aEdwin == iEditor && aEvent == EEventTextUpdate && !iLoading)
			SetModified();
		}

	void SetModified()
		{
		if (iModified)
			return;
		iModified = ETrue;
		TRAP_IGNORE(UpdateTitleL());
		}

	// ---- modes ----
	void SetMode(TMode aMode)
		{
		if (aMode == EHome && iMode != EHome && iHomeList)
			TRAP_IGNORE(FillHomeL());
		iMode = aMode;
		if (aMode != ESheet)
			iNumberActive = EFalse;
		iEditor->MakeVisible(aMode == EEdit);
		iHomeList->MakeVisible(aMode == EHome);
		iPickList->MakeVisible(aMode == EPicker);
		iEditor->SetFocus(aMode == EEdit);
		iHomeList->SetFocus(aMode == EHome);
		iPickList->SetFocus(aMode == EPicker);
		// a hidden list's scroll bar stays on the screen (2026-12-09: over the editor's edge, at the left in the Hebrew
		// UI, where it hid the first letter of every left-aligned line); only the shown list keeps one
		Layout();
		ShowScrollBar(*iHomeList, aMode == EHome);
		ShowScrollBar(*iPickList, aMode == EPicker);
		TRAP_IGNORE(UpdateTitleL(); UpdateCbaL());
		DrawDeferred();
		}

	static void ShowScrollBar(CEikListBox& aList, TBool aShow)
		{
		CEikScrollBarFrame* sb = aList.ScrollBarFrame();
		if (!sb) return;
		TRAP_IGNORE(sb->SetScrollBarVisibilityL(CEikScrollBarFrame::EOff,
			aShow ? CEikScrollBarFrame::EAuto : CEikScrollBarFrame::EOff));
		// the double-span bar stays visible after EOff (the log: visible, at 0,0-8,231 over the editor)
		if (CEikScrollBar* bar = sb->VerticalScrollBar())
			bar->MakeVisible(aShow);
		}

	void Layout()
		{
		if (!iEditor || !iHomeList || !iPickList) return;
		iEditor->SetRect(Rect());
		iHomeList->SetRect(Rect());
		iPickList->SetRect(Rect());
		}

	// while a big file is read (2026-12-09: a book of 26 MB of XML took 40 s in the emulator): "<name> 35%" in the
	// title, drawn at once, every 5%
	void ShowProgress(const CByteWindow& aWin)
		{
		const TInt pct = aWin.Percent();
		if (pct > iShownPercent) ShowPercent(pct);
		}

	// "35% <name>" in the title, drawn at once: the percent first, a long name is cut at the title's end (2026-12-09:
	// on the phone "Dragonsteel_Prime_Hebrew.docx 35%" showed no percent at all); and the time without a key reset,
	// or fphome's automatic lock covered the screen half a minute into a long read
	void ShowPercent(TInt aPct)
		{
		const TInt pct = aPct;
		iShownPercent = pct;
		User::ResetInactivityTime();
		if (pct % 10 == 0)
			RDebug::Printf("fpword: %d%% after %d ms, %d chars", pct, TInt(User::NTickCount() - iLoadTicks),
				iEditor ? iEditor->RichText()->DocumentLength() : 0);
		CEikStatusPane* sp = iEikonEnv->AppUiFactory()->StatusPane();
		if (!sp) return;
		CAknTitlePane* title = NULL;
		TRAPD(err, title = static_cast<CAknTitlePane*>(sp->ControlL(TUid::Uid(EEikStatusPaneUidTitle))));
		if (err != KErrNone || !title) return;
		TBuf<KMaxFileName + 8> t;
		t.AppendNum(pct);
		t.Append(_L("% "));
		t.Append(TParsePtrC(iLoadingFile).NameAndExt().Left(KMaxFileName));
		TRAP(err, title->SetTextL(t));
		title->DrawNow();
		iCoeEnv->WsSession().Flush();
		}

	// the status pane's title: the kind of screen, or the file's name (* when changed)
	void UpdateTitleL()
		{
		CEikStatusPane* sp = iEikonEnv->AppUiFactory()->StatusPane();
		if (!sp) return;
		CAknTitlePane* title = static_cast<CAknTitlePane*>(sp->ControlL(TUid::Uid(EEikStatusPaneUidTitle)));
		TBuf<KMaxFileName + 2> t;
		switch (iMode)
			{
		case EHome:
			t.Copy(Str(EFpStrDocuments));
			break;
		case EPicker:
			t.Copy(iPickRecent ? Str(EFpStrRecent) : iPickFolder.Length() ? TPtrC(iPickFolder) : Str(EFpStrDrives));
			break;
		default:
			t.Copy(iFile.Length() ? TParsePtrC(iFile).NameAndExt() : Str(iSheet ? EFpStrCalc : EFpStrWriter));
			if (iModified) t.Append('*');
			break;
			}
		title->SetTextL(t);
		}

	// the soft keys: Options/Exit on the list, Options/Back in a document, a sheet and the picker,
	// OK/Cancel while a number is typed into a cell
	void UpdateCbaL()
		{
		CEikButtonGroupContainer* cba = static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->Cba();
		if (!cba) return;
		TInt id = R_AVKON_SOFTKEYS_OPTIONS_BACK;
		if (iMode == EHome) id = R_AVKON_SOFTKEYS_OPTIONS_EXIT;
		// the file lists: Options/Back, as Quickoffice's (Open, Remove from list in Recent files, Exit)
		else if (iMode == EPicker) id = R_AVKON_SOFTKEYS_OPTIONS_BACK;
		else if (iMode == ESheet && iNumberActive) id = R_AVKON_SOFTKEYS_OK_CANCEL;
		if (id == iCbaId) return;
		iCbaId = id;
		cba->SetCommandSetL(id);
		cba->DrawDeferred();
		}

	TPtrC Str(TInt aIndex) const
		{
		return iStrings && aIndex < iStrings->Count() ? TPtrC((*iStrings)[aIndex]) : TPtrC(KNullDesC);
		}

	// a string of r_fpword_strings with its %U or %N filled in
	void Format(TDes& aOut, TInt aString, const TDesC& aText, TInt aNumber = 0) const
		{
		aOut.Copy(Str(aString).Left(aOut.MaxLength()));
		TInt at = aOut.Find(_L("%U"));
		if (at >= 0)
			{
			aOut.Delete(at, 2);
			aOut.Insert(at, aText.Left(aOut.MaxLength() - aOut.Length()));
			}
		at = aOut.Find(_L("%N"));
		if (at >= 0)
			{
			TBuf<12> n;
			n.AppendNum(aNumber);
			aOut.Delete(at, 2);
			if (aOut.Length() + n.Length() <= aOut.MaxLength()) aOut.Insert(at, n);
			}
		}

	// a short note, Avkon's own (it goes by itself)
	void Message(const TDesC& aText)
		{
		CAknInformationNote* note = new (ELeave) CAknInformationNote;
		note->ExecuteLD(aText);
		}

	// ---- .txt reading ----
	// a piece at a time (CByteWindow), with no limit on the file's size: UTF-8 (Latin-1 when the file's start is not),
	// a line a paragraph (a file of one huge paragraph would be laid out whole for every screen)
	void OpenTxtL(const TDesC& aFile)
		{
		RFs& fs = iCoeEnv->FsSession();
		RFile f;
		User::LeaveIfError(f.Open(fs, aFile, EFileRead | EFileShareReadersOnly));
		CleanupClosePushL(f);
		TInt size = 0;
		User::LeaveIfError(f.Size(size));
		CByteWindow* win = CByteWindow::NewLC(NULL, &f, size);
		HBufC* uni = HBufC::NewLC(KWindow);
		TPtr u = uni->Des();
		iLoading = ETrue;
		TBool partial = EFalse;
		TRAPD(err, partial = ReadTxtL(*win, u));
		iLoading = EFalse;
		CleanupStack::PopAndDestroy(3, &f);
		LoadedL(aFile, err, partial);
		iIsDocx = EFalse;
		}

	// ETrue when it stopped before the end (the heap: HeapHasRoom, KMaxDocChars)
	TBool ReadTxtL(CByteWindow& aWin, TDes& aUni)
		{
		CRichText& rt = *iEditor->RichText();
		rt.Reset();
		TBool utf8 = ETrue, first = ETrue, lastCr = EFalse;
		TInt checked = 0;
		for (;;)
			{
			const TBool more = aWin.MoreL();
			TPtrC8 d = aWin.Data();
			if (!d.Length()) break;
			TInt used = d.Length();
			aUni.Zero();
			if (utf8)
				{
				const TInt rest = CnvUtfConverter::ConvertToUnicodeFromUtf8(aUni, d);
				if (rest < 0 || (first && !aUni.Length()))
					{
					if (first) utf8 = EFalse;	// not UTF-8: Latin-1, as before
					aUni.Copy(d.Left(aUni.MaxLength()));
					used = aUni.Length();
					}
				else if (rest > 0 && !aWin.Eof())
					used -= rest;				// a character cut at the window's end: with the next piece
				}
			else
				{
				aUni.Copy(d.Left(aUni.MaxLength()));
				used = aUni.Length();
				}
			first = EFalse;
			if (!used)
				{
				if (!more) break;
				continue;
				}
			// "\r\n", '\n' and '\r' end a paragraph
			TInt w = 0;
			for (TInt i = 0; i < aUni.Length(); ++i)
				{
				const TText c = aUni[i];
				if (c == '\r') { aUni[w++] = KParagraph; lastCr = ETrue; continue; }
				if (c == '\n') { if (!lastCr) aUni[w++] = KParagraph; lastCr = EFalse; continue; }
				lastCr = EFalse;
				aUni[w++] = c;
				}
			aUni.SetLength(w);
			rt.InsertL(rt.DocumentLength(), aUni);
			aWin.Consume(used);
			ShowProgress(aWin);
			const TInt len = rt.DocumentLength();
			if (len - checked >= KCheckEvery)
				{
				checked = len;
				if (len >= KMaxDocChars || !HeapHasRoom()) return ETrue;
				}
			}
		return EFalse;
		}

	// after a document is read: the editor shown at its start; a reader that ran out of memory, or stopped (aPartial),
	// shows what it has and says so, and the original is kept from being saved over with it (iPartialSource)
	void LoadedL(const TDesC& aFile, TInt aErr, TBool aPartial)
		{
		CRichText& rt = *iEditor->RichText();
		if (aErr != KErrNone)
			{
			RDebug::Printf("fpword: reading stopped (%d) at %d chars", aErr, rt.DocumentLength());
			if (!rt.DocumentLength() || (aErr != KErrNoMemory && aErr != KErrCorrupt))
				{
				rt.Reset();
				iEditor->HandleTextChangedL();
				User::Leave(aErr);
				}
			aPartial = ETrue;
			}
		RDebug::Printf("fpword: read %d chars%s in %d ms, heap %d", rt.DocumentLength(), aPartial ? " (in part)" : "",
			TInt(User::NTickCount() - iLoadTicks), User::Heap().Size());
		iEditor->HandleTextChangedL();
		iEditor->SetCursorPosL(0, EFalse);
		RDebug::Printf("fpword: shown after %d ms", TInt(User::NTickCount() - iLoadTicks));
		iFile = aFile;
		iModified = EFalse;
		iPartialSource.Zero();
		if (aPartial)
			{
			iPartialSource = aFile;
			Message(Str(EFpStrPartDoc));
			}
		}

	// ---- .docx reading ----
	// word/document.xml (CZipFile reads the package's central directory from the file, and the member's compressed
	// bytes as they are inflated) through a window (CByteWindow): a paragraph or a table row at a time. The package's
	// other members, the pictures, are never read: a .docx of 30 MB of pictures costs a window of 64 KB
	void OpenDocxL(const TDesC& aFile)
		{
		RFs& fs = iCoeEnv->FsSession();
		CZipFile* zip = CZipFile::NewL(fs, aFile);
		CleanupStack::PushL(zip);
		CZipFileMember* member = zip->CaseInsensitiveMemberL(_L("word/document.xml"));
		if (!member)
			{
			CleanupStack::PopAndDestroy(zip);
			Message(Str(EFpStrNotDocx));
			return;
			}
		CleanupStack::PushL(member);
		RZipFileMemberReaderStream* stream = NULL;
		User::LeaveIfError(zip->GetInputStreamL(member, stream));
		CleanupStack::PushL(stream);
		CByteWindow* win = CByteWindow::NewLC(stream, NULL, member->UncompressedSize());
		iLoading = ETrue;
		iDocImages = EFalse;
		TBool partial = EFalse;
		iPending.Zero();
		TRAPD(err, partial = ReadDocxL(*win); FlushL(*iEditor->RichText()));
		iPending.Zero();
		iLoading = EFalse;
		CleanupStack::PopAndDestroy(4, zip);
		LoadedL(aFile, err, partial);
		iIsDocx = ETrue;
		}

	enum TDocxBlock { EBlockPara, EBlockTable, EBlockRow, EBlockTableEnd };

	// the next block of the body: a paragraph or a table, and in a table a row or the table's end
	static TInt NextDocxBlock(const TDesC8& aXml, TBool aInTable, TDocxBlock& aKind)
		{
		_LIT8(KP, "<w:p");
		_LIT8(KTbl, "<w:tbl");
		_LIT8(KTr, "<w:tr");
		_LIT8(KTblEnd, "</w:tbl");
		const TInt n = aXml.Length();
		for (TInt i = 0; i < n; ++i)
			{
			if (aXml[i] != '<') continue;
			if (aInTable)
				{
				if (IsTag(aXml, i, KTr)) { aKind = EBlockRow; return i; }
				if (IsTag(aXml, i, KTblEnd)) { aKind = EBlockTableEnd; return i; }
				}
			else
				{
				if (IsTag(aXml, i, KP)) { aKind = EBlockPara; return i; }
				if (IsTag(aXml, i, KTbl)) { aKind = EBlockTable; return i; }
				}
			}
		return KErrNotFound;
		}

	// the body, a block at a time; ETrue when it stopped before the end (the heap: HeapHasRoom, KMaxDocChars; or one
	// paragraph larger than KMaxWindow)
	TBool ReadDocxL(CByteWindow& aWin)
		{
		CRichText& rt = *iEditor->RichText();
		rt.Reset();
		_LIT8(KTrEnd, "</w:tr");
		_LIT8(KPEnd, "</w:p");
		TInt insertPos = 0;
		TBool first = ETrue, inTable = EFalse, firstRow = EFalse;
		TInt checked = 0;
		for (;;)
			{
			TPtrC8 d = aWin.Data();
			TDocxBlock kind = EBlockPara;
			TInt start = NextDocxBlock(d, inTable, kind);
			if (start < 0)
				{
				aWin.Consume(d.Length() - 16);		// a tag cut at the window's end is looked at again
				if (!aWin.MoreL()) break;
				continue;
				}
			if (kind == EBlockTableEnd)
				{
				inTable = EFalse;
				aWin.Consume(start + 7);
				continue;
				}
			if (kind == EBlockTable)
				{
				// a table: its rows a line each, pipe-separated, after a paragraph break
				if (!first)
					{
					AddL(rt, KParagraph);
					++insertPos;
					}
				first = EFalse;
				inTable = ETrue;
				firstRow = ETrue;
				aWin.Consume(start + 6);
				continue;
				}
			// a paragraph or a row, whole: up to its end tag
			const TDesC8& endTag = kind == EBlockRow ? (const TDesC8&)KTrEnd : (const TDesC8&)KPEnd;
			const TInt end = FindTag(d, endTag, start);
			TInt stop;
			if (end >= 0)
				stop = Min(end + endTag.Length() + 1, d.Length());
			else
				{
				aWin.Consume(start);
				if (aWin.MoreL()) continue;
				if (!aWin.Eof()) return ETrue;		// one element larger than KMaxWindow
				d.Set(aWin.Data());					// the XML's end: the rest as it is
				start = 0;
				stop = d.Length();
				}
			const TPtrC8 el(d.Mid(start, stop - start));
			if (kind == EBlockRow)
				{
				insertPos = ParseTableRowL(rt, el, insertPos, firstRow);
				firstRow = EFalse;
				}
			else
				{
				insertPos = ParseParagraphL(rt, el, insertPos, first);
				first = EFalse;
				}
			aWin.Consume(stop);
			ShowProgress(aWin);
			if (insertPos - checked >= KCheckEvery)
				{
				checked = insertPos;
				if (insertPos >= KMaxDocChars || !HeapHasRoom()) return ETrue;
				}
			}
		return EFalse;
		}

	// one paragraph (<w:p> to </w:p>, aXml is that only); returns the position after it
	TInt ParseParagraphL(CRichText& rt, const TDesC8& aXml, TInt aInsertPos, TBool aFirstPara)
		{
		TInt insertPos = aInsertPos;
		const TInt pPos = 0;
		const TInt pEnd = aXml.Length();

		// paragraph break before this one (except the first)
		if (!aFirstPara)
			{
			AddL(rt, KParagraph);
			++insertPos;
			}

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
			const TInt numPr = FindTag(aXml, KNumPr, pprPos);
			if (numPr >= 0 && numPr < pprEnd)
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
			iDocImages = ETrue;		// saving over the original would lose them (SaveToL asks)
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
			iRunFlags = -1;
			insertPos += 9;
			}

		// paragraph formatting: a new paragraph inherits the previous one's, so only when it differs
		const TInt paraKey = align * 8 + headingLevel;
		if (paraKey != iParaKey)
		{
		FlushL(rt);
		iParaKey = paraKey;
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
		return insertPos;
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
		// the next of each, looked for again only once passed (each search used to run to the end of the XML)
		TInt brPos = FindTag(aXml, KWBr, pos);
		TInt tabPos = FindTag(aXml, KWTab, pos);
		TInt tPos = FindTag(aXml, KWt, pos);
		while (pos < aPEnd)
			{
			// look for <w:br, <w:tab, or <w:t
			if (brPos >= 0 && brPos < pos) brPos = FindTag(aXml, KWBr, pos);
			if (tabPos >= 0 && tabPos < pos) tabPos = FindTag(aXml, KWTab, pos);
			if (tPos >= 0 && tPos < pos) tPos = FindTag(aXml, KWt, pos);

			// find the nearest element
			TInt nearest = aPEnd;
			if (brPos >= 0 && brPos < aPEnd && brPos < nearest) nearest = brPos;
			if (tabPos >= 0 && tabPos < aPEnd && tabPos < nearest) nearest = tabPos;
			if (tPos >= 0 && tPos < aPEnd && tPos < nearest) nearest = tPos;
			if (nearest >= aPEnd) break;

			if (nearest == brPos)
				{
				// line break
				AddL(aRt, (TText)0x2028);
				++insertPos;
				pos = brPos + 5;
				continue;
				}
			if (nearest == tabPos)
				{
				AddL(aRt, (TText)'\t');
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
				if (aXml[b] == '<' && aXml.Mid(b, Min(4, aXml.Length() - b)).Compare(KWr) == 0)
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
			const TInt runFlags = (bold ? 1 : 0) | (italic ? 2 : 0) | (underline ? 4 : 0) | (strike ? 8 : 0) |
				(hasColor ? 16 : 0);
			if (uni->Length() && runFlags == iRunFlags && (!hasColor || color == iRunColor) && fontSize == iRunSize &&
				insertPos == aRt.DocumentLength() + iPending.Length())
				{
				// the format the document's end has already: inserted there, the text takes it
				AddL(aRt, *uni);
				insertPos += uni->Length();
				}
			else if (uni->Length())
				{
				FlushL(aRt);
				iRunFlags = runFlags;
				iRunColor = color;
				iRunSize = fontSize;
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

	// while a .docx is read: text that takes the format the document's end has, kept and inserted a block at a time
	// (2026-12-09: one InsertL per paragraph break and per run was most of a book's 333 s on the phone); anything
	// inserted or formatted otherwise calls FlushL first. The reading only appends: the position is the end.
	void AddL(CRichText& aRt, const TDesC& aText)
		{
		if (iPending.Length() + aText.Length() > iPending.MaxLength()) FlushL(aRt);
		if (aText.Length() > iPending.MaxLength())
			aRt.InsertL(aRt.DocumentLength(), aText);
		else
			iPending.Append(aText);
		}
	void AddL(CRichText& aRt, TText aChar)
		{
		if (iPending.Length() == iPending.MaxLength()) FlushL(aRt);
		iPending.Append(aChar);
		}
	void FlushL(CRichText& aRt)
		{
		if (!iPending.Length()) return;
		aRt.InsertL(aRt.DocumentLength(), iPending);
		iPending.Zero();
		}

	// plain text (no attribute from the text before it) at aPos; returns its length
	TInt InsertPlainL(CRichText& aRt, TInt aPos, const TDesC& aText)
		{
		FlushL(aRt);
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
		iRunFlags = 0;
		iRunSize = 0;
		return aText.Length();
		}

	// one table row (<w:tr> to </w:tr>, aXml is that only): "| cell | cell |", a line; returns the position after it
	TInt ParseTableRowL(CRichText& aRt, const TDesC8& aXml, TInt aInsertPos, TBool aFirstRow)
		{
		TInt insertPos = aInsertPos;
		_LIT8(KTc, "<w:tc");
		_LIT8(KTcEnd, "</w:tc");
		if (!aFirstRow)
			{
			AddL(aRt, KParagraph);
			++insertPos;
			}
		const TInt rowStart = insertPos;
		// pipe at start of row
		insertPos += InsertPlainL(aRt, insertPos, _L("| "));
		const TInt trEnd = aXml.Length();
		TInt cellPos = 0;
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
		// table rows to the left: a new paragraph inherits the previous one's alignment
		CParaFormat* pf = CParaFormat::NewLC();
		TParaFormatMask pfMask;
		pf->iHorizontalAlignment = CParaFormat::ELeftAlign;
		pfMask.SetAttrib(EAttAlignment);
		FlushL(aRt);
		aRt.ApplyParaFormatL(pf, pfMask, rowStart, Max(1, insertPos - rowStart));
		CleanupStack::PopAndDestroy(pf);
		iParaKey = -1;
		return insertPos;
		}

	// ---- saving ----
	void SaveOrAskNameL()
		{
		if (iFile.Length() && iPartialSource.Length() && iFile.CompareF(iPartialSource) == 0)
			{
			// the file was read in part: saving it over would cut it (2026-12-09): a new name
			Message(Str(EFpStrNewName));
			SaveAsL();
			}
		else if (iFile.Length())
			SaveToL(iFile);
		else
			SaveAsL();
		}

	void SaveToL(const TDesC& aName)
		{
		TParsePtrC p(aName);
		TInt r;
		if (iSheet)
			{
			TFileName name(aName);
			if (p.Ext().CompareF(KXlsxExt) != 0 && p.Ext().CompareF(KCsvExt) != 0)
				name.Append(KXlsxExt);	// a sheet is never saved as a document
			r = SaveSheetL(name);
			if (r == KErrNone)
				{
				iFile = name;
				iModified = EFalse;
				UpdateTitleL();
				Saved();
				DrawDeferred();
				ContinueL();
				return;
				}
			}
		else if (p.Ext().CompareF(KDocxExt) == 0)
			{
			// the original's pictures (and what else Documents does not keep) would be lost: asked first
			if (iDocImages && aName.CompareF(iFile) == 0 && !ConfirmL(Str(EFpStrImagesLost)))
				{
				iAfter = EAfterNothing;
				return;
				}
			r = SaveDocxL(aName);
			if (r == KErrNone && aName.CompareF(iFile) == 0) iDocImages = EFalse;
			}
		else
			r = SaveTxtL(aName);
		if (r != KErrNone)
			{
			RDebug::Printf("fpword: not saved (%d)", r);
			CAknErrorNote* note = new (ELeave) CAknErrorNote;
			TBuf<64> m;
			m.Format(_L("%d"), r);
			note->ExecuteLD(m);
			iAfter = EAfterNothing;
			return;
			}
		iFile = aName;
		iModified = EFalse;
		UpdateTitleL();
		Saved();
		ContinueL();
		}

	void Saved()
		{
		TRAP_IGNORE(AddRecentL(iFile));
		CAknConfirmationNote* note = new (ELeave) CAknConfirmationNote;
		note->ExecuteLD(Str(EFpStrSaved));
		}

	// a piece at a time from the editor's text (2026-12-09: a big document is not copied whole, twice, to be saved)
	TInt SaveTxtL(const TDesC& aName)
		{
		CRichText& rt = *iEditor->RichText();
		const TInt len = rt.DocumentLength();
		HBufC8* utf8 = HBufC8::NewLC(3 * 1024 + 8);
		TBuf<1024> piece;
		RFs& fs = iCoeEnv->FsSession();
		TFileName tmp(aName); tmp.Append(_L("~"));
		RFile f;
		TInt r = f.Replace(fs, tmp, EFileWrite);
		for (TInt pos = 0; r == KErrNone && pos < len; )
			{
			TInt n = Min(piece.MaxLength(), len - pos);
			rt.Extract(piece, pos, n);
			n = piece.Length();
			// a surrogate pair is not cut between two pieces
			if (n > 1 && pos + n < len && piece[n - 1] >= 0xD800 && piece[n - 1] <= 0xDBFF)
				piece.SetLength(--n);
			if (!n) break;
			for (TInt i = 0; i < n; ++i)
				if (piece[i] == KParagraph || piece[i] == 0x2028) piece[i] = '\n';
			TPtr8 u = utf8->Des();
			r = CnvUtfConverter::ConvertFromUnicodeToUtf8(u, piece);
			if (r > 0) r = KErrGeneral;		// cannot happen: 3 bytes a char at most
			if (r == KErrNone) r = f.Write(u);
			pos += n;
			}
		if (r == KErrNone) r = f.Flush();
		f.Close();
		if (r == KErrNone) r = fs.Replace(tmp, aName);
		else fs.Delete(tmp);
		CleanupStack::PopAndDestroy(utf8);
		return r;
		}

	// document.xml is written into the package as it is made (CZipWriter::AppendL), not built in memory first
	TInt SaveDocxL(const TDesC& aName)
		{
		RFs& fs = iCoeEnv->FsSession();
		TFileName tmp(aName); tmp.Append(_L("~"));
		CZipWriter* zw = CZipWriter::NewLC(fs, tmp);
		TRAPD(r,
			zw->AddEntryL(_L8("[Content_Types].xml"), KContentTypes);
			zw->AddEntryL(_L8("_rels/.rels"), KRels);
			zw->AddEntryL(_L8("word/_rels/document.xml.rels"), KDocRels);
			zw->BeginEntryL(_L8("word/document.xml"));
			zw->AppendL(KDocHead);
			BuildDocumentXmlL(*zw);
			zw->AppendL(KDocTail);
			zw->EndEntryL();
			zw->FinaliseL());
		CleanupStack::PopAndDestroy(zw);
		if (r == KErrNone) r = fs.Replace(tmp, aName);
		if (r != KErrNone) fs.Delete(tmp);
		return r;
		}

	void BuildDocumentXmlL(CZipWriter& aOut)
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

			aOut.AppendL(_L8("<w:p>"));

			// paragraph properties
			TBool hasPPr = (pf->iHorizontalAlignment != CParaFormat::ELeftAlign);
			if (hasPPr)
				{
				aOut.AppendL(_L8("<w:pPr>"));
				if (pf->iHorizontalAlignment == CParaFormat::ECenterAlign)
					aOut.AppendL(_L8("<w:jc w:val=\"center\"/>"));
				else if (pf->iHorizontalAlignment == CParaFormat::ERightAlign)
					aOut.AppendL(_L8("<w:jc w:val=\"right\"/>"));
				else if (pf->iHorizontalAlignment == CParaFormat::EJustifiedAlign)
					aOut.AppendL(_L8("<w:jc w:val=\"both\"/>"));
				aOut.AppendL(_L8("</w:pPr>"));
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
				aOut.AppendL(_L8("<w:r>"));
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
					aOut.AppendL(_L8("<w:rPr>"));
					if (isBold)
						aOut.AppendL(_L8("<w:b/>"));
					if (isItalic)
						aOut.AppendL(_L8("<w:i/>"));
					if (isUnder)
						aOut.AppendL(_L8("<w:u w:val=\"single\"/>"));
					if (isStrike)
						aOut.AppendL(_L8("<w:strike/>"));
					if (isColored)
						{
						TBuf8<32> colorTag;
						colorTag.Append(_L8("<w:color w:val=\""));
						TBuf8<8> hex;
						ColorToHex(fmt.iFontPresentation.iTextColor, hex);
						colorTag.Append(hex);
						colorTag.Append(_L8("\"/>"));
						aOut.AppendL(colorTag);
						}
					if (isSized)
						{
						TBuf8<24> szTag;
						szTag.Append(_L8("<w:sz w:val=\""));
						TInt halfPts = fmt.iFontSpec.iHeight / 10;
						szTag.AppendNum(halfPts);
						szTag.Append(_L8("\"/>"));
						aOut.AppendL(szTag);
						}
					aOut.AppendL(_L8("</w:rPr>"));
					}
				aOut.AppendL(_L8("<w:t xml:space=\"preserve\">"));
				HBufC8* escaped = UnicodeToXmlUtf8LC(runText);
				aOut.AppendL(*escaped);
				CleanupStack::PopAndDestroy(escaped);
				aOut.AppendL(_L8("</w:t></w:r>"));
				rPos += runLen;
				}
			aOut.AppendL(_L8("</w:p>"));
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
			SetModified();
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
		SetModified();
		DrawDeferred();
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
		SetModified();
		DrawDeferred();
		}

	void SetFontSizeL(TInt aTwips)
		{
		TCharFormat fmt;
		TCharFormatMask mask;
		fmt.iFontSpec.iHeight = aTwips;
		mask.SetAttrib(EAttFontHeight);
		ApplyCharFormatHereL(fmt, mask);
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
			}
		else
			{
			rt.InsertL(pStart, _L("\x2022 "));
			iEditor->HandleTextChangedL();
			}
		SetModified();
		DrawDeferred();
		}

	void UndoL()
		{
		iEditor->UndoL();
		SetModified();
		DrawDeferred();
		}

	void WordCountL()
		{
		HBufC* text = iEditor->GetTextInHBufL();
		if (!text) { TBuf<48> none; Format(none, EFpStrWords, KNullDesC, 0); Message(none); return; }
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
		Format(msg, EFpStrWords, KNullDesC, words);
		Message(msg);
		}

	// ---- commands: the Options menu and the soft keys (CWordAppUi::HandleCommandL) ----
public:
	void CommandL(TInt aCommand)
		{
		switch (aCommand)
			{
		case EAknSoftkeyExit:			// the list's right soft key
		case EEikCmdExit:				// the system (the task list, shutdown)
			iHost.Quit();
			return;
		case EAknCmdExit:
		case EFpWordCmdExit:			// Options > Exit: "Save changes?" first
			ExitL();
			return;
		case EAknSoftkeyBack:
			BackL();
			return;
		case EAknSoftkeySelect:
			if (iMode == EPicker) PickOpenL();
			return;
		case EAknSoftkeyOk:
			if (iNumberActive) NumberKeyL(EKeyOK);
			return;
		case EAknSoftkeyCancel:
			if (iNumberActive)
				{
				iNumberActive = EFalse;
				UpdateCbaL();
				DrawDeferred();
				}
			return;
		case EFpWordCmdOpenItem:
			if (iMode == EPicker) PickOpenL();
			else HomeChooseL(iHomeList->CurrentItemIndex());
			return;
		case EFpWordCmdRemoveRecent:
			{
			const TInt sel = iPickList->CurrentItemIndex();
			if (iPickRecent && sel >= 0 && sel < iPick.Count())
				{
				RemoveRecentL(iPick[sel]->iName);
				OpenRecentL();
				iPickList->SetCurrentItemIndex(Min(sel, Max(0, iPick.Count() - 1)));
				}
			}
			return;
		case EFpWordCmdOpenFile:	AskSaveThenL(EAfterOpen); return;
		case EFpWordCmdSave:		SaveOrAskNameL(); break;
		case EFpWordCmdSaveAs:		SaveAsL(); break;
		case EFpWordCmdNewDoc:		AskSaveThenL(EAfterNew); return;
		case EFpWordCmdNewSheet:	AskSaveThenL(EAfterNewSheet); return;
		case EFpWordCmdMark:
			iMarking = !iMarking;
			Message(Str(iMarking ? EFpStrMarkingOn : EFpStrMarkingOff));
			break;
		case EFpWordCmdBold:		ToggleBoldL(); break;
		case EFpWordCmdItalic:		ToggleItalicL(); break;
		case EFpWordCmdUnderline:	ToggleUnderlineL(); break;
		case EFpWordCmdStrike:		ToggleStrikeL(); break;
		case EFpWordCmdBullet:		ToggleBulletL(); break;
		case EFpWordCmdAlignL:		SetAlignmentL(CParaFormat::ELeftAlign); break;
		case EFpWordCmdAlignC:		SetAlignmentL(CParaFormat::ECenterAlign); break;
		case EFpWordCmdAlignR:		SetAlignmentL(CParaFormat::ERightAlign); break;
		case EFpWordCmdH1:			SetHeadingL(1); break;
		case EFpWordCmdH2:			SetHeadingL(2); break;
		case EFpWordCmdH3:			SetHeadingL(3); break;
		case EFpWordCmdNormal:		SetHeadingL(0); break;
		case EFpWordCmdSizeSmall:	SetFontSizeL(KSizeSmall); break;
		case EFpWordCmdSizeNormal:	SetFontSizeL(KSizeNormal); break;
		case EFpWordCmdSizeLarge:	SetFontSizeL(KSizeLarge); break;
		case EFpWordCmdSizeHuge:	SetFontSizeL(KSizeHuge); break;
		case EFpWordCmdColourBlack:	SetTextColorL(KRgbBlack); break;
		case EFpWordCmdColourRed:	SetTextColorL(KRgbRed); break;
		case EFpWordCmdColourBlue:	SetTextColorL(KRgbBlue); break;
		case EFpWordCmdColourGreen:	SetTextColorL(TRgb(0, 128, 0)); break;
		case EFpWordCmdFind:
			{
			TBuf<128> text(iFind);
			if (QueryTextL(Str(EFpStrFind), text))
				{
				iFind = text;
				FindL();
				}
			}
			break;
		case EFpWordCmdFindNext:
			if (iFind.Length()) FindL();
			else CommandL(EFpWordCmdFind);
			break;
		case EFpWordCmdReplace:
			{
			TBuf<128> find(iFind);
			TBuf<128> with;
			if (QueryTextL(Str(EFpStrReplace), find) && QueryTextL(Str(EFpStrReplaceWith), with))
				{
				iFind = find;
				iReplace = with;
				ReplaceL();
				}
			}
			break;
		case EFpWordCmdWordCount:	WordCountL(); break;
		case EFpWordCmdUndo:		UndoL(); break;
		case EFpWordCmdEditCell:	if (iSheet) EditCellL(KNullDesC, ETrue); break;
		case EFpWordCmdClearCell:
			if (iSheet)
				{
				iSheet->Page().SetL(iSheet->iRow, iSheet->iCol, KNullDesC);
				SetModified();
				}
			break;
		case EFpWordCmdNextSheet:	if (iSheet) iSheet->NextPage(); break;
		case EFpWordCmdAddSheet:
			if (iSheet)
				{
				TBuf<32> name(Str(EFpStrSheet).Left(20));
				name.AppendNum(iSheet->PageCount() + 1);
				iSheet->AddPageL(name);
				while (iSheet->PageIndex() != iSheet->PageCount() - 1) iSheet->NextPage();
				SetModified();
				}
			break;
		default:
			break;
			}
		DrawDeferred();
		}

	// one menu (fpword.rss): what the current screen has not is hidden
	void DynInitMenuPaneL(TInt aResourceId, CEikMenuPane* aPane)
		{
		if (aResourceId == R_FPWORD_MENU)
			{
			const TBool home = iMode == EHome, doc = iMode == EEdit, sheet = iMode == ESheet && iSheet;
			const TBool picker = iMode == EPicker;
			static const TInt KDoc[] = { EFpWordCmdFormat, EFpWordCmdParagraph, EFpWordCmdSize, EFpWordCmdColour,
				EFpWordCmdMark, EFpWordCmdFind, EFpWordCmdFindNext, EFpWordCmdReplace, EFpWordCmdWordCount,
				EFpWordCmdUndo };
			static const TInt KSheet[] = { EFpWordCmdEditCell, EFpWordCmdClearCell, EFpWordCmdNextSheet,
				EFpWordCmdAddSheet };
			static const TInt KFile[] = { EFpWordCmdSave, EFpWordCmdSaveAs, EFpWordCmdOpenFile, EFpWordCmdNewDoc,
				EFpWordCmdNewSheet };
			for (TUint i = 0; i < sizeof(KDoc) / sizeof(KDoc[0]); ++i) aPane->SetItemDimmed(KDoc[i], !doc);
			for (TUint i = 0; i < sizeof(KSheet) / sizeof(KSheet[0]); ++i) aPane->SetItemDimmed(KSheet[i], !sheet);
			// the home list and the picker (Quickoffice's: Open and Exit; Recent files also Remove from list)
			for (TUint i = 0; i < sizeof(KFile) / sizeof(KFile[0]); ++i) aPane->SetItemDimmed(KFile[i], home || picker);
			aPane->SetItemDimmed(EFpWordCmdOpenItem, !(home || (picker && iPick.Count())));
			aPane->SetItemDimmed(EFpWordCmdRemoveRecent, !(picker && iPickRecent && iPick.Count()));
			if (doc && !iFind.Length()) aPane->SetItemDimmed(EFpWordCmdFindNext, ETrue);
			if (sheet && iSheet->PageCount() < 2) aPane->SetItemDimmed(EFpWordCmdNextSheet, ETrue);
			}
		else if (aResourceId == R_FPWORD_FORMAT)
			{
			aPane->SetItemButtonState(EFpWordCmdBold, iFormatBold ? EEikMenuItemSymbolOn : EEikMenuItemSymbolIndeterminate);
			aPane->SetItemButtonState(EFpWordCmdItalic, iFormatItalic ? EEikMenuItemSymbolOn : EEikMenuItemSymbolIndeterminate);
			aPane->SetItemButtonState(EFpWordCmdUnderline, iFormatUnderline ? EEikMenuItemSymbolOn : EEikMenuItemSymbolIndeterminate);
			aPane->SetItemButtonState(EFpWordCmdStrike, iFormatStrike ? EEikMenuItemSymbolOn : EEikMenuItemSymbolIndeterminate);
			}
		}

	void SetStartedWithFile() { iStartedWithFile = ETrue; }

private:
	// ---- find / replace ----
	void FindL()
		{
		TInt from = iEditor->CursorPos();
		TInt at = iEditor->FindTextL(&iFind, from, CEikEdwin::ENoBusyMessage);
		if (at == KErrNotFound && from > 0)
			at = iEditor->FindTextL(&iFind, 0, CEikEdwin::ENoBusyMessage);
		if (at == KErrNotFound) { Message(Str(EFpStrNotFound)); return; }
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
			SetModified();
			}
		TBuf<64> msg;
		Format(msg, EFpStrReplaced, KNullDesC, count);
		Message(msg);
		}

	// ---- queries (Avkon's: fpword.rss) ----
	TBool QueryTextL(const TDesC& aPrompt, TDes& aText, TBool /*aCell*/ = EFalse)
		{
		CAknTextQueryDialog* dlg = CAknTextQueryDialog::NewL(aText);
		dlg->PrepareLC(R_FPWORD_TEXT_QUERY);
		dlg->SetPromptL(aPrompt);
		return dlg->RunLD() != 0;
		}

	TBool ConfirmL(const TDesC& aText)
		{
		CAknQueryDialog* dlg = CAknQueryDialog::NewL();
		dlg->PrepareLC(R_FPWORD_CONFIRM_QUERY);
		dlg->SetPromptL(aText);
		return dlg->RunLD() != 0;
		}

	void SaveAsL()
		{
		TBuf<128> text;
		if (iFile.Length() && iPartialSource.Length() && iFile.CompareF(iPartialSource) == 0)
			{
			// a file read in part: a name of its own offered ("<name>-part")
			text.Copy(TParsePtrC(iFile).Name().Left(text.MaxLength() - 16));
			text.Append(_L("-part"));
			if (!iSheet) text.Append(TParsePtrC(iFile).Ext().Left(8));
			}
		else if (iFile.Length())
			text.Copy((iSheet ? TParsePtrC(iFile).Name() : TParsePtrC(iFile).NameAndExt()).Left(text.MaxLength()));
		else
			text.Copy(Str(iSheet ? EFpStrCalc : EFpStrWriter).Left(text.MaxLength()));
		if (!QueryTextL(Str(EFpStrSaveAs), text) || !text.Length())
			{
			iAfter = EAfterNothing;
			return;
			}
		TFileName name(Folder());
		name.Append(text.Left(name.MaxLength() - name.Length() - 6));
		if (!TParsePtrC(name).ExtPresent())
			{
			// .docx by default (the user, 2026-12-03); .txt only for a document opened from a .txt
			if (iSheet)
				name.Append(KXlsxExt);	// .csv only when typed: Save as makes an Excel file of a .csv too
			else if (!iIsDocx && iFile.Length() && TParsePtrC(iFile).Ext().CompareF(KTxtExt) == 0)
				name.Append(KTxtExt);
			else
				name.Append(KDocxExt);
			}
		if (iSheet && TParsePtrC(name).Ext().CompareF(KXlsxExt) != 0 && TParsePtrC(name).Ext().CompareF(KCsvExt) != 0)
			name.Append(KXlsxExt);	// as SaveToL names it
		if (iPartialSource.Length() && name.CompareF(iPartialSource) == 0)
			{
			Message(Str(EFpStrNewName));
			iAfter = EAfterNothing;
			return;
			}
		TEntry e;
		if (name.CompareF(iFile) != 0 && iCoeEnv->FsSession().Entry(name, e) == KErrNone)
			{
			TBuf<128> q;
			Format(q, EFpStrReplaceFile, TParsePtrC(name).NameAndExt());
			if (!ConfirmL(q))
				{
				iAfter = EAfterNothing;
				return;
				}
			}
		SaveToL(name);
		}

	// ---- leaving a document ----
	void AskSaveThenL(TAfter aAfter)
		{
		iAfter = aAfter;
		if (iModified && ConfirmL(Str(EFpStrSaveChanges)))
			SaveOrAskNameL();		// ContinueL when saved
		else
			ContinueL();
		}

	void BackL()
		{
		if (iMode == EPicker)
			{
			PickBackL();
			return;
			}
		if (iMarking)
			{
			// Back while marking ends the marking (the selection stays for the next format)
			iMarking = EFalse;
			Message(Str(EFpStrMarkingOff));
			return;
			}
		// a file opened from elsewhere (File manager) goes back there; one made here, to the list
		AskSaveThenL(iStartedWithFile ? EAfterExit : EAfterHome);
		}

	void ContinueL()
		{
		const TAfter after = iAfter;
		iAfter = EAfterNothing;
		switch (after)
			{
		case EAfterExit:
			iHost.Quit();
			break;
		case EAfterOpen:
			iPickReturn = iMode;
			OpenPickerL(Folder());
			break;
		case EAfterNewSheet: NewSheetL(); break;
		case EAfterNew:
		case EAfterHome:
			CloseSheet();
			{
			CRichText& rt = *iEditor->RichText();
			rt.Reset();
			iEditor->HandleTextChangedL();
			}
			iFile.Zero();
			iPartialSource.Zero();
			iDocImages = EFalse;
			iIsDocx = EFalse;
			iModified = EFalse;
			iMarking = EFalse;
			SetMode(after == EAfterNew ? EEdit : EHome);
			break;
		default: break;
			}
		}

	// ---- file picker: a standard list, the title pane naming the folder ----
	TFileName Folder() const
		{
		if (iFile.Length()) return TParsePtrC(iFile).DriveAndPath();
		TVolumeInfo v;
		return TFileName(iCoeEnv->FsSession().Volume(v, EDriveE) == KErrNone ? _L("E:\\") : _L("C:\\"));
		}

	void OpenPickerL(const TDesC& aFolder)
		{
		iPick.ResetAndDestroy();
		iPickFolder = aFolder;
		iPickRecent = EFalse;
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
		FillPickListL();
		}

	// the picker's rows from iPick: an icon (a folder, a drive, or the file's kind) and the name
	void FillPickListL()
		{
		CDesCArray* items = static_cast<CDesCArray*>(iPickList->Model()->ItemTextArray());
		items->Reset();
		for (TInt i = 0; i < iPick.Count(); ++i)
			{
			const TPickEntry& e = *iPick[i];
			TBuf<KMaxFileName + 4> row;
			TInt icon = e.iFolder ? EIcFolder : IconOf(e.iName);
			if (e.iFolder && e.iName.Length() == 2 && e.iName[1] == ':')
				icon = e.iName[0] == 'C' ? EIcPhone : EIcCard;
			row.AppendNum(icon);
			row.Append('\t');
			row.Append((iPickRecent ? TParsePtrC(e.iName).NameAndExt() : TPtrC(e.iName)).Left(KMaxFileName));
			items->AppendL(row);
			}
		iPickList->HandleItemRemovalL();
		iPickList->HandleItemAdditionL();
		iPickList->SetCurrentItemIndex(0);
		SetMode(EPicker);
		}

	void PickOpenL()
		{
		const TInt sel = iPickList->CurrentItemIndex();
		if (sel < 0 || sel >= iPick.Count()) return;
		const TPickEntry& e = *iPick[sel];
		TFileName path;
		if (!iPickRecent) path.Copy(iPickFolder);	// Recent files: the entry is the full path
		path.Append(e.iName);
		if (e.iFolder)
			{
			path.Append('\\');
			OpenPickerL(path);
			}
		else if (TParsePtrC(path).Ext().CompareF(KPdfExt) == 0)
			StartAppL(_L("fppdf.exe"), path);	// the PDF reader: the list stays behind it
		else
			{
			SetMode(iPickReturn == EPicker ? HomeMode() : iPickReturn);
			OpenL(path);
			}
		}

	void PickBackL()
		{
		// Recent files, a folder list without a folder, or a drive's root opened from the home list: back where it came from
		if (iPickRecent || !iPickFolder.Length() || (iPickReturn == EHome && iPickFolder.Length() <= 3))
			{
			iPickRecent = EFalse;
			SetMode(iPickReturn == EPicker ? HomeMode() : iPickReturn);
			return;
			}
		TFileName up(iPickFolder);
		up.SetLength(up.Length() - 1);
		const TInt slash = up.LocateReverse('\\');
		up.SetLength(slash >= 0 ? slash + 1 : 0);
		OpenPickerL(up.Length() > 3 || (up.Length() == 3 && up[2] == '\\') ? up : TFileName());
		}

	// ---- data ----
	MWordHost& iHost;
	CEikRichTextEditor* iEditor;
	CAknSingleGraphicStyleListBox* iHomeList;	// Recent files, New document, the drives (iHomeKinds)
	CAknSingleGraphicStyleListBox* iPickList;	// the file picker, and Recent files
	RArray<TInt> iHomeKinds;	// THomeRow of each row of the home list
	TBool iPickRecent;		// the picker shows Recent files (iPick holds full paths)
	CDesCArray* iStrings;	// r_fpword_strings (TFpWordString)
	TMode iMode;
	TMode iPickReturn;		// the screen the picker goes back to
	TInt iCbaId;			// the soft keys shown (UpdateCbaL)
	TBool iStartedWithFile;	// opened with a file (File manager): Back leaves the application
	TBuf<128> iFind;
	TBuf<128> iReplace;
	TFileName iFile;
	TBool iIsDocx;
	TBool iDocImages;			// the .docx read had pictures (only their place, [Image], is shown and saved)
	TFileName iPartialSource;
	TUint32 iLoadTicks;
	TFileName iLoadingFile;		// the file being read, for ShowProgress
	TInt iShownPercent;			// the percent last shown in the title while a file is read (-1: none yet)
	TInt iRunFlags;				// the character format the document's end has while a .docx is read (-1: not known):
	TRgb iRunColor;				// a run with the same one needs no ApplyCharFormatL (2026-12-09: a book took 333 s on
	TInt iRunSize;				// the phone, a format applied per run and per paragraph)
	TInt iParaKey;				// the same for the paragraph format (-1: not known)
	TBuf<4096> iPending;		// text for the document's end while a .docx is read, inserted at once (AddL, FlushL)
	TBool iModified;
	TBool iLoading;
	TAfter iAfter;
	TBool iFormatBold;
	TBool iMarking;			// "Mark text": the arrows extend the selection
	TInt iFontFileId;		// ClearlyU, added to the font server while the view lives (0: not added)
	TBool iFormatItalic;
	TBool iFormatUnderline;
	TBool iFormatStrike;
	RPointerArray<TPickEntry> iPick;
	TFileName iPickFolder;
	CSheet* iSheet;			// the open spreadsheet (.xlsx, .csv); NULL for a document
	TBuf<32> iNumber;		// a number being typed into the current cell
	TBool iNumberActive;
	};

// ============ Avkon boilerplate ============

class CWordAppUi : public CAknAppUi, public MWordHost
	{
public:
	void ConstructL()
		{
		// an S60 application (2026-12-08): its resource file (fpword.rss), the skin, the status pane and the CBA
		BaseConstructL(EAknEnableSkin);
		iView = new (ELeave) CWordView(*this);
		iView->SetMopParent(this);
		iView->ConstructL(ClientRect());
		AddToStackL(iView);
		if (iPendingFile.Length())
			{
			iView->SetStartedWithFile();
			iView->OpenL(iPendingFile);
			}
		}
	~CWordAppUi()
		{
		if (iView) { RemoveFromStack(iView); delete iView; }
		}
	void HandleCommandL(TInt aCommand)
		{
		if (iView) iView->CommandL(aCommand);
		else Exit();
		}
	void DynInitMenuPaneL(TInt aResourceId, CEikMenuPane* aMenuPane)
		{
		if (iView) iView->DynInitMenuPaneL(aResourceId, aMenuPane);
		}
	void HandleResourceChangeL(TInt aType)
		{
		CAknAppUi::HandleResourceChangeL(aType);
		if (iView && aType == KEikDynamicLayoutVariantSwitch) iView->SetRect(ClientRect());
		}
	void Quit() { Exit(); }
	TBool ProcessCommandParametersL(TApaCommand, TFileName& aDocumentName, const TDesC8&)
		{
		return aDocumentName.Length() && ConeUtils::FileExists(aDocumentName);
		}
	void OpenFileL(const TDesC& aFile)
		{
		if (!iView) iPendingFile = aFile;
		else if (iView->File().CompareF(aFile) != 0)
			{
			iView->SetStartedWithFile();
			iView->OpenL(aFile);
			}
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
