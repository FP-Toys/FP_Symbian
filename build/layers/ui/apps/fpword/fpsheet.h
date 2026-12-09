// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpsheet.h -- spreadsheets in Documents (fpword, 2026-12-07, the user's list): .xlsx and .csv.
//
//   - reads an .xlsx (Office Open XML: xl/workbook.xml, its relationships, xl/sharedStrings.xml and each
//     xl/worksheets/sheetN.xml): every sheet, numbers, text (shared, inline), booleans and formulas. A formula keeps
//     the value the file saved with it; ours (below) are computed again
//   - reads and writes .csv (commas, quotes; UTF-8)
//   - no limit on a file's size (2026-12-09; it was 2 MB, each member read whole): a worksheet, the shared strings and
//     a .csv are read a piece at a time (CByteWindow), the shared strings only for the cells that use them; the
//     first KMaxRows rows and KMaxCols columns are kept, and iPartial says when the file had more
//   - writes an .xlsx of its own: one worksheet per sheet, text inline, formulas with their computed values
//   - formulas: numbers, cell references (A1, $A$1), + - * / and brackets, unary minus, and SUM, AVERAGE, MIN, MAX,
//     COUNT over ranges (A1:B5) and lists. Anything else shows the value saved in the file, or #ERR
//   - the grid: column letters and row numbers, the current cell highlighted, its address and contents above
//
// Included by fpword.cpp after its XML and ZIP helpers (FindTag, TagContent, AttrValue, DecodeEntitiesLC,
// Utf8ToUnicodeLC, UnicodeToXmlUtf8LC, CZipWriter, CByteWindow, HeapHasRoom): one translation unit, as the emitter links no static libraries.
#ifndef FPSHEET_H
#define FPSHEET_H

#include <e32math.h>

// a cell whose shared string is still to be read (CSheet::ReadSharedL)
_LIT(KPendingRaw, "\x01");

namespace FpSheet
	{
	const TInt KMaxRows = 999;
	const TInt KMaxCols = 52;		// A..AZ
	const TInt KMaxDepth = 32;		// formula references followed this deep (a cycle stops there: #ERR)

	// "A", "B" ... "Z", "AA" ...
	inline void ColumnName(TInt aCol, TDes& aOut)
		{
		aOut.Zero();
		if (aCol >= 26)
			aOut.Append(TChar('A' + aCol / 26 - 1));
		aOut.Append(TChar('A' + aCol % 26));
		}

	inline void CellName(TInt aRow, TInt aCol, TDes& aOut)
		{
		TBuf<4> c;
		ColumnName(aCol, c);
		aOut = c;
		aOut.AppendNum(aRow + 1);
		}

	// "B12" (or "$B$12") at aPos: its row and column, and the position after it; EFalse if there is none
	template <class TDesType>
	TBool ParseRef(const TDesType& aText, TInt& aPos, TInt& aRow, TInt& aCol)
		{
		TInt p = aPos;
		if (p < aText.Length() && aText[p] == '$') ++p;
		TInt col = -1, letters = 0;
		while (p < aText.Length() && letters < 2)
			{
			TUint c = aText[p];
			if (c >= 'a' && c <= 'z') c -= 32;
			if (c < 'A' || c > 'Z') break;
			col = (col + 1) * 26 + (c - 'A');
			++p; ++letters;
			}
		if (!letters) return EFalse;
		if (p < aText.Length() && aText[p] == '$') ++p;
		TInt row = 0, digits = 0;
		while (p < aText.Length() && aText[p] >= '0' && aText[p] <= '9' && digits < 6)
			{
			row = row * 10 + (aText[p] - '0');
			++p; ++digits;
			}
		if (!digits || row < 1) return EFalse;
		aRow = row - 1;
		aCol = col;
		aPos = p;
		return ETrue;
		}

	// a number as shown: integers without a point, the rest with up to 6 decimals, trailing zeros removed
	// (aPlaces: at most that many decimals, rounded; a column too narrow asks for fewer)
	inline void FormatNumber(TReal aValue, TDes& aOut, TInt aPlaces = 6)
		{
		aOut.Zero();
		if (aPlaces < 6)
			Math::Round(aValue, aValue, aPlaces);
		TReal intPart;
		Math::Int(intPart, aValue);
		if (intPart == aValue && aValue > -1e15 && aValue < 1e15)
			{
			aOut.AppendNum(TInt64(aValue));
			return;
			}
		TRealFormat f(20, aPlaces);
		f.iType = KRealFormatFixed;
		f.iTriLen = 0;
		f.iPoint = '.';
		if (aOut.Num(aValue, f) < 0)
			{
			aOut = _L("#NUM");
			return;
			}
		while (aOut.Length() > 1 && aOut[aOut.Length() - 1] == '0')
			aOut.SetLength(aOut.Length() - 1);
		if (aOut.Length() && aOut[aOut.Length() - 1] == '.')
			aOut.SetLength(aOut.Length() - 1);
		}

	inline TBool ParseNumber(const TDesC& aText, TReal& aValue)
		{
		TPtrC t(aText);
		while (t.Length() && t[0] == ' ') t.Set(t.Mid(1));
		while (t.Length() && t[t.Length() - 1] == ' ') t.Set(t.Left(t.Length() - 1));
		if (!t.Length()) return EFalse;
		TLex lex(t);
		if (lex.Val(aValue, TChar('.')) != KErrNone) return EFalse;
		return lex.Eos();
		}
	}

// one cell: what was typed (a number, text, or "=formula"), and for a formula the value the file saved with it
class CSheetCell : public CBase
	{
public:
	~CSheetCell() { delete iRaw; delete iSaved; }
	TInt iRow;
	TInt iCol;
	HBufC* iRaw;
	HBufC* iSaved;
	};

