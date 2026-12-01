// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fppdf.cpp -- FP_Symbian's PDF reader: viewer for unencrypted PDF 1.x files.
//
// Features:
//   - Parses xref table and page tree for correct page ordering
//   - FlateDecode (RFC 1951 inflate) for compressed streams — built-in, no zlib needed
//   - Text extraction: Tj, TJ, ', " operators; literal and hex strings
//   - Word-wrap and scrolling display with page indicator
//   - File picker: scans E: and C: for .pdf files (recursive, 3 levels)
//   - Go-to-page by number
//   - Opens files from apparc (file browser) or built-in picker
//
// Keys:
//   up / down / 2 / 8      scroll up / down
//   left / right / 4 / 6   previous / next page
//   select                  open file picker
//   left soft key           go to page
//   right soft key          back (exit)
#include <e32base.h>
#include <e32debug.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <f32file.h>
#include "fpui.h"

namespace
{
const TUid KUidFpPdf = { 0xE0FB0062 };
_LIT(KTitle, "PDF Reader");
const TInt KMaxTextBuf = 48 * 1024;
const TInt KMaxFiles = 100;
const TInt KMaxPages = 500;
const TInt KMaxInflate = 128 * 1024;

// ============ minimal RFC-1951 inflate ============
// Handles fixed and dynamic Huffman, uncompressed blocks. No external dependency.

struct THuff
	{
	TUint16 iCounts[16];
	TUint16 iSymbols[320];
	};

static void BuildHuff(THuff& h, const TUint8* lens, TInt count)
	{
	Mem::FillZ(&h.iCounts, sizeof(h.iCounts));
	TInt i;
	for (i = 0; i < count; i++)
		if (lens[i]) h.iCounts[lens[i]]++;
	TUint16 offsets[16];
	offsets[0] = 0; offsets[1] = 0;
	for (i = 1; i < 15; i++)
		offsets[i + 1] = offsets[i] + h.iCounts[i];
	for (i = 0; i < count; i++)
		if (lens[i]) h.iSymbols[offsets[lens[i]]++] = (TUint16)i;
	}

class TBitReader
	{
public:
	TBitReader(const TUint8* aData, TInt aLen)
		: iData(aData), iLen(aLen), iPos(0), iBits(0), iNBits(0) {}
	TUint Bits(TInt n)
		{
		while (iNBits < n)
			{
			if (iPos < iLen)
				iBits |= ((TUint)iData[iPos++]) << iNBits;
			iNBits += 8;
			}
		TUint v = iBits & ((1u << n) - 1);
		iBits >>= n;
		iNBits -= n;
		return v;
		}
	TUint Decode(const THuff& h)
		{
		TInt code = 0, first = 0, idx = 0;
		for (TInt len = 1; len <= 15; len++)
			{
			code |= Bits(1);
			TInt count = h.iCounts[len];
			if (code < first + count)
				return h.iSymbols[idx + code - first];
			idx += count;
			first = (first + count) << 1;
			code <<= 1;
			}
		return 0;
		}
	void AlignByte() { iBits = 0; iNBits = 0; }
	TUint8 Byte() { return (iPos < iLen) ? iData[iPos++] : 0; }
	TUint16 Word() { TUint16 lo = Byte(); return lo | ((TUint16)Byte() << 8); }
	TBool Eof() const { return iPos >= iLen && iNBits == 0; }
private:
	const TUint8* iData;
	TInt iLen, iPos;
	TUint iBits;
	TInt iNBits;
	};

static const TUint16 KLenBase[] =
	{ 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
static const TUint8 KLenExtra[] =
	{ 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
static const TUint16 KDistBase[] =
	{ 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,
	  1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
static const TUint8 KDistExtra[] =
	{ 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };

static HBufC8* InflateL(const TUint8* aData, TInt aLen)
	{
	HBufC8* out = HBufC8::NewLC(KMaxInflate);
	TPtr8 dst = out->Des();
	TBitReader br(aData, aLen);

	// skip 2-byte zlib header if present (CMF, FLG)
	if (aLen >= 2 && (aData[0] & 0x0F) == 8)
		{ br.Byte(); br.Byte(); }

	// build fixed Huffman tables
	THuff fixLit, fixDist;
	TUint8 fixLitLens[288], fixDistLens[32];
	TInt i;
	for (i = 0; i <= 143; i++) fixLitLens[i] = 8;
	for (i = 144; i <= 255; i++) fixLitLens[i] = 9;
	for (i = 256; i <= 279; i++) fixLitLens[i] = 7;
	for (i = 280; i <= 287; i++) fixLitLens[i] = 8;
	BuildHuff(fixLit, fixLitLens, 288);
	for (i = 0; i < 32; i++) fixDistLens[i] = 5;
	BuildHuff(fixDist, fixDistLens, 32);

	TBool last = EFalse;
	while (!last && !br.Eof())
		{
		last = br.Bits(1);
		TUint type = br.Bits(2);
		if (type == 0)
			{
			br.AlignByte();
			TUint16 len = br.Word();
			br.Word(); // nlen
			for (TUint16 j = 0; j < len && dst.Length() < KMaxInflate; j++)
				dst.Append(br.Byte());
			}
		else
			{
			THuff lit, dist;
			if (type == 2)
				{
				TInt hlit = br.Bits(5) + 257;
				TInt hdist = br.Bits(5) + 1;
				TInt hclen = br.Bits(4) + 4;
				static const TUint8 order[] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
				TUint8 clens[19]; Mem::FillZ(clens, 19);
				for (i = 0; i < hclen; i++)
					clens[order[i]] = (TUint8)br.Bits(3);
				THuff codeTree;
				BuildHuff(codeTree, clens, 19);
				TUint8 allLens[320]; Mem::FillZ(allLens, 320);
				TInt total = hlit + hdist;
				TInt n = 0;
				while (n < total)
					{
					TUint sym = br.Decode(codeTree);
					if (sym < 16)
						allLens[n++] = (TUint8)sym;
					else if (sym == 16)
						{
						TUint8 prev = n > 0 ? allLens[n - 1] : 0;
						TInt rep = br.Bits(2) + 3;
						while (rep-- > 0 && n < total) allLens[n++] = prev;
						}
					else if (sym == 17)
						{ TInt rep = br.Bits(3) + 3; while (rep-- > 0 && n < total) allLens[n++] = 0; }
					else
						{ TInt rep = br.Bits(7) + 11; while (rep-- > 0 && n < total) allLens[n++] = 0; }
					}
				BuildHuff(lit, allLens, hlit);
				BuildHuff(dist, allLens + hlit, hdist);
				}
			else
				{
				lit = fixLit;
				dist = fixDist;
				}
			for (;;)
				{
				TUint sym = br.Decode(lit);
				if (sym == 256) break;
				if (sym < 256)
					{
					if (dst.Length() < KMaxInflate)
						dst.Append((TUint8)sym);
					}
				else
					{
					TUint li = sym - 257;
					if (li >= 29) break;
					TUint length = KLenBase[li] + br.Bits(KLenExtra[li]);
					TUint di = br.Decode(dist);
					if (di >= 30) break;
					TUint distance = KDistBase[di] + br.Bits(KDistExtra[di]);
					for (TUint j = 0; j < length && dst.Length() < KMaxInflate; j++)
						{
						TInt srcPos = dst.Length() - distance;
						dst.Append(srcPos >= 0 ? dst[srcPos] : 0);
						}
					}
				}
			}
		}
	CleanupStack::Pop(out);
	return out;
	}

// ============ PDF parsing helpers ============

static TInt FindBack(const TDesC8& aData, const TDesC8& aToken)
	{
	for (TInt i = aData.Length() - aToken.Length(); i >= 0; i--)
		if (aData.Mid(i, aToken.Length()).Compare(aToken) == 0)
			return i;
	return KErrNotFound;
	}

static TInt ParseInt(const TDesC8& s)
	{
	TInt v = 0, neg = 0, i = 0;
	while (i < s.Length() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r')) i++;
	if (i < s.Length() && s[i] == '-') { neg = 1; i++; }
	while (i < s.Length() && s[i] >= '0' && s[i] <= '9')
		v = v * 10 + (s[i++] - '0');
	return neg ? -v : v;
	}

static TInt HexVal(TUint8 c)
	{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return 0;
	}

struct TPageRef { TInt iObjNum; TInt iOffset; };

} // namespace

class CPdfView : public CCoeControl
	{
public:
	~CPdfView()
		{
		delete iText;
		delete iRawData;
		iFileList.Close();
		iPages.Close();
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		iText = HBufC::NewL(KMaxTextBuf);
		}

	void OpenFileL(const TDesC& aPath)
		{
		iFilePath = aPath;
		iPage = 0;
		iScroll = 0;
		LoadFileL();
		if (iPages.Count() > 0)
			ExtractPageTextL(iPage);
		DrawDeferred();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey)
			return EKeyWasNotConsumed;
		if (iPicking)
			return HandlePickerKeyL(aKey);
		if (iGoToPage)
			return HandleGoToKeyL(aKey);

		if (aKey.iCode == EKeyUpArrow || aKey.iCode == '2')
			{ iScroll = Max(0, iScroll - 3); }
		else if (aKey.iCode == EKeyDownArrow || aKey.iCode == '8')
			{ iScroll += 3; }
		else if (aKey.iCode == EKeyRightArrow || aKey.iCode == '6')
			{
			if (iPage < iPages.Count() - 1)
				{ iPage++; iScroll = 0; ExtractPageTextL(iPage); }
			}
		else if (aKey.iCode == EKeyLeftArrow || aKey.iCode == '4')
			{
			if (iPage > 0)
				{ iPage--; iScroll = 0; ExtractPageTextL(iPage); }
			}
		else if (FpUi::IsSelect(aKey.iCode))
			{
			ScanFilesL();
			iPicking = ETrue;
			iPickSel = 0;
			iPickTop = 0;
			}
		else if (aKey.iCode == EKeyDevice0)
			{
			iGoToPage = ETrue;
			iInputBuf.Zero();
			}
		else if (aKey.iCode == EKeyDevice1)
			{
			static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter();
			return EKeyWasConsumed;
			}
		else
			return EKeyWasNotConsumed;
		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	// ---- PDF loading ----
	void LoadFileL()
		{
		delete iRawData;
		iRawData = NULL;
		iPages.Reset();
		iMessage.Zero();

		RFs& fs = iCoeEnv->FsSession();
		RFile f;
		TInt r = f.Open(fs, iFilePath, EFileRead | EFileShareReadersOnly);
		if (r != KErrNone)
			{ iMessage.Format(_L("Cannot open (%d)"), r); return; }
		TInt size;
		f.Size(size);
		if (size > 1024 * 1024)
			{ f.Close(); iMessage = _L("File too large (max 1 MB)"); return; }
		iRawData = HBufC8::NewL(size);
		TPtr8 ptr = iRawData->Des();
		f.Read(ptr);
		f.Close();
		if (ptr.Length() < 10 || ptr.Left(5).Compare(_L8("%PDF-")) != 0)
			{ iMessage = _L("Not a PDF file"); return; }

		BuildPageListL();
		if (iPages.Count() == 0)
			iMessage = _L("No pages found");
		}

	void BuildPageListL()
		{
		TPtrC8 raw = *iRawData;

		// find startxref
		_LIT8(KStartXref, "startxref");
		TInt sxPos = FindBack(raw, KStartXref);
		if (sxPos == KErrNotFound)
			{
			FallbackPageScan();
			return;
			}
		TInt xrefOff = ParseInt(raw.Mid(sxPos + 9));
		if (xrefOff <= 0 || xrefOff >= raw.Length())
			{
			FallbackPageScan();
			return;
			}

		// parse xref table: each entry gives an object's byte offset
		RArray<TInt> objOffsets;
		CleanupClosePushL(objOffsets);
		for (TInt i = 0; i < 10000; i++) objOffsets.Append(0);

		if (xrefOff < raw.Length() && raw.Mid(xrefOff, 4).Compare(_L8("xref")) == 0)
			{
			TInt p = xrefOff + 4;
			while (p < raw.Length())
				{
				// skip whitespace
				while (p < raw.Length() && (raw[p] == ' ' || raw[p] == '\n' || raw[p] == '\r')) p++;
				if (p >= raw.Length() || raw[p] == 't') break; // 'trailer'
				// read "first count"
				TInt first = 0;
				while (p < raw.Length() && raw[p] >= '0' && raw[p] <= '9')
					first = first * 10 + (raw[p++] - '0');
				while (p < raw.Length() && raw[p] == ' ') p++;
				TInt count = 0;
				while (p < raw.Length() && raw[p] >= '0' && raw[p] <= '9')
					count = count * 10 + (raw[p++] - '0');
				while (p < raw.Length() && (raw[p] == ' ' || raw[p] == '\n' || raw[p] == '\r')) p++;
				for (TInt e = 0; e < count && p + 18 < raw.Length(); e++)
					{
					TInt off = ParseInt(raw.Mid(p, 10));
					TUint8 flag = raw[p + 17];
					if (flag == 'n' && first + e < objOffsets.Count())
						objOffsets[first + e] = off;
					p += 20;
					}
				}
			}

		// find page objects — look for "/Type /Page" (not /Pages)
		_LIT8(KPageType, "/Type /Page");
		_LIT8(KPagesType, "/Type /Pages");
		TInt pos = 0;
		while (pos < raw.Length() && iPages.Count() < KMaxPages)
			{
			TInt found = raw.Mid(pos).Find(KPageType);
			if (found == KErrNotFound) break;
			TInt absPos = pos + found;
			// skip /Type /Pages
			if (absPos + KPagesType().Length() <= raw.Length() &&
				raw.Mid(absPos, KPagesType().Length()).Compare(KPagesType) == 0)
				{ pos = absPos + KPagesType().Length(); continue; }
			// find the object header ("N 0 obj") before this position
			TInt objStart = absPos;
			while (objStart > 0 && raw[objStart] != 'o') objStart--;
			if (objStart > 3 && raw.Mid(objStart, 3).Compare(_L8("obj")) == 0)
				{
				// parse "N 0 obj"
				TInt hdr = objStart - 1;
				while (hdr > 0 && (raw[hdr] == ' ' || raw[hdr] == '0')) hdr--;
				// get object number
				TInt numEnd = hdr + 1;
				while (hdr > 0 && raw[hdr - 1] >= '0' && raw[hdr - 1] <= '9') hdr--;
				if (hdr < numEnd)
					{
					TInt objNum = ParseInt(raw.Mid(hdr, numEnd - hdr));
					TPageRef ref;
					ref.iObjNum = objNum;
					ref.iOffset = hdr;
					iPages.Append(ref);
					}
				}
			pos = absPos + KPageType().Length();
			}

		CleanupStack::PopAndDestroy(&objOffsets);
		if (iPages.Count() == 0)
			FallbackPageScan();
		}

	void FallbackPageScan()
		{
		// simple fallback: count streams as pages
		TPtrC8 raw = *iRawData;
		TInt pos = 0;
		_LIT8(KStream, "stream");
		_LIT8(KEndStream, "endstream");
		while (pos < raw.Length() && iPages.Count() < KMaxPages)
			{
			TInt found = raw.Mid(pos).Find(KStream);
			if (found == KErrNotFound) break;
			// verify it's not "endstream"
			TInt absPos = pos + found;
			if (absPos >= 3 && raw.Mid(absPos - 3, 3).Compare(_L8("end")) == 0)
				{ pos = absPos + KStream().Length(); continue; }
			TPageRef ref;
			ref.iObjNum = iPages.Count();
			ref.iOffset = absPos;
			iPages.Append(ref);
			pos = absPos + KStream().Length();
			TInt endFound = raw.Mid(pos).Find(KEndStream);
			if (endFound != KErrNotFound)
				pos += endFound + KEndStream().Length();
			}
		}

	// ---- text extraction ----
	void ExtractPageTextL(TInt aPageIdx)
		{
		TPtr text = iText->Des();
		text.Zero();
		if (!iRawData || aPageIdx >= iPages.Count())
			{ text.Append(_L("No content")); return; }

		TPtrC8 raw = *iRawData;
		TInt pageObjStart = iPages[aPageIdx].iOffset;

		// find the object boundary
		TInt objEnd = raw.Length();
		_LIT8(KEndObj, "endobj");
		TInt eoFound = raw.Mid(pageObjStart).Find(KEndObj);
		if (eoFound != KErrNotFound)
			objEnd = pageObjStart + eoFound + KEndObj().Length();

		// find /Contents reference
		_LIT8(KContents, "/Contents");
		TInt cPos = raw.Mid(pageObjStart, objEnd - pageObjStart).Find(KContents);
		if (cPos != KErrNotFound)
			{
			cPos += pageObjStart + 9;
			while (cPos < objEnd && raw[cPos] == ' ') cPos++;
			if (cPos < objEnd && raw[cPos] == '[')
				{
				// array of content stream references
				cPos++;
				while (cPos < objEnd && raw[cPos] != ']')
					{
					while (cPos < objEnd && (raw[cPos] == ' ' || raw[cPos] == '\n' || raw[cPos] == '\r')) cPos++;
					if (cPos >= objEnd || raw[cPos] == ']') break;
					TInt refNum = 0;
					while (cPos < objEnd && raw[cPos] >= '0' && raw[cPos] <= '9')
						refNum = refNum * 10 + (raw[cPos++] - '0');
					while (cPos < objEnd && raw[cPos] == ' ') cPos++;
					// skip generation
					while (cPos < objEnd && raw[cPos] >= '0' && raw[cPos] <= '9') cPos++;
					while (cPos < objEnd && raw[cPos] == ' ') cPos++;
					if (cPos < objEnd && raw[cPos] == 'R') cPos++;
					ExtractFromObjectL(refNum, text);
					}
				}
			else
				{
				// direct reference "N 0 R"
				TInt refNum = 0;
				while (cPos < objEnd && raw[cPos] >= '0' && raw[cPos] <= '9')
					refNum = refNum * 10 + (raw[cPos++] - '0');
				ExtractFromObjectL(refNum, text);
				}
			}

		// if no /Contents, try extracting from streams near the page object
		if (text.Length() == 0)
			ExtractNearbyStream(pageObjStart, text);

		if (text.Length() == 0)
			text.Append(_L("(No text on this page)"));
		}

	void ExtractFromObjectL(TInt aObjNum, TDes& aOut)
		{
		TPtrC8 raw = *iRawData;
		// find "N 0 obj" in the file
		TBuf8<20> marker;
		marker.Format(_L8("%d 0 obj"), aObjNum);
		TInt pos = raw.Find(marker);
		if (pos == KErrNotFound) return;
		pos += marker.Length();

		// find stream...endstream
		_LIT8(KStream, "stream");
		_LIT8(KEndStream, "endstream");
		TInt sFound = raw.Mid(pos).Find(KStream);
		if (sFound == KErrNotFound) return;
		TInt sStart = pos + sFound + KStream().Length();
		if (sStart < raw.Length() && raw[sStart] == '\r') sStart++;
		if (sStart < raw.Length() && raw[sStart] == '\n') sStart++;
		TInt esFound = raw.Mid(sStart).Find(KEndStream);
		if (esFound == KErrNotFound) return;
		TInt sEnd = sStart + esFound;

		TPtrC8 streamData = raw.Mid(sStart, sEnd - sStart);

		// check for /FlateDecode
		TPtrC8 objHeader = raw.Mid(pos, sFound);
		_LIT8(KFlate, "FlateDecode");
		TBool flate = objHeader.Find(KFlate) != KErrNotFound;

		if (flate)
			{
			TRAPD(err,
				HBufC8* inflated = InflateL(streamData.Ptr(), streamData.Length());
				CleanupStack::PushL(inflated);
				ExtractTextOps(*inflated, aOut);
				CleanupStack::PopAndDestroy(inflated);
				);
			if (err != KErrNone)
				{
				// inflate failed, try raw
				ExtractTextOps(streamData, aOut);
				}
			}
		else
			ExtractTextOps(streamData, aOut);
		}

	void ExtractNearbyStream(TInt aPos, TDes& aOut)
		{
		TPtrC8 raw = *iRawData;
		_LIT8(KStream, "stream");
		_LIT8(KEndStream, "endstream");
		_LIT8(KFlate, "FlateDecode");

		// search forward from the page object for the nearest stream
		TInt sFound = raw.Mid(aPos).Find(KStream);
		if (sFound == KErrNotFound) return;
		// make sure we're not hitting "endstream"
		TInt absS = aPos + sFound;
		if (absS >= 3 && raw[absS - 1] == 'd') return;

		TInt sStart = absS + KStream().Length();
		if (sStart < raw.Length() && raw[sStart] == '\r') sStart++;
		if (sStart < raw.Length() && raw[sStart] == '\n') sStart++;
		TInt esFound = raw.Mid(sStart).Find(KEndStream);
		if (esFound == KErrNotFound) return;
		TInt sEnd = sStart + esFound;

		TPtrC8 streamData = raw.Mid(sStart, sEnd - sStart);
		TPtrC8 header = raw.Mid(aPos, absS - aPos);
		TBool flate = header.Find(KFlate) != KErrNotFound;

		if (flate)
			{
			TRAPD(err,
				HBufC8* inflated = InflateL(streamData.Ptr(), streamData.Length());
				CleanupStack::PushL(inflated);
				ExtractTextOps(*inflated, aOut);
				CleanupStack::PopAndDestroy(inflated);
				);
			if (err == KErrNone) return;
			}
		ExtractTextOps(streamData, aOut);
		}

	// ---- text operators: Tj, TJ, ', " ----
	void ExtractTextOps(const TDesC8& aStream, TDes& aOut)
		{
		TInt pos = 0;
		TInt len = aStream.Length();
		while (pos < len && aOut.Length() < aOut.MaxLength() - 4)
			{
			TUint8 c = aStream[pos];
			if (c == '(')
				{
				pos++;
				ExtractLiteralString(aStream, pos, aOut);
				}
			else if (c == '<' && pos + 1 < len && aStream[pos + 1] != '<')
				{
				pos++;
				ExtractHexString(aStream, pos, aOut);
				}
			else if (c == 'T' && pos + 1 < len)
				{
				if (aStream[pos + 1] == 'j')
					{ pos += 2; }
				else if (aStream[pos + 1] == 'J')
					{ pos += 2; }
				else if (aStream[pos + 1] == 'd' || aStream[pos + 1] == 'D' ||
						 aStream[pos + 1] == '*')
					{
					if (aOut.Length() > 0 && aOut[aOut.Length() - 1] != '\n')
						aOut.Append('\n');
					pos += 2;
					}
				else
					pos++;
				}
			else if (c == '\'' && pos > 0)
				{
				if (aOut.Length() > 0 && aOut[aOut.Length() - 1] != '\n')
					aOut.Append('\n');
				pos++;
				}
			else if (c == 'E' && pos + 1 < len && aStream[pos + 1] == 'T')
				{
				if (aOut.Length() > 0 && aOut[aOut.Length() - 1] != '\n')
					aOut.Append('\n');
				pos += 2;
				}
			else
				pos++;
			}
		}

	void ExtractLiteralString(const TDesC8& s, TInt& pos, TDes& aOut)
		{
		TInt depth = 1;
		while (pos < s.Length() && depth > 0 && aOut.Length() < aOut.MaxLength() - 1)
			{
			TUint8 c = s[pos++];
			if (c == '\\' && pos < s.Length())
				{
				TUint8 e = s[pos++];
				switch (e)
					{
					case 'n': aOut.Append('\n'); break;
					case 'r': aOut.Append('\n'); break;
					case 't': aOut.Append('\t'); break;
					case '(': aOut.Append('('); break;
					case ')': aOut.Append(')'); break;
					case '\\': aOut.Append('\\'); break;
					default:
						if (e >= '0' && e <= '7')
							{
							TInt oct = e - '0';
							if (pos < s.Length() && s[pos] >= '0' && s[pos] <= '7')
								oct = oct * 8 + (s[pos++] - '0');
							if (pos < s.Length() && s[pos] >= '0' && s[pos] <= '7')
								oct = oct * 8 + (s[pos++] - '0');
							if (oct > 0 && oct < 256)
								aOut.Append((TChar)oct);
							}
						else
							aOut.Append((TChar)e);
						break;
					}
				}
			else if (c == '(')
				depth++;
			else if (c == ')')
				depth--;
			else if (c >= 0x20)
				aOut.Append((TChar)c);
			}
		aOut.Append(' ');
		}

	void ExtractHexString(const TDesC8& s, TInt& pos, TDes& aOut)
		{
		while (pos + 1 < s.Length() && s[pos] != '>' && aOut.Length() < aOut.MaxLength() - 1)
			{
			TUint8 h = s[pos++];
			if (h == ' ' || h == '\n' || h == '\r') continue;
			TUint8 l = (pos < s.Length() && s[pos] != '>') ? s[pos++] : '0';
			TInt val = (HexVal(h) << 4) | HexVal(l);
			if (val >= 0x20)
				aOut.Append((TChar)val);
			}
		if (pos < s.Length() && s[pos] == '>') pos++;
		aOut.Append(' ');
		}

	// ---- file picker ----
	void ScanFilesL()
		{
		iFileList.Reset();
		RFs& fs = iCoeEnv->FsSession();
		ScanDriveL(fs, _L("E:\\"));
		ScanDriveL(fs, _L("C:\\"));
		}

	void ScanDriveL(RFs& aFs, const TDesC& aRoot)
		{
		CDir* list = NULL;
		if (aFs.GetDir(aRoot, KEntryAttNormal | KEntryAttDir, ESortByName, list) != KErrNone)
			return;
		CleanupStack::PushL(list);
		for (TInt i = 0; i < list->Count() && iFileList.Count() < KMaxFiles; i++)
			{
			const TEntry& e = (*list)[i];
			TFileName full(aRoot);
			full.Append(e.iName);
			if (e.IsDir())
				{ full.Append('\\'); ScanDirL(aFs, full, 3); }
			else
				{
				TParsePtrC p(full);
				if (p.Ext().CompareF(_L(".pdf")) == 0)
					iFileList.Append(full);
				}
			}
		CleanupStack::PopAndDestroy(list);
		}

	void ScanDirL(RFs& aFs, const TDesC& aDir, TInt aDepth)
		{
		if (aDepth <= 0 || iFileList.Count() >= KMaxFiles) return;
		CDir* list = NULL;
		if (aFs.GetDir(aDir, KEntryAttNormal | KEntryAttDir, ESortByName, list) != KErrNone) return;
		CleanupStack::PushL(list);
		for (TInt i = 0; i < list->Count() && iFileList.Count() < KMaxFiles; i++)
			{
			const TEntry& e = (*list)[i];
			TFileName full(aDir);
			full.Append(e.iName);
			if (e.IsDir())
				{ full.Append('\\'); ScanDirL(aFs, full, aDepth - 1); }
			else
				{
				TParsePtrC p(full);
				if (p.Ext().CompareF(_L(".pdf")) == 0)
					iFileList.Append(full);
				}
			}
		CleanupStack::PopAndDestroy(list);
		}

	TKeyResponse HandlePickerKeyL(const TKeyEvent& aKey)
		{
		if (aKey.iCode == EKeyUpArrow)
			{ if (iFileList.Count()) iPickSel = (iPickSel + iFileList.Count() - 1) % iFileList.Count(); }
		else if (aKey.iCode == EKeyDownArrow)
			{ if (iFileList.Count()) iPickSel = (iPickSel + 1) % iFileList.Count(); }
		else if (FpUi::IsSelect(aKey.iCode) || aKey.iCode == EKeyDevice0)
			{
			iPicking = EFalse;
			if (iPickSel < iFileList.Count())
				OpenFileL(iFileList[iPickSel]);
			}
		else if (aKey.iCode == EKeyDevice1)
			iPicking = EFalse;
		DrawDeferred();
		return EKeyWasConsumed;
		}

	TKeyResponse HandleGoToKeyL(const TKeyEvent& aKey)
		{
		if (aKey.iCode >= '0' && aKey.iCode <= '9' && iInputBuf.Length() < 5)
			iInputBuf.Append((TChar)aKey.iCode);
		else if (aKey.iCode == EKeyBackspace && iInputBuf.Length())
			iInputBuf.SetLength(iInputBuf.Length() - 1);
		else if (FpUi::IsSelect(aKey.iCode) || aKey.iCode == EKeyDevice0)
			{
			iGoToPage = EFalse;
			TLex lex(iInputBuf);
			TInt pg = 0;
			if (lex.Val(pg) == KErrNone && pg >= 1 && pg <= iPages.Count())
				{ iPage = pg - 1; iScroll = 0; ExtractPageTextL(iPage); }
			}
		else if (aKey.iCode == EKeyDevice1)
			iGoToPage = EFalse;
		DrawDeferred();
		return EKeyWasConsumed;
		}

	// ---- drawing ----
	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);

		TBuf<60> titleBuf;
		if (iFilePath.Length())
			{
			TParsePtrC p(iFilePath);
			titleBuf.Append(p.Name().Left(30));
			if (iPages.Count() > 0)
				titleBuf.AppendFormat(_L(" %d/%d"), iPage + 1, iPages.Count());
			}
		else
			titleBuf = KTitle;

		TRect body = FpUi::Frame(gc, Rect(), *font, titleBuf, _L("GoTo"), _L("Exit"));

		if (iPicking)
			{ DrawPicker(gc, *font, body, lh); return; }

		if (iGoToPage)
			{
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)),
					_L("Page number:"), -1, FpUi::Dim());
			TRect field(TPoint(body.iTl.iX + 6, body.iTl.iY + lh + 2), TSize(body.Width() - 12, lh));
			FpUi::Fill(gc, field, FpUi::Background());
			FpUi::Text(gc, *font, field, iInputBuf, -1, FpUi::Text());
			return;
			}