// the cells are kept in (row, column) order (2026-12-09): Find is a binary search, as a sheet may have 999 x 52 cells,
// and a file's cells, which come in that order, are each appended
class CSheetPage : public CBase
	{
public:
	CSheetPage() : iCells(512) {}
	~CSheetPage() { iCells.ResetAndDestroy(); delete iName; }
	// where (aRow, aCol) is, or would go
	TInt IndexOf(TInt aRow, TInt aCol, TBool& aFound) const
		{
		TInt lo = 0, hi = iCells.Count();
		while (lo < hi)
			{
			const TInt mid = (lo + hi) / 2;
			const CSheetCell* c = iCells[mid];
			if (c->iRow < aRow || (c->iRow == aRow && c->iCol < aCol)) lo = mid + 1;
			else hi = mid;
			}
		aFound = lo < iCells.Count() && iCells[lo]->iRow == aRow && iCells[lo]->iCol == aCol;
		return lo;
		}
	CSheetCell* Find(TInt aRow, TInt aCol) const
		{
		TBool found;
		const TInt i = IndexOf(aRow, aCol, found);
		return found ? iCells[i] : NULL;
		}
	// the cell, or NULL when aRaw is empty (the cell removed)
	CSheetCell* SetL(TInt aRow, TInt aCol, const TDesC& aRaw, const TDesC* aSaved = NULL)
		{
		TBool found;
		const TInt i = IndexOf(aRow, aCol, found);
		if (!aRaw.Length())
			{
			if (found) { delete iCells[i]; iCells.Remove(i); }
			return NULL;
			}
		CSheetCell* c = found ? iCells[i] : NULL;
		if (!c)
			{
			c = new (ELeave) CSheetCell;
			CleanupStack::PushL(c);
			c->iRow = aRow;
			c->iCol = aCol;
			iCells.InsertL(c, i);
			CleanupStack::Pop(c);
			}
		HBufC* raw = aRaw.AllocL();
		delete c->iRaw;
		c->iRaw = raw;
		delete c->iSaved;
		c->iSaved = aSaved ? aSaved->AllocL() : NULL;
		return c;
		}
	TInt Rows() const
		{
		return iCells.Count() ? iCells[iCells.Count() - 1]->iRow + 1 : 0;
		}
	TInt Cols() const
		{
		TInt n = 0;
		for (TInt i = 0; i < iCells.Count(); ++i) n = Max(n, iCells[i]->iCol + 1);
		return n;
		}
	HBufC* iName;
	RPointerArray<CSheetCell> iCells;
	};