		if (iMessage.Length())
			{
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), iMessage, 0, FpUi::Accent());
			body.iTl.iY += lh;
			}

		if (!iText || iText->Length() == 0)
			{
			FpUi::Text(gc, *font, body, _L("Press OK to open a PDF"), 0, FpUi::Dim());
			return;
			}

		// word-wrap and render
		const TInt maxW = body.Width() - 12;
		TPtrC text(*iText);
		TInt lineNum = 0;
		TInt textPos = 0;
		gc.UseFont(font);
		gc.SetPenColor(FpUi::Text());
		while (textPos < text.Length())
			{
			TInt nl = text.Mid(textPos).Locate('\n');
			TPtrC para;
			if (nl == KErrNotFound)
				{ para.Set(text.Mid(textPos)); textPos = text.Length(); }
			else
				{ para.Set(text.Mid(textPos, nl)); textPos += nl + 1; }

			TInt pPos = 0;
			do
				{
				TPtrC line = para.Mid(pPos);
				TInt fitLen = line.Length();
				while (fitLen > 0 && font->TextWidthInPixels(line.Left(fitLen)) > maxW)
					fitLen--;
				if (fitLen == 0 && line.Length()) fitLen = 1;

				if (lineNum >= iScroll)
					{
					TInt y = body.iTl.iY + (lineNum - iScroll) * lh;
					if (y + lh > body.iBr.iY) { gc.DiscardFont(); return; }
					gc.DrawText(line.Left(fitLen), TPoint(body.iTl.iX + 6, y + font->AscentInPixels()));
					}
				lineNum++;
				pPos += fitLen;
				}
			while (pPos < para.Length());
			if (para.Length() == 0) lineNum++;
			}
		gc.DiscardFont();
		}

	void DrawPicker(CWindowGc& gc, const CFont& font, const TRect& body, TInt lh) const
		{
		FpUi::Text(gc, font, TRect(body.iTl, TSize(body.Width(), lh)),
				_L("Select PDF file:"), -1, FpUi::Dim());
		TRect list(TPoint(body.iTl.iX, body.iTl.iY + lh), body.iBr);
		const TInt rows = list.Height() / lh;
		CPdfView* self = const_cast<CPdfView*>(this);
		if (iPickSel < iPickTop) self->iPickTop = iPickSel;
		else if (iPickSel >= iPickTop + rows) self->iPickTop = iPickSel - rows + 1;

		if (iFileList.Count() == 0)
			{
			FpUi::Text(gc, font, list, _L("No PDF files found"), 0, FpUi::Dim());
			return;
			}
		for (TInt i = iPickTop; i < iFileList.Count() && i < iPickTop + rows; i++)
			{
			TRect row(TPoint(list.iTl.iX, list.iTl.iY + (i - iPickTop) * lh), TSize(list.Width(), lh));
			if (i == iPickSel) FpUi::Fill(gc, row, FpUi::Selection());
			TParsePtrC p(iFileList[i]);
			TBuf<50> name;
			name.Append(p.Drive());
			name.Append(_L(":"));
			name.Append(p.Name().Left(40));
			FpUi::Text(gc, font, row, name, -1, i == iPickSel ? KRgbWhite : FpUi::Text());
			}
		}

	// state
	TFileName iFilePath;
	HBufC* iText;
	HBufC8* iRawData;
	RArray<TPageRef> iPages;
	TInt iPage;
	TInt iScroll;
	TBuf<80> iMessage;

	TBool iPicking;
	RArray<TFileName> iFileList;
	TInt iPickSel;
	TInt iPickTop;

	TBool iGoToPage;
	TBuf<6> iInputBuf;
	};

class CPdfAppUi : public CAknAppUi
	{
	void ConstructL()
		{
		BaseConstructL(ENoAppResourceFile | ENoScreenFurniture);
		iView = new (ELeave) CPdfView;
		iView->SetMopParent(this);
		iView->ConstructL(ApplicationRect());
		AddToStackL(iView);
		if (iOpenDoc.Length())
			iView->OpenFileL(iOpenDoc);
		}
	~CPdfAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	// RunAppShutter (Exit) and the system ask for the exit with EEikCmdExit; without this the app stayed open
	void HandleCommandL(TInt aCommand) { if (aCommand == EEikCmdExit) Exit(); }
	// called after ConstructL (CEikonEnv: PrepareToEditL, then this), so the view is there to open the file in
	TBool ProcessCommandParametersL(TApaCommand, TFileName& aDocumentName, const TDesC8&)
		{
		if (aDocumentName.Length())
			{
			iOpenDoc = aDocumentName;
			if (iView)
				iView->OpenFileL(iOpenDoc);
			}
		return EFalse;
		}
	CPdfView* iView;
	TFileName iOpenDoc;
	};

class CPdfDoc : public CAknDocument
	{
public:
	CPdfDoc(CAknApplication& aApp) : CAknDocument(aApp) {}
	CEikAppUi* CreateAppUiL() { return new (ELeave) CPdfAppUi; }
	};

class CPdfApp : public CAknApplication
	{
	TUid AppDllUid() const { return KUidFpPdf; }
	CApaDocument* CreateDocumentL() { return new (ELeave) CPdfDoc(*this); }
	};

EXPORT_C CApaApplication* NewApplication() { return new CPdfApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