class CSheet : public CBase
	{
public:
	static CSheet* NewL()
		{
		CSheet* self = new (ELeave) CSheet;
		CleanupStack::PushL(self);
		self->AddPageL(_L("Sheet1"));
		CleanupStack::Pop(self);
		return self;
		}
	~CSheet() { iPages.ResetAndDestroy(); }

	CSheetPage& Page() const { return *iPages[iPage]; }
	TInt PageCount() const { return iPages.Count(); }
	TInt PageIndex() const { return iPage; }
	void NextPage() { iPage = (iPage + 1) % iPages.Count(); iRow = iCol = iTopRow = iLeftCol = 0; }

	void AddPageL(const TDesC& aName)
		{
		CSheetPage* p = new (ELeave) CSheetPage;
		CleanupStack::PushL(p);
		p->iName = aName.AllocL();
		iPages.AppendL(p);
		CleanupStack::Pop(p);
		}

	// ---- values ----
	// what a cell shows: its number, its text, or its formula's result
	void ShownL(const CSheetPage& aPage, TInt aRow, TInt aCol, TDes& aOut) const
		{
		aOut.Zero();
		const CSheetCell* c = aPage.Find(aRow, aCol);
		if (!c) return;
		if (c->iRaw->Length() && (*c->iRaw)[0] == '=')
			{
			TReal v = 0;
			if (EvalCell(aPage, aRow, aCol, v, 0) == KErrNone)
				FpSheet::FormatNumber(v, aOut);
			else if (c->iSaved)
				aOut = c->iSaved->Left(aOut.MaxLength());
			else
				aOut = _L("#ERR");
			return;
			}
		aOut = c->iRaw->Left(aOut.MaxLength());
		}

	// a cell's number: a number, a formula's result, or 0 for an empty cell; text is an error in a sum
	TInt EvalCell(const CSheetPage& aPage, TInt aRow, TInt aCol, TReal& aValue, TInt aDepth) const
		{
		if (aDepth > FpSheet::KMaxDepth) return KErrOverflow;
		const CSheetCell* c = aPage.Find(aRow, aCol);
		aValue = 0;
		if (!c) return KErrNone;
		const TDesC& raw = *c->iRaw;
		if (raw.Length() && raw[0] == '=')
			{
			TInt pos = 1;
			TInt err = Expr(aPage, raw, pos, aValue, aDepth + 1);
			if (err == KErrNone)
				{
				SkipSpaces(raw, pos);
				if (pos != raw.Length()) err = KErrCorrupt;
				}
			if (err != KErrNone && c->iSaved && FpSheet::ParseNumber(*c->iSaved, aValue))
				return KErrNone;	// a function we do not know: the value the file saved
			return err;
			}
		if (FpSheet::ParseNumber(raw, aValue)) return KErrNone;
		if (raw.CompareF(_L("TRUE")) == 0) { aValue = 1; return KErrNone; }
		if (raw.CompareF(_L("FALSE")) == 0) { aValue = 0; return KErrNone; }
		return KErrNotSupported;
		}

	// ---- .csv ----
	// a piece at a time (2026-12-09, no limit on the file's size): a field's bytes (UTF-8) gathered, the first KMaxRows
	// rows and KMaxCols columns kept (iPartial when the file has more)
	void ReadCsvL(RFile& aFile)
		{
		TInt size = 0;
		User::LeaveIfError(aFile.Size(size));
		CByteWindow* win = CByteWindow::NewLC(NULL, &aFile, size);
		CSheetPage& page = Page();
		TInt row = 0, col = 0;
		TBuf8<768> field;
		TBool quoted = EFalse, quoteSeen = EFalse, lastCr = EFalse, done = EFalse;
		while (!done)
			{
			win->MoreL();
			TPtrC8 d = win->Data();
			if (!d.Length()) break;
			TInt i = 0;
			for (; i < d.Length() && !done; ++i)
				{
				const TUint8 ch = d[i];
				if (quoted)
					{
					if (!quoteSeen)
						{
						if (ch == '"') quoteSeen = ETrue;
						else if (field.Length() < field.MaxLength()) field.Append(ch);
						continue;
						}
					// after a quote: a doubled one is a quote, anything else ends the quoted text
					quoteSeen = EFalse;
					if (ch == '"')
						{
						if (field.Length() < field.MaxLength()) field.Append(ch);
						continue;
						}
					quoted = EFalse;
					}
				if (ch == '\n' && lastCr) { lastCr = EFalse; continue; }
				lastCr = ch == '\r';
				if (ch == '"') { quoted = ETrue; continue; }
				if (ch == ',' || ch == ';' || ch == '\n' || ch == '\r')
					{
					CsvFieldL(page, row, col, field);
					if (ch == ',' || ch == ';') ++col;
					else
						{
						++row;
						col = 0;
						done = row >= FpSheet::KMaxRows;
						}
					continue;
					}
				if (field.Length() < field.MaxLength()) field.Append(ch);
				}
			if (done)
				{
				// more rows than the sheet has: anything after the line ends is left out
				for (; i < d.Length() && !iPartial; ++i)
					if (d[i] != '\r' && d[i] != '\n') iPartial = ETrue;
				if (!win->Eof()) iPartial = ETrue;
				break;
				}
			win->Consume(d.Length());
			if (!HeapHasRoom())
				{
				iPartial = ETrue;
				break;
				}
			}
		if (!done) CsvFieldL(page, row, col, field);	// the last field, with no line end after it
		CleanupStack::PopAndDestroy(win);
		}

	void CsvFieldL(CSheetPage& aPage, TInt aRow, TInt aCol, TDes8& aField)
		{
		if (aField.Length() && aRow < FpSheet::KMaxRows)
			{
			if (aCol < FpSheet::KMaxCols)
				{
				TBuf<256> u;
				if (CnvUtfConverter::ConvertToUnicodeFromUtf8(u, aField) < 0 || !u.Length())
					u.Copy(aField.Left(u.MaxLength()));
				aPage.SetL(aRow, aCol, u);
				}
			else
				iPartial = ETrue;
			}
		aField.Zero();
		}

	HBufC8* CsvLC() const
		{
		const CSheetPage& page = Page();
		CBufFlat* buf = CBufFlat::NewL(1024);
		CleanupStack::PushL(buf);
		const TInt rows = page.Rows(), cols = page.Cols();
		TBuf<256> shown;
		for (TInt r = 0; r < rows; ++r)
			{
			for (TInt c = 0; c < cols; ++c)
				{
				if (c) buf->InsertL(buf->Size(), _L8(","));
				const CSheetCell* cell = page.Find(r, c);
				if (!cell) continue;
				// a formula's result in a .csv (the format has no formulas)
				ShownL(page, r, c, shown);
				HBufC8* utf8 = CnvUtfConverter::ConvertFromUnicodeToUtf8L(shown);
				CleanupStack::PushL(utf8);
				const TBool quote = utf8->Locate(',') >= 0 || utf8->Locate('"') >= 0 || utf8->Locate(';') >= 0;
				if (quote) buf->InsertL(buf->Size(), _L8("\""));
				for (TInt i = 0; i < utf8->Length(); ++i)
					{
					TBuf8<2> ch;
					ch.Append((*utf8)[i]);
					if ((*utf8)[i] == '"') ch.Append('"');
					buf->InsertL(buf->Size(), ch);
					}
				if (quote) buf->InsertL(buf->Size(), _L8("\""));
				CleanupStack::PopAndDestroy(utf8);
				}
			buf->InsertL(buf->Size(), _L8("\r\n"));
			}
		HBufC8* out = buf->Ptr(0).AllocL();
		CleanupStack::PopAndDestroy(buf);
		CleanupStack::PushL(out);
		return out;
		}

	// ---- .xlsx ----
	// aMember: the whole of one member of the package, or NULL when it is not there. Only for the small ones (the
	// workbook and its relationships: a list of the sheets): the worksheets and the shared strings go through
	// CMemberReader, a piece at a time
	static HBufC8* ReadMemberLC(CZipFile& aZip, const TDesC& aName)
		{
		CZipFileMember* member = aZip.CaseInsensitiveMemberL(aName);
		if (!member) { CleanupStack::PushL((HBufC8*)NULL); return NULL; }
		CleanupStack::PushL(member);
		RZipFileMemberReaderStream* stream = NULL;
		User::LeaveIfError(aZip.GetInputStreamL(member, stream));
		CleanupStack::PushL(stream);
		const TInt size = member->UncompressedSize();
		if (size > KMaxWindow) User::Leave(KErrTooBig);		// not a list of sheets
		HBufC8* data = HBufC8::NewL(size);
		TPtr8 p = data->Des();
		User::LeaveIfError(stream->Read(p, size));
		CleanupStack::PopAndDestroy(2, member);
		CleanupStack::PushL(data);
		return data;
		}

	// the text of an element (all its <t> runs, entities decoded): a shared string or an inline one
	static HBufC* RunsTextLC(const TDesC8& aXml, TInt aFrom, TInt aTo)
		{
		CBufFlat* acc = CBufFlat::NewL(64);
		CleanupStack::PushL(acc);
		TInt at = aFrom;
		for (;;)
			{
			at = FindTag(aXml, _L8("<t"), at);
			if (at < 0 || at >= aTo) break;
			// <t> or <t xml:space="preserve">, not <tc ...>
			const TUint8 next = at + 2 < aXml.Length() ? aXml[at + 2] : 0;
			if (next != '>' && next != ' ') { at += 2; continue; }
			TPtrC8 content = TagContent(aXml, at);
			acc->InsertL(acc->Size(), content);
			at += 2;
			}
		HBufC8* decoded = DecodeEntitiesLC(acc->Ptr(0));
		HBufC* text = Utf8ToUnicodeLC(*decoded);
		CleanupStack::Pop(text);
		CleanupStack::PopAndDestroy(2, acc);
		CleanupStack::PushL(text);
		return text;
		}

	// a shared string a cell waits for: the strings are read after the sheets, and only those the cells use are kept
	struct TPendingString
		{
		TInt iIndex;
		CSheetCell* iCell;
		};
	static TInt CompareIndex(const TPendingString& aA, const TPendingString& aB) { return aA.iIndex - aB.iIndex; }

	// one member of the package read through a window (CByteWindow): NULL (pushed) when the package has no such member
	class CMemberReader : public CBase
		{
	public:
		static CMemberReader* NewLC(CZipFile& aZip, const TDesC& aName)
			{
			CMemberReader* self = new (ELeave) CMemberReader;
			CleanupStack::PushL(self);
			self->iMember = aZip.CaseInsensitiveMemberL(aName);
			if (!self->iMember)
				{
				CleanupStack::PopAndDestroy(self);
				CleanupStack::PushL((CMemberReader*)NULL);
				return NULL;
				}
			User::LeaveIfError(aZip.GetInputStreamL(self->iMember, self->iStream));
			self->iWin = CByteWindow::NewLC(self->iStream, NULL, self->iMember->UncompressedSize());
			CleanupStack::Pop(self->iWin);
			return self;
			}
		~CMemberReader() { delete iWin; delete iStream; delete iMember; }
		CByteWindow& Win() { return *iWin; }
	private:
		CZipFileMember* iMember;
		RZipFileMemberReaderStream* iStream;
		CByteWindow* iWin;
		};

	// the next whole element aOpen ... aClose (or <aOpen .../>) in aWin, as aEl; EFalse at the end (aStopped: an element
	// larger than KMaxWindow, the rest left out)
	static TBool NextElementL(CByteWindow& aWin, const TDesC8& aOpen, const TDesC8& aClose, TPtrC8& aEl, TBool& aStopped)
		{
		for (;;)
			{
			TPtrC8 d = aWin.Data();
			const TInt at = FindTag(d, aOpen, 0);
			if (at < 0)
				{
				aWin.Consume(d.Length() - 16);
				if (!aWin.MoreL()) return EFalse;
				continue;
				}
			TInt headEnd = at;
			while (headEnd < d.Length() && d[headEnd] != '>') ++headEnd;
			TInt stop = KErrNotFound;
			if (headEnd < d.Length())
				{
				if (d[headEnd - 1] == '/')
					stop = headEnd + 1;
				else
					{
					const TInt end = FindTag(d, aClose, headEnd);
					if (end >= 0) stop = end + aClose.Length();
					}
				}
			if (stop < 0)
				{
				aWin.Consume(at);
				if (aWin.MoreL()) continue;
				aStopped = !aWin.Eof();
				return EFalse;
				}
			aEl.Set(d.Mid(at, stop - at));
			aWin.Consume(stop);		// the bytes stay in the window until the next MoreL
			return ETrue;
			}
		}

	void ReadXlsxL(RFs& aFs, const TDesC& aFile)
		{
		CZipFile* zip = CZipFile::NewL(aFs, aFile);
		CleanupStack::PushL(zip);
		RArray<TPendingString> pending(1024);
		CleanupClosePushL(pending);
		// the sheets, in the workbook's order, and their files through its relationships
		HBufC8* wb = ReadMemberLC(*zip, _L("xl/workbook.xml"));
		HBufC8* rels = ReadMemberLC(*zip, _L("xl/_rels/workbook.xml.rels"));
		iPages.ResetAndDestroy();
		TInt at = 0;
		TInt n = 0;
		TInt err = KErrNone;
		while (wb && err == KErrNone)
			{
			at = FindTag(*wb, _L8("<sheet "), at);
			if (at < 0) break;
			TInt end = at;
			while (end < wb->Length() && (*wb)[end] != '>') ++end;
			TPtrC8 name8 = AttrValue(*wb, _L8("name=\""), at, end);
			TPtrC8 rid = AttrValue(*wb, _L8("r:id=\""), at, end);
			TFileName member;
			if (rels && rid.Length())
				{
				// <Relationship Id="rId1" ... Target="worksheets/sheet1.xml"/>
				TBuf8<64> idAttr(_L8("Id=\""));
				idAttr.Append(rid.Left(40));
				idAttr.Append('"');
				TInt r = FindTag(*rels, idAttr, 0);
				if (r >= 0)
					{
					TInt rs = r;
					while (rs > 0 && (*rels)[rs] != '<') --rs;
					TInt re = r;
					while (re < rels->Length() && (*rels)[re] != '>') ++re;
					TPtrC8 target = AttrValue(*rels, _L8("Target=\""), rs, re);
					if (target.Length() && target[0] == '/')
						member.Copy(target.Mid(1).Left(member.MaxLength()));
					else
						{
						member = _L("xl/");
						TBuf<200> t;
						t.Copy(target.Left(t.MaxLength()));
						member.Append(t);
						}
					}
				}
			if (!member.Length())
				{
				member = _L("xl/worksheets/sheet");
				member.AppendNum(n + 1);
				member.Append(_L(".xml"));
				}
			HBufC8* nameDecoded = DecodeEntitiesLC(name8);
			HBufC* name = Utf8ToUnicodeLC(*nameDecoded);
			AddPageL(name->Length() ? *name : _L("Sheet"));
			CleanupStack::PopAndDestroy(2, nameDecoded);
			CMemberReader* sheet = CMemberReader::NewLC(*zip, member);
			if (sheet)
				TRAP(err, ReadWorksheetL(sheet->Win(), *iPages[iPages.Count() - 1], pending));
			CleanupStack::PopAndDestroy(sheet);
			at = end;
			++n;
			}
		CleanupStack::PopAndDestroy(2, wb);
		if (!iPages.Count())
			AddPageL(_L("Sheet1"));
		iPage = 0;
		iRow = iCol = iTopRow = iLeftCol = 0;
		// the shared strings the cells use; a cell whose string is not there (or not read) is taken away
		if (err == KErrNone && pending.Count())
			TRAP(err, ReadSharedL(*zip, pending));
		for (TInt p = 0; p < iPages.Count(); ++p)
			{
			RPointerArray<CSheetCell>& cells = iPages[p]->iCells;
			TInt w = 0;
			for (TInt i = 0; i < cells.Count(); ++i)
				{
				if (cells[i]->iRaw->Compare(KPendingRaw) == 0) delete cells[i];
				else cells[w++] = cells[i];
				}
			while (cells.Count() > w) cells.Remove(cells.Count() - 1);
			}
		CleanupStack::PopAndDestroy(2, zip);	// pending, zip
		if (err == KErrNoMemory && iPages[0]->iCells.Count())
			iPartial = ETrue;		// what was read is shown
		else
			User::LeaveIfError(err);
		}

	// the strings of xl/sharedStrings.xml the cells wait for (aPending), a <si> at a time
	void ReadSharedL(CZipFile& aZip, RArray<TPendingString>& aPending)
		{
		aPending.Sort(TLinearOrder<TPendingString>(CompareIndex));
		CMemberReader* sst = CMemberReader::NewLC(aZip, _L("xl/sharedStrings.xml"));
		TInt index = 0, k = 0;
		TPtrC8 el;
		TBool stopped = EFalse;
		while (sst && k < aPending.Count() && NextElementL(sst->Win(), _L8("<si"), _L8("</si>"), el, stopped))
			{
			while (k < aPending.Count() && aPending[k].iIndex < index) ++k;
			if (k < aPending.Count() && aPending[k].iIndex == index)
				{
				HBufC* s = RunsTextLC(el, 0, el.Length());
				if (s->Length())
					{
					for (; k < aPending.Count() && aPending[k].iIndex == index; ++k)
						{
						CSheetCell* c = aPending[k].iCell;
						HBufC* raw = s->Left(256).AllocL();
						delete c->iRaw;
						c->iRaw = raw;
						}
					}
				CleanupStack::PopAndDestroy(s);
				}
			++index;
			}
		if (stopped) iPartial = ETrue;
		CleanupStack::PopAndDestroy(sst);
		}

	// a worksheet, a cell (<c ...>...</c>) at a time; its rows come in order, so it stops at the first past KMaxRows
	void ReadWorksheetL(CByteWindow& aWin, CSheetPage& aPage, RArray<TPendingString>& aPending)
		{
		TPtrC8 el;
		TBool stopped = EFalse;
		TInt cells = 0;
		while (NextElementL(aWin, _L8("<c "), _L8("</c>"), el, stopped))
			{
			if (!ReadCellL(el, aPage, aPending))
				{
				iPartial = ETrue;	// rows past KMaxRows
				break;
				}
			if (++cells % 1024 == 0 && !HeapHasRoom())
				{
				iPartial = ETrue;
				break;
				}
			}
		if (stopped) iPartial = ETrue;
		}

	// one cell, aXml is that only; EFalse when its row is past the sheet's last
	TBool ReadCellL(const TDesC8& aXml, CSheetPage& aPage, RArray<TPendingString>& aPending)
		{
		const TInt at = 0;
		TInt headEnd = at;
		while (headEnd < aXml.Length() && aXml[headEnd] != '>') ++headEnd;
		const TBool empty = headEnd > 0 && headEnd < aXml.Length() && aXml[headEnd - 1] == '/';
		TInt end = empty ? headEnd : FindTag(aXml, _L8("</c>"), at);
		if (end < 0) end = aXml.Length();
		TPtrC8 ref = AttrValue(aXml, _L8("r=\""), at, headEnd);
		TPtrC8 type = AttrValue(aXml, _L8("t=\""), at, headEnd);
		TBuf<16> ref16;
		ref16.Copy(ref.Left(ref16.MaxLength()));
		TInt pos = 0, row = 0, col = 0;
		if (!FpSheet::ParseRef(ref16, pos, row, col))
			return ETrue;
		if (row >= FpSheet::KMaxRows)
			return EFalse;
		if (col >= FpSheet::KMaxCols)
			{
			if (!empty) iPartial = ETrue;
			return ETrue;
			}
		if (empty)
			return ETrue;
		TBuf<256> value;
		TInt v = FindTag(aXml, _L8("<v>"), at);
		if (v < 0 || v > end) v = FindTag(aXml, _L8("<v "), at);
		if (v >= 0 && v < end)
			{
			HBufC8* d = DecodeEntitiesLC(TagContent(aXml, v));
			HBufC* u = Utf8ToUnicodeLC(*d);
			value = u->Left(value.MaxLength());
			CleanupStack::PopAndDestroy(2, d);
			}
		if (type.Compare(_L8("s")) == 0)
			{
			TInt index = 0;
			TLex lex(value);
			if (lex.Val(index) == KErrNone && index >= 0)
				{
				// the string itself after the sheets (ReadSharedL)
				TPendingString p;
				p.iIndex = index;
				p.iCell = aPage.SetL(row, col, KPendingRaw);
				aPending.AppendL(p);
				}
			return ETrue;
			}
		else if (type.Compare(_L8("inlineStr")) == 0)
			{
			HBufC* s = RunsTextLC(aXml, at, end);
			value = s->Left(value.MaxLength());
			CleanupStack::PopAndDestroy(s);
			}
		else if (type.Compare(_L8("b")) == 0)
			value = value.Compare(_L("1")) == 0 ? _L("TRUE") : _L("FALSE");
		TInt f = FindTag(aXml, _L8("<f"), at);
		if (f >= 0 && f < end && f + 2 < aXml.Length() && (aXml[f + 2] == '>' || aXml[f + 2] == ' '))
			{
			HBufC8* d = DecodeEntitiesLC(TagContent(aXml, f));
			HBufC* u = Utf8ToUnicodeLC(*d);
			TBuf<256> formula(_L("="));
			formula.Append(u->Left(formula.MaxLength() - 1));
			CleanupStack::PopAndDestroy(2, d);
			if (formula.Length() > 1)
				aPage.SetL(row, col, formula, &value);
			else
				aPage.SetL(row, col, value);
			}
		else
			aPage.SetL(row, col, value);
		return ETrue;
		}

	void WriteXlsxL(RFs& aFs, const TDesC& aFile) const
		{
		CZipWriter* zw = CZipWriter::NewLC(aFs, aFile);
		// the content types: one override per worksheet
		CBufFlat* buf = CBufFlat::NewL(1024);
		CleanupStack::PushL(buf);
		buf->InsertL(0, _L8("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n"
			"<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
			"<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
			"<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
			"<Override PartName=\"/xl/workbook.xml\" "
			"ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"));
		TBuf8<200> line;
		for (TInt i = 0; i < iPages.Count(); ++i)
			{
			line.Format(_L8("<Override PartName=\"/xl/worksheets/sheet%d.xml\" "
				"ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>"), i + 1);
			buf->InsertL(buf->Size(), line);
			}
		buf->InsertL(buf->Size(), _L8("</Types>"));
		zw->AddEntryL(_L8("[Content_Types].xml"), buf->Ptr(0));
		zw->AddEntryL(_L8("_rels/.rels"), _L8("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n"
			"<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
			"<Relationship Id=\"rId1\" "
			"Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" "
			"Target=\"xl/workbook.xml\"/></Relationships>"));
		// the workbook and its relationships
		buf->Reset();
		buf->InsertL(0, _L8("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n"
			"<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
			"xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\"><sheets>"));
		for (TInt i = 0; i < iPages.Count(); ++i)
			{
			HBufC8* name = UnicodeToXmlUtf8LC(*iPages[i]->iName);
			buf->InsertL(buf->Size(), _L8("<sheet name=\""));
			buf->InsertL(buf->Size(), *name);
			line.Format(_L8("\" sheetId=\"%d\" r:id=\"rId%d\"/>"), i + 1, i + 1);
			buf->InsertL(buf->Size(), line);
			CleanupStack::PopAndDestroy(name);
			}
		buf->InsertL(buf->Size(), _L8("</sheets></workbook>"));
		zw->AddEntryL(_L8("xl/workbook.xml"), buf->Ptr(0));
		buf->Reset();
		buf->InsertL(0, _L8("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n"
			"<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"));
		for (TInt i = 0; i < iPages.Count(); ++i)
			{
			line.Format(_L8("<Relationship Id=\"rId%d\" "
				"Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" "
				"Target=\"worksheets/sheet%d.xml\"/>"), i + 1, i + 1);
			buf->InsertL(buf->Size(), line);
			}
		buf->InsertL(buf->Size(), _L8("</Relationships>"));
		zw->AddEntryL(_L8("xl/_rels/workbook.xml.rels"), buf->Ptr(0));
		// each worksheet: rows in order, cells in order
		for (TInt i = 0; i < iPages.Count(); ++i)
			{
			buf->Reset();
			WorksheetXmlL(*iPages[i], *buf);
			TBuf8<40> member;
			member.Format(_L8("xl/worksheets/sheet%d.xml"), i + 1);
			zw->AddEntryL(member, buf->Ptr(0));
			}
		zw->FinaliseL();
		CleanupStack::PopAndDestroy(2, zw);
		}

	void WorksheetXmlL(const CSheetPage& aPage, CBufFlat& aBuf) const
		{
		aBuf.InsertL(0, _L8("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n"
			"<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\"><sheetData>"));
		const TInt rows = aPage.Rows(), cols = aPage.Cols();
		TBuf8<64> tag;
		TBuf<16> ref;
		TBuf<256> shown;
		for (TInt r = 0; r < rows; ++r)
			{
			TBool rowOpen = EFalse;
			for (TInt c = 0; c < cols; ++c)
				{
				const CSheetCell* cell = aPage.Find(r, c);
				if (!cell) continue;
				if (!rowOpen)
					{
					tag.Format(_L8("<row r=\"%d\">"), r + 1);
					aBuf.InsertL(aBuf.Size(), tag);
					rowOpen = ETrue;
					}
				FpSheet::CellName(r, c, ref);
				TBuf8<16> ref8;
				ref8.Copy(ref);
				const TDesC& raw = *cell->iRaw;
				TReal number = 0;
				if (raw.Length() > 1 && raw[0] == '=')
					{
					HBufC8* f = UnicodeToXmlUtf8LC(raw.Mid(1));
					ShownL(aPage, r, c, shown);
					HBufC8* v = UnicodeToXmlUtf8LC(shown);
					TReal dummy;
					const TBool numeric = FpSheet::ParseNumber(shown, dummy);
					aBuf.InsertL(aBuf.Size(), _L8("<c r=\""));
					aBuf.InsertL(aBuf.Size(), ref8);
					aBuf.InsertL(aBuf.Size(), numeric ? _L8("\"><f>") : _L8("\" t=\"str\"><f>"));
					aBuf.InsertL(aBuf.Size(), *f);
					aBuf.InsertL(aBuf.Size(), _L8("</f><v>"));
					aBuf.InsertL(aBuf.Size(), *v);
					aBuf.InsertL(aBuf.Size(), _L8("</v></c>"));
					CleanupStack::PopAndDestroy(2, f);
					}
				else if (FpSheet::ParseNumber(raw, number))
					{
					TBuf8<40> num;
					num.Copy(raw.Left(num.MaxLength()));
					aBuf.InsertL(aBuf.Size(), _L8("<c r=\""));
					aBuf.InsertL(aBuf.Size(), ref8);
					aBuf.InsertL(aBuf.Size(), _L8("\"><v>"));
					aBuf.InsertL(aBuf.Size(), num);
					aBuf.InsertL(aBuf.Size(), _L8("</v></c>"));
					}
				else
					{
					HBufC8* s = UnicodeToXmlUtf8LC(raw);
					aBuf.InsertL(aBuf.Size(), _L8("<c r=\""));
					aBuf.InsertL(aBuf.Size(), ref8);
					aBuf.InsertL(aBuf.Size(), _L8("\" t=\"inlineStr\"><is><t xml:space=\"preserve\">"));
					aBuf.InsertL(aBuf.Size(), *s);
					aBuf.InsertL(aBuf.Size(), _L8("</t></is></c>"));
					CleanupStack::PopAndDestroy(s);
					}
				}
			if (rowOpen)
				aBuf.InsertL(aBuf.Size(), _L8("</row>"));
			}
		aBuf.InsertL(aBuf.Size(), _L8("</sheetData></worksheet>"));
		}

	// ---- the grid ----
	void MoveBy(TInt aRows, TInt aCols)
		{
		iRow = Max(0, Min(FpSheet::KMaxRows - 1, iRow + aRows));
		iCol = Max(0, Min(FpSheet::KMaxCols - 1, iCol + aCols));
		}

	// the current cell's address and what was typed in it ("B3: =SUM(B1:B2)")
	void CurrentLabel(TDes& aOut) const
		{
		FpSheet::CellName(iRow, iCol, aOut);
		const CSheetCell* c = Page().Find(iRow, iCol);
		aOut.Append(_L(": "));
		if (c) aOut.Append(c->iRaw->Left(aOut.MaxLength() - aOut.Length()));
		}

	// a column as wide as its widest cell (a number cut short would show another number: 1200.5 as "00.5")
	TInt ColumnWidth(const CSheetPage& aPage, const CFont& aFont, TInt aCol) const
		{
		const TInt KMinW = 40, KMaxW = 120;
		TInt w = KMinW;
		TBuf<256> shown;
		for (TInt i = 0; i < aPage.iCells.Count() && w < KMaxW; ++i)
			{
			if (aPage.iCells[i]->iCol != aCol) continue;
			ShownL(aPage, aPage.iCells[i]->iRow, aCol, shown);
			w = Max(w, aFont.TextWidthInPixels(shown) + 8);
			}
		return Min(w, KMaxW);
		}

	void Draw(CWindowGc& aGc, const CFont& aFont, const TRect& aBody, TInt aLine)
		{
		const CSheetPage& page = Page();
		const TInt rowH = aFont.HeightInPixels() + 6;
		const TInt headW = aFont.TextWidthInPixels(_L("999")) + 6;
		// the address and contents band, and the sheet's name when there are several
		const TRect labelBand(aBody.iTl, TSize(aBody.Width(), aLine));
		FpUi::Fill(aGc, labelBand, FpUi::SoftBand());
		TBuf<300> label;
		CurrentLabel(label);
		if (iPages.Count() > 1)
			{
			TBuf<40> sheetName;
			sheetName.Append('[');
			sheetName.Append(page.iName->Left(20));
			sheetName.Append(_L("] "));
			label.Insert(0, sheetName.Left(Min(sheetName.Length(), label.MaxLength() - label.Length())));
			}
		FpUi::Text(aGc, aFont, labelBand, label, FpUi::Leading(), FpUi::Strong());	// on the right in Hebrew
		const TRect grid(TPoint(aBody.iTl.iX, labelBand.iBr.iY), aBody.iBr);
		const TInt visibleRows = Max(1, grid.Height() / rowH - 1);
		// the columns: the current one on screen, as many after it as fit (the last one may be cut by the edge)
		if (iCol < iLeftCol) iLeftCol = iCol;
		for (;;)
			{
			TInt used = 0;
			for (TInt c = iLeftCol; c <= iCol; ++c) used += ColumnWidth(page, aFont, c);
			if (iLeftCol >= iCol || used <= grid.Width() - headW) break;
			++iLeftCol;
			}
		const TInt KMaxShown = 8;
		TInt colX[KMaxShown + 1];
		TInt colW[KMaxShown];
		TInt visibleCols = 0;
		colX[0] = grid.iTl.iX + headW;
		while (visibleCols < KMaxShown && colX[visibleCols] < grid.iBr.iX && iLeftCol + visibleCols < FpSheet::KMaxCols)
			{
			colW[visibleCols] = ColumnWidth(page, aFont, iLeftCol + visibleCols);
			colX[visibleCols + 1] = colX[visibleCols] + colW[visibleCols];
			++visibleCols;
			}
		if (iRow < iTopRow) iTopRow = iRow;
		else if (iRow >= iTopRow + visibleRows) iTopRow = iRow - visibleRows + 1;
		FpUi::Fill(aGc, grid, FpUi::Background());
		// the column letters
		TBuf<4> name;
		const TRect head(grid.iTl, TSize(grid.Width(), rowH));
		FpUi::Fill(aGc, head, FpUi::Stripe());
		for (TInt c = 0; c < visibleCols; ++c)
			{
			FpSheet::ColumnName(iLeftCol + c, name);
			const TRect r(TPoint(colX[c], grid.iTl.iY), TSize(colW[c], rowH));
			FpUi::Text(aGc, aFont, r, name, 0, iLeftCol + c == iCol ? FpUi::Accent() : FpUi::Dim());
			}
		TBuf<256> shown;
		for (TInt rr = 0; rr < visibleRows; ++rr)
			{
			const TInt row = iTopRow + rr;
			const TInt y = grid.iTl.iY + (rr + 1) * rowH;
			TBuf<8> num;
			num.AppendNum(row + 1);
			const TRect numRect(TPoint(grid.iTl.iX, y), TSize(headW, rowH));
			FpUi::Fill(aGc, numRect, FpUi::Stripe());
			FpUi::Text(aGc, aFont, numRect, num, 0, row == iRow ? FpUi::Accent() : FpUi::Dim());
			for (TInt c = 0; c < visibleCols; ++c)
				{
				const TInt col = iLeftCol + c;
				const TRect cellRect(TPoint(colX[c], y), TSize(colW[c], rowH));
				if (row == iRow && col == iCol)
					FpUi::Highlight(aGc, cellRect);
				ShownL(page, row, col, shown);
				if (shown.Length())
					{
					TReal value;
					const TBool numeric = FpSheet::ParseNumber(shown, value);
					// a number too wide for its column: fewer decimals first, as Excel (the phone, 2026-12-07: an
					// average, 1299.233333, was all "###"); "###" only when its whole part does not fit
					for (TInt places = 5; numeric && places >= 0 &&
							aFont.TextWidthInPixels(shown) > colW[c] - 6; --places)
						FpSheet::FormatNumber(value, shown, places);
					TPtrC fit(shown);
					if (numeric && aFont.TextWidthInPixels(fit) > colW[c] - 6)
						fit.Set(_L("###"));		// as Excel: never a part of a number
					while (fit.Length() > 1 && aFont.TextWidthInPixels(fit) > colW[c] - 6)
						fit.Set(fit.Left(fit.Length() - 1));
					// a number on the right (as Excel), text on its own side: Hebrew on the right
					FpUi::Text(aGc, aFont, cellRect, fit, numeric || FpUi::HasRtl(fit) ? 1 : -1,
						row == iRow && col == iCol ? FpUi::SelectedText() : FpUi::Text());
					}
				}
			}
		// the grid lines
		aGc.SetPenStyle(CGraphicsContext::ESolidPen);
		aGc.SetPenColor(FpUi::Stripe());
		for (TInt c = 0; c <= visibleCols; ++c)
			{
			const TInt x = colX[c];
			aGc.DrawLine(TPoint(x, grid.iTl.iY), TPoint(x, grid.iBr.iY));
			}
		for (TInt rr = 1; rr <= visibleRows + 1; ++rr)
			{
			const TInt y = grid.iTl.iY + rr * rowH;
			aGc.DrawLine(TPoint(grid.iTl.iX, y), TPoint(grid.iBr.iX, y));
			}
		}

	TInt iRow;
	TInt iCol;
	TInt iTopRow;
	TInt iLeftCol;

private:
	// ---- formulas: expr = term {(+|-) term}; term = factor {(*|/) factor}; factor = number | ref | func | (expr)
	static void SkipSpaces(const TDesC& aText, TInt& aPos)
		{
		while (aPos < aText.Length() && aText[aPos] == ' ') ++aPos;
		}

	TInt Expr(const CSheetPage& aPage, const TDesC& aText, TInt& aPos, TReal& aValue, TInt aDepth) const
		{
		TInt err = Term(aPage, aText, aPos, aValue, aDepth);
		while (err == KErrNone)
			{
			SkipSpaces(aText, aPos);
			if (aPos >= aText.Length() || (aText[aPos] != '+' && aText[aPos] != '-')) break;
			const TUint op = aText[aPos++];
			TReal rhs = 0;
			err = Term(aPage, aText, aPos, rhs, aDepth);
			aValue = op == '+' ? aValue + rhs : aValue - rhs;
			}
		return err;
		}

	TInt Term(const CSheetPage& aPage, const TDesC& aText, TInt& aPos, TReal& aValue, TInt aDepth) const
		{
		TInt err = Factor(aPage, aText, aPos, aValue, aDepth);
		while (err == KErrNone)
			{
			SkipSpaces(aText, aPos);
			if (aPos >= aText.Length() || (aText[aPos] != '*' && aText[aPos] != '/')) break;
			const TUint op = aText[aPos++];
			TReal rhs = 0;
			err = Factor(aPage, aText, aPos, rhs, aDepth);
			if (err == KErrNone)
				{
				if (op == '*') aValue *= rhs;
				else if (rhs == 0) err = KErrDivideByZero;
				else aValue /= rhs;
				}
			}
		return err;
		}

	TInt Factor(const CSheetPage& aPage, const TDesC& aText, TInt& aPos, TReal& aValue, TInt aDepth) const
		{
		SkipSpaces(aText, aPos);
		if (aPos >= aText.Length()) return KErrCorrupt;
		const TUint ch = aText[aPos];
		if (ch == '-' || ch == '+')
			{
			++aPos;
			TInt err = Factor(aPage, aText, aPos, aValue, aDepth);
			if (ch == '-') aValue = -aValue;
			return err;
			}
		if (ch == '(')
			{
			++aPos;
			TInt err = Expr(aPage, aText, aPos, aValue, aDepth);
			SkipSpaces(aText, aPos);
			if (err == KErrNone && (aPos >= aText.Length() || aText[aPos++] != ')')) err = KErrCorrupt;
			return err;
			}
		if ((ch >= '0' && ch <= '9') || ch == '.')
			{
			TInt end = aPos;
			while (end < aText.Length() && ((aText[end] >= '0' && aText[end] <= '9') || aText[end] == '.'
					|| aText[end] == 'E' || aText[end] == 'e'))
				++end;
			TLex lex(aText.Mid(aPos, end - aPos));
			if (lex.Val(aValue, TChar('.')) != KErrNone) return KErrCorrupt;
			aPos = end;
			return KErrNone;
			}
		// a function: NAME(args)
		TInt nameEnd = aPos;
		while (nameEnd < aText.Length() && ((aText[nameEnd] >= 'A' && aText[nameEnd] <= 'Z')
				|| (aText[nameEnd] >= 'a' && aText[nameEnd] <= 'z')))
			++nameEnd;
		TInt afterName = nameEnd;
		SkipSpaces(aText, afterName);
		if (nameEnd > aPos && afterName < aText.Length() && aText[afterName] == '(')
			{
			TBuf<12> name;
			name.CopyUC(aText.Mid(aPos, Min(nameEnd - aPos, 12)));
			aPos = afterName + 1;
			return Function(aPage, name, aText, aPos, aValue, aDepth);
			}
		// a cell
		TInt row = 0, col = 0;
		if (FpSheet::ParseRef(aText, aPos, row, col))
			return EvalCell(aPage, row, col, aValue, aDepth);
		return KErrCorrupt;
		}

	// SUM, AVERAGE, MIN, MAX, COUNT over arguments that are ranges (A1:B3) or expressions
	TInt Function(const CSheetPage& aPage, const TDesC& aName, const TDesC& aText, TInt& aPos, TReal& aValue,
			TInt aDepth) const
		{
		enum { ESum, EAverage, EMin, EMax, ECount } kind;
		if (aName == _L("SUM")) kind = ESum;
		else if (aName == _L("AVERAGE")) kind = EAverage;
		else if (aName == _L("MIN")) kind = EMin;
		else if (aName == _L("MAX")) kind = EMax;
		else if (aName == _L("COUNT")) kind = ECount;
		else return KErrNotSupported;
		TReal sum = 0, best = 0;
		TInt count = 0;
		for (;;)
			{
			SkipSpaces(aText, aPos);
			if (aPos < aText.Length() && aText[aPos] == ')') { ++aPos; break; }
			// a range?
			TInt save = aPos, r1 = 0, c1 = 0, r2 = 0, c2 = 0;
			if (FpSheet::ParseRef(aText, aPos, r1, c1) && aPos < aText.Length() && aText[aPos] == ':')
				{
				++aPos;
				if (!FpSheet::ParseRef(aText, aPos, r2, c2)) return KErrCorrupt;
				for (TInt r = Min(r1, r2); r <= Max(r1, r2); ++r)
					for (TInt c = Min(c1, c2); c <= Max(c1, c2); ++c)
						{
						if (!aPage.Find(r, c)) continue;
						TReal v = 0;
						if (EvalCell(aPage, r, c, v, aDepth + 1) != KErrNone) continue;	// text in a range: skipped
						sum += v;
						if (!count || (kind == EMin && v < best) || (kind == EMax && v > best)) best = v;
						++count;
						}
				}
			else
				{
				aPos = save;
				TReal v = 0;
				TInt err = Expr(aPage, aText, aPos, v, aDepth);
				if (err != KErrNone) return err;
				sum += v;
				if (!count || (kind == EMin && v < best) || (kind == EMax && v > best)) best = v;
				++count;
				}
			SkipSpaces(aText, aPos);
			if (aPos < aText.Length() && (aText[aPos] == ',' || aText[aPos] == ';')) ++aPos;
			else if (aPos >= aText.Length()) return KErrCorrupt;
			}
		switch (kind)
			{
		case ESum: aValue = sum; break;
		case EAverage: if (!count) return KErrDivideByZero; aValue = sum / count; break;
		case EMin: case EMax: aValue = count ? best : 0; break;
		case ECount: aValue = count; break;
			}
		return KErrNone;
		}

	RPointerArray<CSheetPage> iPages;
	TInt iPage;
public:
	TBool iPartial;		// the file had more than was read (rows past KMaxRows, columns past KMaxCols, the heap)
	};

#endif
