// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fppdfdoc.h -- fppdf's PDF engine (2026-12-09): the file is read a piece at a time (RFile at an offset, a 16 KB cache),
// never whole, so a file of tens of MB opens on the phone's 64 MB. Inline, one header (the emitter links no static
// libraries).
//
// What it reads:
//   - the cross-reference: tables and cross-reference streams (PDF 1.5), the /Prev chain, hybrid files (/XRefStm);
//     a damaged one is rebuilt by scanning the file for "N G obj"
//   - objects in the file and in object streams (/Type /ObjStm)
//   - the page tree (/Kids), with inherited /Resources
//   - content streams (FlateDecode with PNG/TIFF predictors, or none): the text (Tj, TJ, ', "), placed by the text
//     and graphics matrices (Tm, Td, TD, T*, cm, q/Q, forms' /Matrix), and the images drawn with Do, also inside Form
//     XObjects
//   - fonts (fppdftext.h): ToUnicode maps, Type0 / Identity-H, encodings with /Differences, widths; a line's runs by
//     x, spaces by the gaps, and right-to-left text in logical order
//   - images: DCTDecode (JPEG, decoded by the caller with ICL), and FlateDecode or unfiltered samples in DeviceGray,
//     DeviceRGB, DeviceCMYK, ICCBased, CalRGB/CalGray, Indexed and Separation, 1/2/4/8/16 bits, decoded here a row
//     at a time straight into a bitmap of the screen's size
// Not read: encryption, JPX/JBIG2/CCITT images, CID fonts with neither ToUnicode nor a Unicode CMap.
#ifndef FPPDFDOC_H
#define FPPDFDOC_H

#include <e32base.h>
#include <f32file.h>
#include <fbs.h>
#include <e32math.h>

namespace FpPdf
{
inline TBool IsWs(TInt c)	{ return c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == '\f' || c == 0; }
inline TBool IsDelim(TInt c)
	{
	return c == '(' || c == ')' || c == '<' || c == '>' || c == '[' || c == ']' || c == '{' || c == '}' || c == '/'
		|| c == '%';
	}
inline TBool IsRegular(TInt c)	{ return c >= 0 && !IsWs(c) && !IsDelim(c); }
inline TBool IsDigit(TInt c)	{ return c >= '0' && c <= '9'; }

// ============ the file, through a cache ============
class CPdfFile : public CBase
	{
public:
	static CPdfFile* NewL(RFs& aFs, const TDesC& aName)
		{
		CPdfFile* self = new (ELeave) CPdfFile;
		CleanupStack::PushL(self);
		User::LeaveIfError(self->iFile.Open(aFs, aName, EFileRead | EFileShareReadersOrWriters));
		self->iOpen = ETrue;
		User::LeaveIfError(self->iFile.Size(self->iSize));
		self->iBuf = static_cast<TUint8*>(User::AllocL(KCache));
		CleanupStack::Pop(self);
		return self;
		}
	~CPdfFile()
		{
		if (iOpen)
			iFile.Close();
		User::Free(iBuf);
		}
	TInt Size() const	{ return iSize; }
	// the byte at aPos, -1 past the end
	inline TInt At(TInt aPos)
		{
		if ((TUint)(aPos - iStart) < (TUint)iLen)
			return iBuf[aPos - iStart];
		return Fill(aPos);
		}
	// aLen bytes at aPos (fewer at the end of the file), in a new buffer
	HBufC8* ReadL(TInt aPos, TInt aLen)
		{
		if (aPos < 0) aPos = 0;
		if (aPos > iSize) aPos = iSize;
		aLen = Max(0, Min(aLen, iSize - aPos));
		HBufC8* buf = HBufC8::NewL(Max(aLen, 1));
		TPtr8 p = buf->Des();
		if (aPos >= iStart && aPos + aLen <= iStart + iLen)
			p.Copy(iBuf + aPos - iStart, aLen);
		else if (aLen > 0)
			{
			const TInt err = iFile.Read(aPos, p, aLen);
			if (err != KErrNone)
				{
				delete buf;
				User::Leave(err);
				}
			}
		return buf;
		}
	// straight from the file, past the cache (a JPEG's data)
	TInt Read(TInt aPos, TDes8& aDes, TInt aLen)	{ return iFile.Read(aPos, aDes, aLen); }
private:
	TInt Fill(TInt aPos)
		{
		if (aPos < 0 || aPos >= iSize)
			return -1;
		TInt start = aPos - KBack;
		if (start < 0) start = 0;
		TPtr8 p(iBuf, 0, KCache);
		iLen = 0;
		if (iFile.Read(start, p, Min(KCache, iSize - start)) != KErrNone)
			return -1;
		iStart = start;
		iLen = p.Length();
		if (aPos - iStart >= iLen)
			return -1;
		return iBuf[aPos - iStart];
		}
	enum { KCache = 16384, KBack = 512 };
	RFile iFile;
	TBool iOpen;
	TInt iSize;
	TUint8* iBuf;
	TInt iStart;
	TInt iLen;
	};

// ============ the syntax, on bytes in memory ============
inline TInt SkipWs(const TDesC8& d, TInt p)
	{
	const TInt n = d.Length();
	while (p < n)
		{
		const TInt c = d[p];
		if (IsWs(c))
			++p;
		else if (c == '%')
			{
			while (p < n && d[p] != '\n' && d[p] != '\r')
				++p;
			}
		else
			break;
		}
	return p;
	}

// the end of the value at p (a dictionary, array, string, name, number, keyword or "N G R"); -1 when the data ends
// inside it and aFinal is not set (more of the file is needed)
inline TInt SkipValue(const TDesC8& d, TInt p, TBool aFinal)
	{
	const TInt n = d.Length();
	if (p >= n)
		return aFinal ? n : -1;
	TInt c = d[p];
	if (c == '(')
		{
		TInt depth = 0;
		while (p < n)
			{
			c = d[p++];
			if (c == '\\')
				++p;
			else if (c == '(')
				++depth;
			else if (c == ')' && --depth == 0)
				return p;
			}
		return aFinal ? n : -1;
		}
	if (c == '<')
		{
		if (p + 1 < n && d[p + 1] == '<')
			{
			p += 2;
			for (;;)
				{
				p = SkipWs(d, p);
				if (p >= n)
					return aFinal ? n : -1;
				if (d[p] == '>')
					{
					if (p + 1 < n && d[p + 1] == '>')
						return p + 2;
					if (p + 1 >= n)
						return aFinal ? n : -1;
					++p;
					continue;
					}
				const TInt e = SkipValue(d, p, aFinal);
				if (e < 0)
					return -1;
				p = e > p ? e : p + 1;
				}
			}
		if (p + 1 >= n)
			return aFinal ? n : -1;
		while (p < n && d[p] != '>')
			++p;
		return p < n ? p + 1 : (aFinal ? n : -1);
		}
	if (c == '[')
		{
		++p;
		for (;;)
			{
			p = SkipWs(d, p);
			if (p >= n)
				return aFinal ? n : -1;
			if (d[p] == ']')
				return p + 1;
			const TInt e = SkipValue(d, p, aFinal);
			if (e < 0)
				return -1;
			p = e > p ? e : p + 1;
			}
		}
	if (c == '/')
		{
		++p;
		while (p < n && IsRegular(d[p]))
			++p;
		return p < n || aFinal ? p : -1;
		}
	if (!IsRegular(c))
		return p + 1;		// a stray ')', '>', ']', '{', '}'
	const TInt s = p;
	while (p < n && IsRegular(d[p]))
		++p;
	if (p >= n)
		return aFinal ? n : -1;
	// an integer: "N G R"?
	TBool integer = ETrue;
	for (TInt i = s; i < p && integer; ++i)
		integer = IsDigit(d[i]);
	if (integer)
		{
		TInt q = SkipWs(d, p);
		const TInt g = q;
		while (q < n && IsDigit(d[q]))
			++q;
		if (q >= n)
			return aFinal ? p : -1;
		if (q > g && (IsWs(d[q]) || IsDelim(d[q])))
			{
			const TInt r = SkipWs(d, q);
			if (r >= n)
				return aFinal ? p : -1;
			if (d[r] == 'R' && (r + 1 >= n || !IsRegular(d[r + 1])))
				return r + 1;
			}
		}
	return p;
	}

// an integer (or the whole part of a real) at the start of v
inline TInt ToInt(const TDesC8& v)
	{
	TInt i = SkipWs(v, 0), r = 0;
	TBool neg = EFalse;
	if (i < v.Length() && (v[i] == '-' || v[i] == '+'))
		neg = v[i++] == '-';
	while (i < v.Length() && IsDigit(v[i]))
		r = r * 10 + (v[i++] - '0');
	return neg ? -r : r;
	}

// a number, times 100 ("12.5" 1250)
inline TInt ToNum100(const TDesC8& v)
	{
	TInt i = 0, r = 0, frac = 0, scale = 100;
	TBool neg = EFalse;
	if (i < v.Length() && (v[i] == '-' || v[i] == '+'))
		neg = v[i++] == '-';
	while (i < v.Length() && IsDigit(v[i]) && r < 20000000)
		r = r * 10 + (v[i++] - '0');
	if (i < v.Length() && v[i] == '.')
		{
		++i;
		while (i < v.Length() && IsDigit(v[i]))
			{
			if (scale > 1)
				{
				scale /= 10;
				frac += (v[i] - '0') * scale;
				}
			++i;
			}
		}
	r = r * 100 + frac;
	return neg ? -r : r;
	}

inline TBool AsRef(const TDesC8& v, TInt& aNum)
	{
	TInt i = SkipWs(v, 0);
	const TInt n = v.Length();
	if (i >= n || !IsDigit(v[i]))
		return EFalse;
	TInt num = 0;
	while (i < n && IsDigit(v[i]))
		num = num * 10 + (v[i++] - '0');
	i = SkipWs(v, i);
	if (i >= n || !IsDigit(v[i]))
		return EFalse;
	while (i < n && IsDigit(v[i]))
		++i;
	i = SkipWs(v, i);
	if (i >= n || v[i] != 'R')
		return EFalse;
	aNum = num;
	return ETrue;
	}

// a name's text (no slash); empty when v is not a name
inline TPtrC8 AsName(const TDesC8& v)
	{
	const TInt i = SkipWs(v, 0);
	if (i >= v.Length() || v[i] != '/')
		return TPtrC8();
	TInt e = i + 1;
	while (e < v.Length() && IsRegular(v[e]))
		++e;
	return v.Mid(i + 1, e - i - 1);
	}

// a dictionary's value for aKey (no slash)
inline TBool DictGet(const TDesC8& d, const TDesC8& aKey, TPtrC8& aVal)
	{
	TInt p = SkipWs(d, 0);
	const TInt n = d.Length();
	if (p + 1 >= n || d[p] != '<' || d[p + 1] != '<')
		return EFalse;
	p += 2;
	for (;;)
		{
		p = SkipWs(d, p);
		if (p >= n || d[p] == '>')
			return EFalse;
		if (d[p] != '/')
			{
			const TInt e = SkipValue(d, p, ETrue);
			if (e <= p) return EFalse;
			p = e;
			continue;
			}
		const TInt ks = p + 1;
		TInt ke = ks;
		while (ke < n && IsRegular(d[ke]))
			++ke;
		const TPtrC8 key(d.Mid(ks, ke - ks));
		p = SkipWs(d, ke);
		if (p >= n || d[p] == '>')
			return EFalse;
		const TInt ve = SkipValue(d, p, ETrue);
		if (ve <= p)
			return EFalse;
		if (key == aKey)
			{
			aVal.Set(d.Mid(p, ve - p));
			return ETrue;
			}
		p = ve;
		}
	}

// the next item of an array; aPos 0 at the start
inline TBool ArrayNext(const TDesC8& a, TInt& aPos, TPtrC8& aItem)
	{
	TInt p = SkipWs(a, aPos);
	if (aPos == 0)
		{
		if (p >= a.Length() || a[p] != '[')
			return EFalse;
		p = SkipWs(a, p + 1);
		}
	if (p >= a.Length() || a[p] == ']')
		return EFalse;
	const TInt e = SkipValue(a, p, ETrue);
	if (e <= p)
		return EFalse;
	aItem.Set(a.Mid(p, e - p));
	aPos = e;
	return ETrue;
	}

inline TBool IsArray(const TDesC8& v)
	{
	const TInt i = SkipWs(v, 0);
	return i < v.Length() && v[i] == '[';
	}
}	// namespace FpPdf

#include "fppdftext.h"

namespace FpPdf
{

// ============ inflate (RFC 1951), streaming: from the file to a sink, through a 64 KB window ============
class MSink
	{
public:
	// KErrNone to go on; anything else stops (KErrEof: enough, not an error)
	virtual TInt Put(const TUint8* aData, TInt aLen) = 0;
	};

struct THuff
	{
	TUint16 iCounts[16];
	TUint16 iSymbols[320];
	};

inline void BuildHuff(THuff& h, const TUint8* aLens, TInt aCount)
	{
	Mem::FillZ(&h.iCounts, sizeof(h.iCounts));
	TInt i;
	for (i = 0; i < aCount; i++)
		if (aLens[i]) h.iCounts[aLens[i]]++;
	TUint16 offsets[16];
	offsets[0] = 0;
	offsets[1] = 0;
	for (i = 1; i < 15; i++)
		offsets[i + 1] = offsets[i] + h.iCounts[i];
	for (i = 0; i < aCount; i++)
		if (aLens[i]) h.iSymbols[offsets[aLens[i]]++] = (TUint16)i;
	}

class TBits
	{
public:
	TBits(CPdfFile& aFile, TInt aPos, TInt aEnd) : iFile(aFile), iPos(aPos), iEnd(aEnd), iBits(0), iN(0), iOver(0) {}
	inline TInt Byte()
		{
		if (iPos >= iEnd)
			{
			++iOver;
			return 0;
			}
		const TInt c = iFile.At(iPos++);
		if (c < 0)
			{
			++iOver;
			return 0;
			}
		return c;
		}
	inline TUint Bits(TInt n)
		{
		while (iN < n)
			{
			iBits |= ((TUint)Byte()) << iN;
			iN += 8;
			}
		const TUint v = iBits & ((1u << n) - 1);
		iBits >>= n;
		iN -= n;
		return v;
		}
	inline TInt Decode(const THuff& h)
		{
		TInt code = 0, first = 0, idx = 0;
		for (TInt len = 1; len <= 15; len++)
			{
			code |= Bits(1);
			const TInt count = h.iCounts[len];
			if (code < first + count)
				return h.iSymbols[idx + code - first];
			idx += count;
			first = (first + count) << 1;
			code <<= 1;
			}
		return -1;
		}
	void Align()	{ iBits = 0; iN = 0; }
	TBool Over() const	{ return iOver > 8; }
private:
	CPdfFile& iFile;
	TInt iPos, iEnd;
	TUint iBits;
	TInt iN;
	TInt iOver;
	};

class TWindow
	{
public:
	enum { KWin = 32768, KWin2 = 65536 };
	TWindow(MSink& aSink, TUint8* aBuf) : iSink(aSink), iBuf(aBuf), iOut(0), iDone(0), iErr(KErrNone) {}
	inline void Put(TUint8 aByte)
		{
		iBuf[iOut++] = aByte;
		if (iOut == KWin2)
			Flush();
		}
	inline TUint8 Back(TInt aDist) const	{ return aDist <= iOut ? iBuf[iOut - aDist] : 0; }
	void End()
		{
		if (!iErr && iOut > iDone)
			iErr = iSink.Put(iBuf + iDone, iOut - iDone);
		iDone = iOut;
		}
	TBool Stopped() const	{ return iErr != KErrNone; }
	TInt Error() const	{ return iErr; }
private:
	void Flush()
		{
		if (!iErr)
			iErr = iSink.Put(iBuf + iDone, iOut - iDone);
		Mem::Copy(iBuf, iBuf + KWin, KWin);
		iOut = KWin;
		iDone = KWin;
		}
	MSink& iSink;
	TUint8* iBuf;
	TInt iOut, iDone;
	TInt iErr;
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

// the deflate (zlib or raw) data at aPos..aPos+aLen of the file, into aSink. KErrNone when it ended or the sink
// had enough (KErrEof)
inline TInt Inflate(CPdfFile& aFile, TInt aPos, TInt aLen, MSink& aSink)
	{
	TUint8* buf = static_cast<TUint8*>(User::Alloc(TWindow::KWin2));
	THuff* tabs = static_cast<THuff*>(User::Alloc(sizeof(THuff) * 5));
	if (!buf || !tabs)
		{
		User::Free(buf);
		User::Free(tabs);
		return KErrNoMemory;
		}
	THuff& fixLit = tabs[0];
	THuff& fixDist = tabs[1];
	THuff& lit = tabs[2];
	THuff& dist = tabs[3];
	THuff& codeTree = tabs[4];
	TWindow out(aSink, buf);
	TBits br(aFile, aPos, aPos + aLen);
	// a zlib header (CMF, FLG), or raw deflate
	const TInt b0 = aFile.At(aPos), b1 = aFile.At(aPos + 1);
	if (aLen >= 2 && (b0 & 0x0F) == 8 && ((b0 << 8) | b1) % 31 == 0)
		{
		br.Byte();
		br.Byte();
		}
	TUint8 lens[320];
	TInt i;
	for (i = 0; i <= 143; i++) lens[i] = 8;
	for (; i <= 255; i++) lens[i] = 9;
	for (; i <= 279; i++) lens[i] = 7;
	for (; i <= 287; i++) lens[i] = 8;
	BuildHuff(fixLit, lens, 288);
	for (i = 0; i < 32; i++) lens[i] = 5;
	BuildHuff(fixDist, lens, 32);

	TInt err = KErrNone;
	TBool last = EFalse;
	while (!last && !out.Stopped() && !br.Over())
		{
		last = br.Bits(1);
		const TUint type = br.Bits(2);
		if (type == 0)
			{
			br.Align();
			const TUint lo = br.Byte();
			const TUint len = lo | (br.Byte() << 8);
			br.Byte();
			br.Byte();
			for (TUint j = 0; j < len && !out.Stopped() && !br.Over(); j++)
				out.Put((TUint8)br.Byte());
			continue;
			}
		if (type == 3)
			{
			err = KErrCorrupt;
			break;
			}
		const THuff* pl = &fixLit;
		const THuff* pd = &fixDist;
		if (type == 2)
			{
			const TInt hlit = br.Bits(5) + 257;
			const TInt hdist = br.Bits(5) + 1;
			const TInt hclen = br.Bits(4) + 4;
			static const TUint8 order[] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
			TUint8 clens[19];
			Mem::FillZ(clens, 19);
			for (i = 0; i < hclen; i++)
				clens[order[i]] = (TUint8)br.Bits(3);
			BuildHuff(codeTree, clens, 19);
			Mem::FillZ(lens, 320);
			const TInt total = hlit + hdist;
			TInt n = 0;
			while (n < total && !br.Over())
				{
				const TInt sym = br.Decode(codeTree);
				if (sym < 0)
					{
					err = KErrCorrupt;
					break;
					}
				if (sym < 16)
					lens[n++] = (TUint8)sym;
				else if (sym == 16)
					{
					const TUint8 prev = n > 0 ? lens[n - 1] : 0;
					TInt rep = br.Bits(2) + 3;
					while (rep-- > 0 && n < total) lens[n++] = prev;
					}
				else if (sym == 17)
					{
					TInt rep = br.Bits(3) + 3;
					while (rep-- > 0 && n < total) lens[n++] = 0;
					}
				else
					{
					TInt rep = br.Bits(7) + 11;
					while (rep-- > 0 && n < total) lens[n++] = 0;
					}
				}
			if (err)
				break;
			BuildHuff(lit, lens, hlit);
			BuildHuff(dist, lens + hlit, hdist);
			pl = &lit;
			pd = &dist;
			}
		for (;;)
			{
			if (out.Stopped() || br.Over())
				break;
			const TInt sym = br.Decode(*pl);
			if (sym < 0)
				{
				err = KErrCorrupt;
				break;
				}
			if (sym < 256)
				out.Put((TUint8)sym);
			else if (sym == 256)
				break;
			else
				{
				const TInt li = sym - 257;
				if (li >= 29)
					{
					err = KErrCorrupt;
					break;
					}
				const TInt length = KLenBase[li] + br.Bits(KLenExtra[li]);
				const TInt di = br.Decode(*pd);
				if (di < 0 || di >= 30)
					{
					err = KErrCorrupt;
					break;
					}
				const TInt distance = KDistBase[di] + br.Bits(KDistExtra[di]);
				for (TInt j = 0; j < length; j++)
					out.Put(out.Back(distance));
				}
			}
		if (err)
			break;
		}
	out.End();
	User::Free(buf);
	User::Free(tabs);
	const TInt sinkErr = out.Error();
	if (sinkErr == KErrEof || sinkErr == KErrOverflow)
		return KErrNone;
	return sinkErr != KErrNone ? sinkErr : err;
	}

// ============ sinks ============
// into memory, up to a limit (then KErrOverflow: what came so far is kept)
class TMemSink : public MSink
	{
public:
	TMemSink(TInt aMax) : iMax(aMax) {}
	~TMemSink()	{ iBuf.Close(); }
	TInt Put(const TUint8* aData, TInt aLen)
		{
		TInt room = iMax - iBuf.Length();
		const TBool over = aLen > room;
		if (over)
			aLen = room;
		if (aLen > 0 && iBuf.MaxLength() - iBuf.Length() < aLen)
			{
			TInt want = Max(iBuf.MaxLength() * 2, iBuf.Length() + aLen);
			want = Max(want, 4096);
			if (want > iMax) want = iMax;
			if (iBuf.ReAlloc(want) != KErrNone)
				return KErrNoMemory;
			}
		if (aLen > 0)
			iBuf.Append(aData, aLen);
		return over ? KErrOverflow : KErrNone;
		}
	// the data, owned by the caller
	HBufC8* TakeL()
		{
		HBufC8* r = HBufC8::NewL(Max(1, iBuf.Length()));
		*r = iBuf;
		iBuf.Close();
		return r;
		}
	RBuf8 iBuf;
	TInt iMax;
	};

// PNG (10..15) and TIFF (2) predictors: rows of aColumns samples, undone before aNext gets them
class TPredictSink : public MSink
	{
public:
	TPredictSink(MSink& aNext) : iNext(aNext), iCur(NULL), iPrev(NULL) {}
	~TPredictSink()	{ User::Free(iCur); User::Free(iPrev); }
	TInt Init(TInt aPredictor, TInt aColors, TInt aBpc, TInt aColumns)
		{
		iPng = aPredictor >= 10;
		iBpp = Max(1, (aColors * aBpc + 7) / 8);
		iBpc = aBpc;
		iColors = aColors;
		iRow = (aColors * aBpc * aColumns + 7) / 8;
		if (iRow <= 0 || iRow > 1000000)
			return KErrCorrupt;
		iCur = static_cast<TUint8*>(User::Alloc(iRow + 1));
		iPrev = static_cast<TUint8*>(User::AllocZ(iRow + 1));
		if (!iCur || !iPrev)
			return KErrNoMemory;
		iFill = 0;
		return KErrNone;
		}
	TInt Put(const TUint8* aData, TInt aLen)
		{
		const TInt need = iPng ? iRow + 1 : iRow;
		for (TInt i = 0; i < aLen; ++i)
			{
			iCur[iFill++] = aData[i];
			if (iFill == need)
				{
				iFill = 0;
				const TInt err = Row();
				if (err)
					return err;
				}
			}
		return KErrNone;
		}
private:
	TInt Row()
		{
		TUint8* row = iPng ? iCur + 1 : iCur;
		TUint8* prev = iPng ? iPrev + 1 : iPrev;
		if (iPng)
			{
			const TInt type = iCur[0];
			for (TInt i = 0; i < iRow; ++i)
				{
				const TInt a = i >= iBpp ? row[i - iBpp] : 0;
				const TInt b = prev[i];
				const TInt c = i >= iBpp ? prev[i - iBpp] : 0;
				TInt x = row[i];
				switch (type)
					{
				case 1: x += a; break;
				case 2: x += b; break;
				case 3: x += (a + b) / 2; break;
				case 4:
					{
					const TInt pp = a + b - c;
					const TInt pa = Abs(pp - a), pb = Abs(pp - b), pc = Abs(pp - c);
					x += (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
					}
					break;
				default: break;
					}
				row[i] = (TUint8)x;
				}
			}
		else if (iBpc == 8)
			{
			for (TInt i = iColors; i < iRow; ++i)
				row[i] = (TUint8)(row[i] + row[i - iColors]);
			}
		const TInt err = iNext.Put(row, iRow);
		TUint8* t = iCur;
		iCur = iPrev;
		iPrev = t;
		return err;
		}
	MSink& iNext;
	TUint8* iCur;
	TUint8* iPrev;
	TBool iPng;
	TInt iBpp, iBpc, iColors, iRow, iFill;
	};

// ============ an image of a page ============
class CPdfImage : public CBase
	{
public:
	enum TKind { EJpeg, ESamples, EUnsupported };
	enum TState { EPending, EShown, EFailed };
	~CPdfImage()	{ delete iBitmap; delete iDict; delete iPalette; }
	TInt iObj;
	HBufC8* iDict;		// the image's dictionary
	TInt iStream;		// its data in the file
	TInt iLength;
	TInt iWidth, iHeight;
	TKind iKind;
	TState iState;
	// samples: the colour space as components (1 grey, 3 RGB, 4 CMYK), an RGB palette (Indexed), grey inverted
	// (/Decode [1 0], Separation)
	TInt iComps, iBpc;
	HBufC8* iPalette;
	TBool iInvert;
	TBool iFlate;
	TInt iPredictor, iPColors, iPBpc, iPColumns;
	CFbsBitmap* iBitmap;	// decoded, about its size on the screen
	TSize iShown;			// its size on the screen
	};

// the samples, a row at a time, into a bitmap of the size shown (every source row and column the target needs)
class TImageSink : public MSink
	{
public:
	TImageSink(CPdfImage& aImage, CFbsBitmap& aBitmap) : iImg(aImage), iBmp(aBitmap), iRowBuf(NULL), iLine(NULL) {}
	~TImageSink()	{ User::Free(iRowBuf); User::Free(iLine); }
	TInt Init()
		{
		iRowBytes = (iImg.iWidth * iImg.iComps * iImg.iBpc + 7) / 8;
		iTw = iBmp.SizeInPixels().iWidth;
		iTh = iBmp.SizeInPixels().iHeight;
		iLineBytes = CFbsBitmap::ScanLineLength(iTw, EColor64K);
		iRowBuf = static_cast<TUint8*>(User::Alloc(iRowBytes));
		iLine = static_cast<TUint8*>(User::AllocZ(iLineBytes));
		if (!iRowBuf || !iLine)
			return KErrNoMemory;
		iFill = 0;
		iSrcRow = 0;
		iTy = 0;
		return KErrNone;
		}
	TInt Put(const TUint8* aData, TInt aLen)
		{
		while (aLen > 0)
			{
			const TInt n = Min(aLen, iRowBytes - iFill);
			Mem::Copy(iRowBuf + iFill, aData, n);
			iFill += n;
			aData += n;
			aLen -= n;
			if (iFill == iRowBytes)
				{
				iFill = 0;
				if (Row())
					return KErrEof;
				}
			}
		return KErrNone;
		}
	TInt RowsDone() const	{ return iTy; }
private:
	inline TInt Sample(TInt aIndex) const
		{
		const TInt bpc = iImg.iBpc;
		if (bpc == 8)
			return iRowBuf[aIndex];
		if (bpc == 16)
			return iRowBuf[aIndex * 2];
		const TInt bit = aIndex * bpc;
		const TInt mask = (1 << bpc) - 1;
		return (iRowBuf[bit >> 3] >> (8 - bpc - (bit & 7))) & mask;
		}
	// ETrue when the last target row is done
	TBool Row()
		{
		const TInt w = iImg.iWidth, h = iImg.iHeight;
		while (iTy < iTh && (iTy * h) / iTh == iSrcRow)
			{
			TUint16* out = reinterpret_cast<TUint16*>(iLine);
			const TInt maxv = iImg.iBpc >= 8 ? 255 : (1 << iImg.iBpc) - 1;
			for (TInt tx = 0; tx < iTw; ++tx)
				{
				const TInt sx = (tx * w) / iTw;
				TInt r, g, b;
				if (iImg.iPalette)
					{
					TInt idx = Sample(sx) * 3;
					if (idx + 2 >= iImg.iPalette->Length()) idx = 0;
					const TDesC8& pal = *iImg.iPalette;
					r = pal[idx];
					g = pal[idx + 1];
					b = pal[idx + 2];
					}
				else if (iImg.iComps == 1)
					{
					TInt v = Sample(sx);
					if (maxv != 255) v = v * 255 / maxv;
					if (iImg.iInvert) v = 255 - v;
					r = g = b = v;
					}
				else if (iImg.iComps == 3)
					{
					r = Sample(sx * 3);
					g = Sample(sx * 3 + 1);
					b = Sample(sx * 3 + 2);
					if (maxv != 255) { r = r * 255 / maxv; g = g * 255 / maxv; b = b * 255 / maxv; }
					}
				else
					{
					TInt c = Sample(sx * 4), m = Sample(sx * 4 + 1), y = Sample(sx * 4 + 2), k = Sample(sx * 4 + 3);
					if (maxv != 255) { c = c * 255 / maxv; m = m * 255 / maxv; y = y * 255 / maxv; k = k * 255 / maxv; }
					r = 255 - Min(255, c + k);
					g = 255 - Min(255, m + k);
					b = 255 - Min(255, y + k);
					}
				out[tx] = (TUint16)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
				}
			TPtr8 line(iLine, iLineBytes, iLineBytes);
			iBmp.SetScanLine(line, iTy);
			++iTy;
			}
		++iSrcRow;
		return iTy >= iTh || iSrcRow >= h;
		}
	CPdfImage& iImg;
	CFbsBitmap& iBmp;
	TUint8* iRowBuf;
	TUint8* iLine;
	TInt iRowBytes, iLineBytes, iFill, iSrcRow, iTy, iTw, iTh;
	};

// ============ the document ============
struct TXref
	{
	TInt iType;		// -1 not known, 0 free, 1 in the file at iA, 2 in object stream iA at index iB
	TInt iA;
	TInt iB;
	};

// a cross-reference table's line, before it is used
struct TXrefEntry
	{
	TInt iNum;
	TInt iType;
	TInt iOff;
	};

// a colour space: components (1 grey, 3 RGB, 4 CMYK), an RGB palette (Indexed), grey inverted
struct TSpace
	{
	TInt iComps;
	TBool iInvert;
	HBufC8* iPalette;
	};

// a matrix [a b c d e f]
struct TMat
	{
	TReal iA, iB, iC, iD, iE, iF;
	};
inline void MatIdentity(TMat& m)
	{
	m.iA = m.iD = 1;
	m.iB = m.iC = m.iE = m.iF = 0;
	}
// m then n (m x n)
inline TMat MatMul(const TMat& m, const TMat& n)
	{
	TMat r;
	r.iA = m.iA * n.iA + m.iB * n.iC;
	r.iB = m.iA * n.iB + m.iB * n.iD;
	r.iC = m.iC * n.iA + m.iD * n.iC;
	r.iD = m.iC * n.iB + m.iD * n.iD;
	r.iE = m.iE * n.iA + m.iF * n.iC + n.iE;
	r.iF = m.iE * n.iB + m.iF * n.iD + n.iF;
	return r;
	}

// the part of the graphics state the text needs (q and Q keep it)
struct TGState
	{
	TMat iCtm;
	TReal iFs, iTc, iTw, iTh, iTl, iRise;
	CPdfFont* iFont;
	};

const TInt KGStack = 16;

// the text state while a content stream is read
struct TTextState
	{
	TBool iInText;
	TMat iTm;
	TMat iTlm;
	TGState iGs;
	TGState iStack[KGStack];
	TInt iDepth;
	CTextLines* iLines;
	TBool iMoved;		// Td, Tm, T* or BT since the last string
	};

// an operand of a text operator: a string (iKind 0 literal, 1 hex: iPos, iLen in the content) or, in TJ's array, a
// number (iKind 2, iNum times 100)
struct TOperand
	{
	TInt iPos;
	TInt iLen;
	TInt iNum;
	TInt iKind;
	};

class CPdfDoc : public CBase
	{
public:
	enum { KMaxContent = 2 * 1024 * 1024, KMaxImages = 24, KMaxPages = 100000 };
	enum TOpenError { EOk, ENotPdf, EEncrypted, ENoPages };

	static CPdfDoc* NewL(RFs& aFs, const TDesC& aName)
		{
		CPdfDoc* self = new (ELeave) CPdfDoc;
		CleanupStack::PushL(self);
		self->iFile = CPdfFile::NewL(aFs, aName);
		self->OpenL();
		CleanupStack::Pop(self);
		return self;
		}
	~CPdfDoc()
		{
		delete iFile;
		delete iTrailer;
		delete iStmData;
		iStmIndex.Close();
		iXref.Close();
		iPages.Close();
		iFonts.ResetAndDestroy();
		delete iDefaultFont;
		}
	TOpenError Error() const	{ return iError; }
	TInt PageCount() const	{ return iPages.Count(); }
	CPdfFile& File()	{ return *iFile; }

	// page aIndex: its text into aText (paragraphs by '\n'; an image as a paragraph of its own: U+FFFC and U+E000 +
	// its index in aImages)
	void PageL(TInt aIndex, TDes& aText, RPointerArray<CPdfImage>& aImages)
		{
		if (aIndex < 0 || aIndex >= iPages.Count())
			return;
		TInt s;
		HBufC8* page = ObjectL(iPages[aIndex], s);
		if (!page)
			return;
		CleanupStack::PushL(page);
		HBufC8* resHold = NULL;
		TPtrC8 res;
		InheritedL(*page, _L8("Resources"), res, resHold);
		CleanupStack::PushL(resHold);
		TMemSink content(KMaxContent);
		TPtrC8 contents;
		if (DictGet(*page, _L8("Contents"), contents))
			{
			HBufC8* hold = NULL;
			TInt cs = -1;
			TPtrC8 c = ResolveL(contents, hold, &cs);
			CleanupStack::PushL(hold);
			if (IsArray(c))
				{
				TInt p = 0;
				TPtrC8 item;
				while (ArrayNext(c, p, item))
					{
					TInt num;
					if (!AsRef(item, num))
						continue;
					TInt ss;
					HBufC8* obj = ObjectL(num, ss);
					if (!obj)
						continue;
					CleanupStack::PushL(obj);
					if (ss >= 0)
						{
						StreamToL(*obj, ss, content);
						const TUint8 nl = '\n';
						content.Put(&nl, 1);
						}
					CleanupStack::PopAndDestroy(obj);
					}
				}
			else if (hold && cs >= 0)
				StreamToL(*hold, cs, content);
			CleanupStack::PopAndDestroy(hold);
			}
		DropInlineFonts();
		if (iFonts.Count() > 40)
			iFonts.ResetAndDestroy();
		if (!iDefaultFont)
			{
			iDefaultFont = new (ELeave) CPdfFont;
			iDefaultFont->SetBase(CPdfFont::EWinAnsi);
			iDefaultFont->iEstimate = ETrue;
			}
		TTextState st;
		Mem::FillZ(&st, sizeof(st));
		MatIdentity(st.iTm);
		MatIdentity(st.iTlm);
		MatIdentity(st.iGs.iCtm);
		st.iGs.iTh = 1;
		st.iLines = CTextLines::NewLC();
		// the text read before an error is still shown
		TRAPD(err, ContentL(content.iBuf, res, st, aText, aImages, 0));
		if (err != KErrNoMemory)
			st.iLines->FlushL(aText);
		CleanupStack::PopAndDestroy(st.iLines);
		DropInlineFonts();
		User::LeaveIfError(err);
		CleanupStack::PopAndDestroy(2, page);		// resHold, page
		}

	// an image's samples (ESamples) into aImage.iBitmap, which the caller made at the size shown
	TInt DecodeSamples(CPdfImage& aImage)
		{
		if (!aImage.iBitmap)
			return KErrArgument;
		TImageSink sink(aImage, *aImage.iBitmap);
		TInt err = sink.Init();
		if (err)
			return err;
		MSink* top = &sink;
		TPredictSink pred(sink);
		if (aImage.iPredictor >= 2)
			{
			err = pred.Init(aImage.iPredictor, aImage.iPColors, aImage.iPBpc, aImage.iPColumns);
			if (err)
				return err;
			top = &pred;
			}
		if (aImage.iFlate)
			err = Inflate(*iFile, aImage.iStream, aImage.iLength, *top);
		else
			err = CopyRaw(aImage.iStream, aImage.iLength, *top);
		// a damaged stream still shows the rows that came
		if (sink.RowsDone() > 0 && err != KErrNoMemory)
			return KErrNone;
		return err != KErrNone ? err : KErrCorrupt;
		}

	// a JPEG's bytes, in memory the caller frees (User::Free); NULL when there is no room
	TUint8* JpegData(CPdfImage& aImage, TInt& aLen)
		{
		aLen = aImage.iLength;
		if (aLen <= 0)
			return NULL;
		TUint8* data = static_cast<TUint8*>(User::Alloc(aLen));
		if (!data)
			return NULL;
		TPtr8 p(data, 0, aLen);
		if (iFile->Read(aImage.iStream, p, aLen) != KErrNone || p.Length() != aLen)
			{
			User::Free(data);
			return NULL;
			}
		return data;
		}

private:
	// ---- opening ----
	void OpenL()
		{
		iStmNum = -1;
		HBufC8* head = iFile->ReadL(0, 1024);
		const TBool pdf = head->Find(_L8("%PDF-")) != KErrNotFound;
		delete head;
		if (!pdf)
			{
			iError = ENotPdf;
			return;
			}
		TRAPD(err, ReadXrefL());
		if (err == KErrNoMemory)
			User::Leave(err);
		TInt root = RootNum();
		if (err != KErrNone || root <= 0 || !ObjectExists(root))
			{
			RebuildL();
			root = RootNum();
			}
		TPtrC8 enc;
		if (iTrailer && DictGet(*iTrailer, _L8("Encrypt"), enc))
			{
			iError = EEncrypted;
			return;
			}
		if (root > 0)
			{
			TInt s;
			HBufC8* cat = ObjectL(root, s);
			if (cat)
				{
				CleanupStack::PushL(cat);
				TPtrC8 pages;
				TInt num;
				if (DictGet(*cat, _L8("Pages"), pages) && AsRef(pages, num))
					CollectPagesL(num, 0);
				CleanupStack::PopAndDestroy(cat);
				}
			}
		if (!iPages.Count())
			ScanPagesL();
		if (!iPages.Count())
			iError = ENoPages;
		}

	TInt RootNum()
		{
		TPtrC8 v;
		TInt num;
		if (iTrailer && DictGet(*iTrailer, _L8("Root"), v) && AsRef(v, num))
			return num;
		return -1;
		}

	TBool ObjectExists(TInt aNum) const
		{
		return aNum > 0 && aNum < iXref.Count() && iXref[aNum].iType > 0;
		}

	void SetEntryL(TInt aNum, TInt aType, TInt aA, TInt aB, TBool aOverwrite)
		{
		if (aNum < 0 || aNum > 4000000)
			return;
		while (iXref.Count() <= aNum)
			{
			TXref none = { -1, 0, 0 };
			iXref.AppendL(none);
			}
		TXref& x = iXref[aNum];
		if (aOverwrite || x.iType < 0)
			{
			x.iType = aType;
			x.iA = aA;
			x.iB = aB;
			}
		}

	// the file's own lexing, for the cross-reference table
	TInt FSkipWs(TInt aPos)
		{
		for (;;)
			{
			const TInt c = iFile->At(aPos);
			if (c < 0)
				return aPos;
			if (IsWs(c))
				++aPos;
			else if (c == '%')
				{
				while (iFile->At(aPos) >= 0 && iFile->At(aPos) != '\n' && iFile->At(aPos) != '\r')
					++aPos;
				}
			else
				return aPos;
			}
		}
	TInt FInt(TInt& aPos)
		{
		TInt v = 0;
		while (IsDigit(iFile->At(aPos)))
			v = v * 10 + (iFile->At(aPos++) - '0');
		return v;
		}
	TBool FMatch(TInt aPos, const TDesC8& aWord)
		{
		for (TInt i = 0; i < aWord.Length(); ++i)
			if (iFile->At(aPos + i) != aWord[i])
				return EFalse;
		return ETrue;
		}

	// the value starting at aPos (after white space), read in growing pieces until it ends; aPos to its end
	HBufC8* ValueAtL(TInt& aPos)
		{
		const TInt start = FSkipWs(aPos);
		TInt chunk = 1024;
		for (;;)
			{
			HBufC8* buf = iFile->ReadL(start, chunk);
			const TBool all = start + buf->Length() >= iFile->Size();
			const TInt e = SkipValue(*buf, 0, all);
			if (e >= 0)
				{
				buf->Des().SetLength(e);
				aPos = start + e;
				return buf;
				}
			delete buf;
			if (all || chunk >= 32 * 1024 * 1024)
				User::Leave(KErrCorrupt);
			chunk *= 4;
			}
		}

	// "N G obj" at aOffset: its value, and its stream's start (-1: none). NULL when it is not there
	HBufC8* ObjectAtL(TInt aOffset, TInt aNum, TInt& aStream)
		{
		aStream = -1;
		TInt p = FSkipWs(aOffset);
		if (!IsDigit(iFile->At(p)))
			return NULL;
		const TInt num = FInt(p);
		p = FSkipWs(p);
		FInt(p);
		p = FSkipWs(p);
		if ((aNum >= 0 && num != aNum) || !FMatch(p, _L8("obj")))
			return NULL;
		p += 3;
		HBufC8* v = ValueAtL(p);
		p = FSkipWs(p);
		if (FMatch(p, _L8("stream")))
			{
			p += 6;
			if (iFile->At(p) == '\r') ++p;
			if (iFile->At(p) == '\n') ++p;
			aStream = p;
			}
		return v;
		}

	void ReadXrefL()
		{
		const TInt size = iFile->Size();
		const TInt tail = Min(size, 4096);
		HBufC8* t = iFile->ReadL(size - tail, tail);
		CleanupStack::PushL(t);
		TInt sx = KErrNotFound;
		for (TInt i = t->Length() - 9; i >= 0; --i)
			if (t->Mid(i, 9) == _L8("startxref"))
				{
				sx = i;
				break;
				}
		if (sx == KErrNotFound)
			User::Leave(KErrCorrupt);
		TInt off = ToInt(t->Mid(sx + 9));
		CleanupStack::PopAndDestroy(t);
		RArray<TInt> seen;
		CleanupClosePushL(seen);
		for (TInt guard = 0; off > 0 && off < size && guard < 64; ++guard)
			{
			if (seen.Find(off) != KErrNotFound)
				break;
			seen.AppendL(off);
			TInt prev = -1;
			if (!XrefSectionL(off, prev))
				User::Leave(KErrCorrupt);
			off = prev;
			}
		CleanupStack::PopAndDestroy(&seen);
		}

	// a cross-reference section (table or stream) at aOffset; aPrev its /Prev
	TBool XrefSectionL(TInt aOffset, TInt& aPrev)
		{
		TInt p = FSkipWs(aOffset);
		if (FMatch(p, _L8("xref")))
			{
			p += 4;
			RArray<TXrefEntry> entries;
			CleanupClosePushL(entries);
			for (;;)
				{
				p = FSkipWs(p);
				if (!IsDigit(iFile->At(p)))
					break;
				const TInt first = FInt(p);
				p = FSkipWs(p);
				const TInt count = FInt(p);
				if (count < 0 || count > 4000000)
					User::Leave(KErrCorrupt);
				for (TInt e = 0; e < count; ++e)
					{
					p = FSkipWs(p);
					const TInt off = FInt(p);
					p = FSkipWs(p);
					FInt(p);
					p = FSkipWs(p);
					const TInt kind = iFile->At(p++);
					if (kind != 'n' && kind != 'f')
						User::Leave(KErrCorrupt);
					TXrefEntry en = { first + e, kind == 'n' ? 1 : 0, off };
					entries.AppendL(en);
					}
				}
			if (!FMatch(p, _L8("trailer")))
				User::Leave(KErrCorrupt);
			p += 7;
			HBufC8* trailer = ValueAtL(p);
			CleanupStack::PushL(trailer);
			if (!iTrailer)
				iTrailer = trailer->AllocL();
			TPtrC8 v;
			// a hybrid file: its cross-reference stream (objects in object streams) before the table
			if (DictGet(*trailer, _L8("XRefStm"), v))
				{
				TInt dummy;
				TRAP_IGNORE(XrefSectionL(ToInt(v), dummy));
				}
			for (TInt i = 0; i < entries.Count(); ++i)
				SetEntryL(entries[i].iNum, entries[i].iType, entries[i].iOff, 0, EFalse);
			aPrev = DictGet(*trailer, _L8("Prev"), v) ? ToInt(v) : -1;
			CleanupStack::PopAndDestroy(2, &entries);		// trailer, entries
			return ETrue;
			}
		// a cross-reference stream
		TInt s;
		HBufC8* dict = ObjectAtL(p, -1, s);
		if (!dict)
			return EFalse;
		CleanupStack::PushL(dict);
		TPtrC8 v;
		if (s < 0 || !DictGet(*dict, _L8("Type"), v) || AsName(v) != _L8("XRef"))
			{
			CleanupStack::PopAndDestroy(dict);
			return EFalse;
			}
		TInt w[3] = { 0, 0, 0 };
		if (DictGet(*dict, _L8("W"), v))
			{
			TInt ap = 0, k = 0;
			TPtrC8 item;
			while (k < 3 && ArrayNext(v, ap, item))
				w[k++] = ToInt(item);
			}
		const TInt entry = w[0] + w[1] + w[2];
		TPtrC8 sizeV;
		const TInt size = DictGet(*dict, _L8("Size"), sizeV) ? ToInt(sizeV) : 0;
		TMemSink mem(64 * 1024 * 1024);
		StreamToL(*dict, s, mem);
		const TDesC8& data = mem.iBuf;
		RArray<TInt> index;
		CleanupClosePushL(index);
		if (DictGet(*dict, _L8("Index"), v))
			{
			TInt ap = 0;
			TPtrC8 item;
			while (ArrayNext(v, ap, item))
				index.AppendL(ToInt(item));
			}
		else
			{
			index.AppendL(0);
			index.AppendL(size);
			}
		TInt pos = 0;
		if (entry > 0 && w[0] <= 4 && w[1] <= 4 && w[2] <= 4)
			{
			for (TInt i = 0; i + 1 < index.Count(); i += 2)
				{
				for (TInt e = 0; e < index[i + 1] && pos + entry <= data.Length(); ++e)
					{
					TInt f[3];
					for (TInt k = 0; k < 3; ++k)
						{
						TInt val = 0;
						for (TInt b = 0; b < w[k]; ++b)
							val = (val << 8) | data[pos++];
						f[k] = val;
						}
					if (w[0] == 0)
						f[0] = 1;
					if (f[0] <= 2)
						SetEntryL(index[i] + e, f[0], f[1], f[2], EFalse);
					}
				}
			}
		CleanupStack::PopAndDestroy(&index);
		aPrev = DictGet(*dict, _L8("Prev"), v) ? ToInt(v) : -1;
		if (!iTrailer)
			{
			iTrailer = dict;
			CleanupStack::Pop(dict);
			}
		else
			CleanupStack::PopAndDestroy(dict);
		return ETrue;
		}

	// a damaged cross-reference: every "N G obj" in the file (the last of each number wins), the last trailer's
	// /Root, and the objects inside object streams
	void RebuildL()
		{
		iRebuilt = ETrue;
		iXref.Reset();
		delete iStmData;
		iStmData = NULL;
		iStmNum = -1;
		const TInt size = iFile->Size();
		for (TInt p = 0; p < size; ++p)
			{
			const TInt c = iFile->At(p);
			if (c == 'o' && iFile->At(p + 1) == 'b' && iFile->At(p + 2) == 'j' && !IsRegular(iFile->At(p + 3))
					&& p > 0 && IsWs(iFile->At(p - 1)))
				{
				// back over " G " and "N"
				TInt q = p - 1;
				while (q > 0 && IsWs(iFile->At(q))) --q;
				if (!IsDigit(iFile->At(q))) continue;
				while (q > 0 && IsDigit(iFile->At(q))) --q;
				if (!IsWs(iFile->At(q))) continue;
				while (q > 0 && IsWs(iFile->At(q))) --q;
				if (!IsDigit(iFile->At(q))) continue;
				TInt numEnd = q + 1;
				while (q > 0 && IsDigit(iFile->At(q - 1))) --q;
				if (q > 0 && IsRegular(iFile->At(q - 1))) continue;
				TInt num = 0;
				for (TInt i = q; i < numEnd; ++i)
					num = num * 10 + iFile->At(i) - '0';
				SetEntryL(num, 1, q, 0, ETrue);
				p += 2;
				}
			else if (c == 't' && FMatch(p, _L8("trailer")))
				{
				TInt tp = p + 7;
				HBufC8* t = NULL;
				TRAPD(err, t = ValueAtL(tp));
				if (err == KErrNone && t)
					{
					TPtrC8 v;
					if (DictGet(*t, _L8("Root"), v))
						{
						delete iTrailer;
						iTrailer = t;
						}
					else
						delete t;
					}
				p += 6;
				}
			}
		// the objects in object streams, and the catalogue when no trailer names it
		TInt catalog = -1;
		const TInt count = Min(iXref.Count(), 50000);
		for (TInt i = 1; i < count; ++i)
			{
			if (iXref[i].iType != 1)
				continue;
			TInt s;
			HBufC8* d = NULL;
			TRAPD(err, d = ObjectAtL(iXref[i].iA, i, s));
			if (err || !d)
				continue;
			CleanupStack::PushL(d);
			TPtrC8 v;
			if (DictGet(*d, _L8("Type"), v))
				{
				const TPtrC8 type(AsName(v));
				if (type == _L8("Catalog") && catalog < 0)
					catalog = i;
				else if (type == _L8("ObjStm") && s >= 0)
					{
					TRAP_IGNORE(RegisterObjStmL(i, *d, s));
					}
				}
			CleanupStack::PopAndDestroy(d);
			}
		if ((RootNum() <= 0 || !ObjectExists(RootNum())) && catalog > 0)
			{
			TBuf8<48> t;
			t.Format(_L8("<< /Root %d 0 R >>"), catalog);
			HBufC8* nt = t.AllocL();
			delete iTrailer;
			iTrailer = nt;
			}
		}

	void RegisterObjStmL(TInt aStm, const TDesC8& aDict, TInt aStream)
		{
		TPtrC8 v;
		const TInt n = DictGet(aDict, _L8("N"), v) ? ToInt(v) : 0;
		TMemSink mem(KMaxContent);
		StreamToL(aDict, aStream, mem);
		const TDesC8& d = mem.iBuf;
		TInt p = 0;
		for (TInt i = 0; i < n; ++i)
			{
			p = SkipWs(d, p);
			const TInt num = ToInt(d.Mid(p));
			while (p < d.Length() && IsDigit(d[p])) ++p;
			p = SkipWs(d, p);
			while (p < d.Length() && IsDigit(d[p])) ++p;
			SetEntryL(num, 2, aStm, i, EFalse);
			}
		}

	// ---- objects ----
public:
	// object aNum's value, and where its stream's data starts (-1: none); NULL when it is not there
	HBufC8* ObjectL(TInt aNum, TInt& aStream)
		{
		aStream = -1;
		if (aNum <= 0 || aNum >= iXref.Count() || iDepth > 16)
			return NULL;
		const TXref x = iXref[aNum];
		HBufC8* v = NULL;
		++iDepth;
		if (x.iType == 1)
			{
			TRAPD(err, v = ObjectAtL(x.iA, aNum, aStream));
			if (err == KErrNoMemory)
				{
				--iDepth;
				User::Leave(err);
				}
			if (!v && !iRebuilt)
				{
				// the table was wrong: rebuild it once from the file
				TRAP(err, RebuildL());
				--iDepth;
				if (err == KErrNoMemory)
					User::Leave(err);
				return ObjectL(aNum, aStream);
				}
			}
		else if (x.iType == 2)
			{
			TRAPD(err, v = ObjStmObjectL(x.iA, x.iB, aNum));
			if (err == KErrNoMemory)
				{
				--iDepth;
				User::Leave(err);
				}
			}
		--iDepth;
		return v;
		}

	// aVal, or the object it refers to (kept in aHold, which the caller deletes)
	TPtrC8 ResolveL(const TDesC8& aVal, HBufC8*& aHold, TInt* aStream = NULL)
		{
		TInt num;
		if (aStream)
			*aStream = -1;
		if (!AsRef(aVal, num))
			return TPtrC8(aVal);
		TInt s;
		HBufC8* obj = ObjectL(num, s);
		delete aHold;
		aHold = obj;
		if (aStream)
			*aStream = s;
		return obj ? TPtrC8(*obj) : TPtrC8();
		}

	TInt IntL(const TDesC8& aDict, const TDesC8& aKey, TInt aDefault)
		{
		TPtrC8 v;
		if (!DictGet(aDict, aKey, v))
			return aDefault;
		HBufC8* hold = NULL;
		const TPtrC8 r = ResolveL(v, hold);
		const TInt i = r.Length() ? ToInt(r) : aDefault;
		delete hold;
		return i;
		}

private:
	HBufC8* ObjStmObjectL(TInt aStm, TInt aIndex, TInt aNum)
		{
		if (iStmNum != aStm)
			{
			delete iStmData;
			iStmData = NULL;
			iStmIndex.Reset();
			iStmNum = -1;
			TInt s;
			HBufC8* d = ObjectL(aStm, s);
			if (!d || s < 0)
				{
				delete d;
				return NULL;
				}
			CleanupStack::PushL(d);
			TMemSink mem(16 * 1024 * 1024);
			StreamToL(*d, s, mem);
			iStmFirst = IntL(*d, _L8("First"), 0);
			const TInt n = IntL(*d, _L8("N"), 0);
			CleanupStack::PopAndDestroy(d);
			iStmData = mem.TakeL();
			const TDesC8& data = *iStmData;
			TInt p = 0;
			for (TInt i = 0; i < n && p < data.Length(); ++i)
				{
				p = SkipWs(data, p);
				const TInt num = ToInt(data.Mid(p));
				while (p < data.Length() && IsDigit(data[p])) ++p;
				p = SkipWs(data, p);
				const TInt off = ToInt(data.Mid(p));
				while (p < data.Length() && IsDigit(data[p])) ++p;
				iStmIndex.AppendL(num);
				iStmIndex.AppendL(off);
				}
			iStmNum = aStm;
			}
		TInt at = -1;
		if (aIndex * 2 + 1 < iStmIndex.Count() && iStmIndex[aIndex * 2] == aNum)
			at = iStmIndex[aIndex * 2 + 1];
		else
			for (TInt i = 0; i + 1 < iStmIndex.Count(); i += 2)
				if (iStmIndex[i] == aNum)
					at = iStmIndex[i + 1];
		if (at < 0)
			return NULL;
		const TDesC8& data = *iStmData;
		const TInt p = SkipWs(data, iStmFirst + at);
		if (p >= data.Length())
			return NULL;
		const TInt e = SkipValue(data, p, ETrue);
		return data.Mid(p, e - p).AllocL();
		}

	// a key of the page, or of its parents (/Resources)
	void InheritedL(const TDesC8& aPage, const TDesC8& aKey, TPtrC8& aVal, HBufC8*& aHold)
		{
		aVal.Set(KNullDesC8);
		TPtrC8 v;
		if (DictGet(aPage, aKey, v))
			{
			HBufC8* hold = NULL;
			const TPtrC8 r = ResolveL(v, hold);
			aHold = hold ? hold : r.AllocL();
			aVal.Set(*aHold);
			return;
			}
		HBufC8* node = aPage.AllocL();
		for (TInt depth = 0; depth < 32; ++depth)
			{
			TPtrC8 parent;
			TInt num;
			if (!DictGet(*node, _L8("Parent"), parent) || !AsRef(parent, num))
				break;
			TInt s;
			HBufC8* up = ObjectL(num, s);
			delete node;
			node = up;
			if (!node)
				break;
			if (DictGet(*node, aKey, v))
				{
				CleanupStack::PushL(node);
				HBufC8* hold = NULL;
				const TPtrC8 r = ResolveL(v, hold);
				aHold = hold ? hold : r.AllocL();
				aVal.Set(*aHold);
				CleanupStack::PopAndDestroy(node);
				return;
				}
			}
		delete node;
		}

	// ---- streams ----
	TInt StreamLengthL(const TDesC8& aDict, TInt aStream)
		{
		TInt len = IntL(aDict, _L8("Length"), -1);
		const TInt size = iFile->Size();
		if (len >= 0 && aStream + len <= size)
			{
			// "endstream" right after the data (some writers have a wrong /Length)
			TInt p = aStream + len;
			while (p < size && IsWs(iFile->At(p))) ++p;
			if (FMatch(p, _L8("endstream")))
				return len;
			}
		// look for "endstream"
		for (TInt p = aStream; p + 9 <= size; ++p)
			if (iFile->At(p) == 'e' && FMatch(p, _L8("endstream")))
				{
				TInt e = p;
				if (e > aStream && iFile->At(e - 1) == '\n') --e;
				if (e > aStream && iFile->At(e - 1) == '\r') --e;
				return e - aStream;
				}
		return len >= 0 ? Min(len, size - aStream) : size - aStream;
		}

	TInt CopyRaw(TInt aPos, TInt aLen, MSink& aSink)
		{
		TBuf8<1024> piece;
		while (aLen > 0)
			{
			const TInt n = Min(aLen, 1024);
			piece.SetLength(0);
			for (TInt i = 0; i < n; ++i)
				{
				const TInt c = iFile->At(aPos + i);
				if (c < 0)
					return KErrEof;
				piece.Append((TUint8)c);
				}
			const TInt err = aSink.Put(piece.Ptr(), n);
			if (err == KErrEof || err == KErrOverflow)
				return KErrNone;
			if (err)
				return err;
			aPos += n;
			aLen -= n;
			}
		return KErrNone;
		}

	// the first filter of the stream (its name), and its predictor's parameters
	void FilterL(const TDesC8& aDict, TPtrC8& aFilter, TInt& aFilters, TInt aParms[4])
		{
		aFilter.Set(KNullDesC8);
		aFilters = 0;
		aParms[0] = 1; aParms[1] = 1; aParms[2] = 8; aParms[3] = 1;
		TPtrC8 v;
		if (DictGet(aDict, _L8("Filter"), v))
			{
			if (IsArray(v))
				{
				TInt p = 0;
				TPtrC8 item;
				while (ArrayNext(v, p, item))
					{
					if (!aFilters)
						aFilter.Set(AsName(item));
					++aFilters;
					}
				}
			else
				{
				aFilter.Set(AsName(v));
				aFilters = aFilter.Length() ? 1 : 0;
				}
			}
		TPtrC8 parms;
		if (DictGet(aDict, _L8("DecodeParms"), parms) || DictGet(aDict, _L8("DP"), parms))
			{
			TPtrC8 first(parms);
			if (IsArray(parms))
				{
				TInt p = 0;
				if (!ArrayNext(parms, p, first))
					first.Set(KNullDesC8);
				}
			HBufC8* hold = NULL;
			const TPtrC8 d = ResolveL(first, hold);
			CleanupStack::PushL(hold);
			aParms[0] = IntL(d, _L8("Predictor"), 1);
			aParms[1] = IntL(d, _L8("Colors"), 1);
			aParms[2] = IntL(d, _L8("BitsPerComponent"), 8);
			aParms[3] = IntL(d, _L8("Columns"), 1);
			CleanupStack::PopAndDestroy(hold);
			}
		}

public:
	// the stream's data, decoded (FlateDecode with its predictor, or none), into aSink
	TInt StreamToL(const TDesC8& aDict, TInt aStream, MSink& aSink)
		{
		const TInt len = StreamLengthL(aDict, aStream);
		TPtrC8 filter;
		TInt filters;
		TInt parms[4];
		FilterL(aDict, filter, filters, parms);
		if (filters > 1)
			return KErrNotSupported;
		TPredictSink pred(aSink);
		MSink* top = &aSink;
		if (parms[0] >= 2)
			{
			const TInt err = pred.Init(parms[0], parms[1], parms[2], parms[3]);
			if (err)
				return err;
			top = &pred;
			}
		if (!filters)
			return CopyRaw(aStream, len, *top);
		if (filter == _L8("FlateDecode") || filter == _L8("Fl"))
			return Inflate(*iFile, aStream, len, *top);
		return KErrNotSupported;
		}

private:
	// ---- pages ----
	void CollectPagesL(TInt aNum, TInt aDepth)
		{
		if (aDepth > 32 || iPages.Count() >= KMaxPages)
			return;
		TInt s;
		HBufC8* d = ObjectL(aNum, s);
		if (!d)
			return;
		CleanupStack::PushL(d);
		TPtrC8 kids;
		TPtrC8 type;
		const TBool isPage = DictGet(*d, _L8("Type"), type) && AsName(type) == _L8("Page");
		if (!isPage && DictGet(*d, _L8("Kids"), kids))
			{
			HBufC8* hold = NULL;
			const TPtrC8 arr = ResolveL(kids, hold);
			CleanupStack::PushL(hold);
			TInt p = 0;
			TPtrC8 item;
			while (ArrayNext(arr, p, item))
				{
				TInt k;
				if (AsRef(item, k) && k != aNum)
					CollectPagesL(k, aDepth + 1);
				}
			CleanupStack::PopAndDestroy(hold);
			}
		else
			iPages.AppendL(aNum);
		CleanupStack::PopAndDestroy(d);
		}

	// no page tree: every object of /Type /Page, in the file's order
	void ScanPagesL()
		{
		const TInt count = Min(iXref.Count(), 50000);
		for (TInt i = 1; i < count && iPages.Count() < KMaxPages; ++i)
			{
			if (iXref[i].iType <= 0)
				continue;
			TInt s;
			HBufC8* d = NULL;
			TRAPD(err, d = ObjectL(i, s));
			if (err == KErrNoMemory)
				User::Leave(err);
			if (!d)
				continue;
			TPtrC8 v;
			if (DictGet(*d, _L8("Type"), v) && AsName(v) == _L8("Page"))
				iPages.AppendL(i);
			delete d;
			}
		}

	// ---- content ----
	static TInt HexVal(TInt c)
		{
		return HexDigitVal(c);
		}

	// a string operand's bytes: a literal (its escapes) or a hex string
	static void StringBytes(const TDesC8& s, TBool aHex, TDes8& aOut)
		{
		if (aHex)
			{
			TInt hi = -1;
			for (TInt i = 0; i < s.Length() && aOut.Length() < aOut.MaxLength(); ++i)
				{
				const TInt v = HexVal(s[i]);
				if (v < 0)
					continue;
				if (hi < 0)
					hi = v;
				else
					{
					aOut.Append((TUint8)((hi << 4) | v));
					hi = -1;
					}
				}
			if (hi >= 0 && aOut.Length() < aOut.MaxLength())
				aOut.Append((TUint8)(hi << 4));
			return;
			}
		TInt pos = 0;
		while (pos < s.Length() && aOut.Length() < aOut.MaxLength())
			{
			const TInt c = s[pos++];
			if (c != '\\' || pos >= s.Length())
				{
				aOut.Append((TUint8)c);
				continue;
				}
			const TInt e = s[pos++];
			switch (e)
				{
			case 'n': aOut.Append('\n'); break;
			case 'r': aOut.Append('\r'); break;
			case 't': aOut.Append('\t'); break;
			case 'b': aOut.Append(8); break;
			case 'f': aOut.Append(12); break;
			case '\r': if (pos < s.Length() && s[pos] == '\n') ++pos; break;
			case '\n': break;
			default:
				if (e >= '0' && e <= '7')
					{
					TInt oct = e - '0';
					for (TInt k = 0; k < 2 && pos < s.Length() && s[pos] >= '0' && s[pos] <= '7'; ++k)
						oct = oct * 8 + (s[pos++] - '0');
					aOut.Append((TUint8)(oct & 0xFF));
					}
				else
					aOut.Append((TUint8)e);
				break;
				}
			}
		}

	static TInt ToFix(TReal aV)
		{
		aV *= 64;
		if (aV > 30000000.0) aV = 30000000.0;
		if (aV < -30000000.0) aV = -30000000.0;
		return (TInt)aV;
		}

	// a string drawn: its characters (by the font) as a run of the line, at the place the text matrix says; the
	// text matrix moves past it by the glyphs' widths
	void ShowL(const TDesC8& d, const TOperand& aOp, TTextState& aSt, TDes& aText)
		{
		if (aOp.iLen <= 0)
			return;
		HBufC8* bytes = HBufC8::NewLC(aOp.iLen + 1);
		TPtr8 b = bytes->Des();
		StringBytes(d.Mid(aOp.iPos, aOp.iLen), aOp.iKind == 1, b);
		CPdfFont* f = aSt.iGs.iFont ? aSt.iGs.iFont : iDefaultFont;
		HBufC* chars = HBufC::NewLC(b.Length() * 4 + 8);
		TPtr t = chars->Des();
		const TGState& g = aSt.iGs;
		const TMat m0 = MatMul(aSt.iTm, g.iCtm);
		TInt pos = 0;
		while (pos < b.Length())
			{
			TInt nb;
			const TUint code = f->NextCode(b, pos, nb);
			f->Unicode(code, t);
			const TReal tx = (f->Width(code) / 1000.0 * g.iFs + g.iTc + ((nb == 1 && code == 32) ? g.iTw : 0.0))
				* g.iTh;
			aSt.iTm.iE += tx * aSt.iTm.iA;
			aSt.iTm.iF += tx * aSt.iTm.iB;
			}
		const TMat m1 = MatMul(aSt.iTm, g.iCtm);
		TReal size = 0;
		Math::Sqrt(size, m0.iC * m0.iC + m0.iD * m0.iD);
		size *= g.iFs < 0 ? -g.iFs : g.iFs;
		aSt.iLines->AddL(ToFix(m0.iE), ToFix(m1.iE), ToFix(m0.iF), ToFix(size), f->iEstimate, aSt.iMoved, t, aText);
		aSt.iMoved = EFalse;
		CleanupStack::PopAndDestroy(2, bytes);		// chars, bytes
		}

	// the text matrix moved by aTx (text space) along the line
	static void Advance(TTextState& aSt, TReal aTx)
		{
		aSt.iTm.iE += aTx * aSt.iTm.iA;
		aSt.iTm.iF += aTx * aSt.iTm.iB;
		}

	// Td: the line matrix moved by (aTx, aTy)
	static void MoveLine(TTextState& aSt, TReal aTx, TReal aTy)
		{
		TMat& l = aSt.iTlm;
		l.iE += aTx * l.iA + aTy * l.iC;
		l.iF += aTx * l.iB + aTy * l.iD;
		aSt.iTm = l;
		aSt.iMoved = ETrue;
		}

	static void NextLine(TTextState& aSt)
		{
		const TReal lead = aSt.iGs.iTl != 0 ? aSt.iGs.iTl : (aSt.iGs.iFs != 0 ? aSt.iGs.iFs * 1.2 : 12.0);
		MoveLine(aSt, 0, -lead);
		}

	void ContentL(const TDesC8& d, const TDesC8& aRes, TTextState& aSt, TDes& aText,
			RPointerArray<CPdfImage>& aImages, TInt aDepth)
		{
		RArray<TOperand> ops;
		CleanupClosePushL(ops);
		const TInt n = d.Length();
		TInt nums[6];
		TInt nnum = 0;
		TPtrC8 name;
		TInt arrDepth = 0;
		TInt p = 0;
		while (p < n)
			{
			const TInt c = d[p];
			if (IsWs(c))
				{
				++p;
				continue;
				}
			if (c == '%')
				{
				while (p < n && d[p] != '\n' && d[p] != '\r') ++p;
				continue;
				}
			if (c == '(' || (c == '<' && !(p + 1 < n && d[p + 1] == '<')))
				{
				const TInt e = SkipValue(d, p, ETrue);
				TOperand o = { p + 1, Max(0, e - p - 2), 0, c == '(' ? 0 : 1 };
				if (ops.Count() < 8192)
					ops.AppendL(o);
				p = e;
				continue;
				}
			if (c == '<')
				{
				p = SkipValue(d, p, ETrue);		// a dictionary (BDC's properties)
				continue;
				}
			if (c == '[')
				{
				++arrDepth;
				++p;
				continue;
				}
			if (c == ']')
				{
				if (arrDepth > 0) --arrDepth;
				++p;
				continue;
				}
			if (c == '/')
				{
				TInt e = p + 1;
				while (e < n && IsRegular(d[e])) ++e;
				name.Set(d.Mid(p + 1, e - p - 1));
				p = e;
				continue;
				}
			if (!IsRegular(c))
				{
				++p;
				continue;
				}
			const TInt s = p;
			while (p < n && IsRegular(d[p])) ++p;
			const TPtrC8 tok(d.Mid(s, p - s));
			const TInt t0 = tok[0];
			if (IsDigit(t0) || t0 == '-' || t0 == '+' || t0 == '.')
				{
				const TInt v = ToNum100(tok);
				if (arrDepth > 0)
					{
					TOperand o = { 0, 0, v, 2 };
					if (ops.Count() < 8192)
						ops.AppendL(o);
					}
				else
					{
					if (nnum == 6)
						{
						Mem::Move(nums, nums + 1, 5 * sizeof(TInt));
						nnum = 5;
						}
					nums[nnum++] = v;
					}
				continue;
				}
			// an operator
			TGState& g = aSt.iGs;
			const TInt last = ops.Count() - 1;
			if (tok == _L8("Tj"))
				{
				if (last >= 0 && ops[last].iKind != 2)
					ShowL(d, ops[last], aSt, aText);
				}
			else if (tok == _L8("TJ"))
				{
				for (TInt i = 0; i < ops.Count(); ++i)
					{
					if (ops[i].iKind == 2)
						Advance(aSt, -ops[i].iNum / 100000.0 * g.iFs * g.iTh);
					else
						ShowL(d, ops[i], aSt, aText);
					}
				}
			else if (tok == _L8("'") || tok == _L8("\""))
				{
				if (tok == _L8("\"") && nnum >= 2)
					{
					g.iTw = nums[nnum - 2] / 100.0;
					g.iTc = nums[nnum - 1] / 100.0;
					}
				NextLine(aSt);
				if (last >= 0 && ops[last].iKind != 2)
					ShowL(d, ops[last], aSt, aText);
				}
			else if (tok == _L8("BT"))
				{
				aSt.iInText = ETrue;
				MatIdentity(aSt.iTm);
				MatIdentity(aSt.iTlm);
				aSt.iMoved = ETrue;
				}
			else if (tok == _L8("ET"))
				aSt.iInText = EFalse;
			else if ((tok == _L8("Td") || tok == _L8("TD")) && nnum >= 2)
				{
				const TReal tx = nums[nnum - 2] / 100.0, ty = nums[nnum - 1] / 100.0;
				if (tok == _L8("TD"))
					g.iTl = -ty;
				MoveLine(aSt, tx, ty);
				}
			else if (tok == _L8("Tm") && nnum >= 6)
				{
				TMat m = { nums[0] / 100.0, nums[1] / 100.0, nums[2] / 100.0, nums[3] / 100.0, nums[4] / 100.0,
					nums[5] / 100.0 };
				aSt.iTm = m;
				aSt.iTlm = m;
				aSt.iMoved = ETrue;
				}
			else if (tok == _L8("T*"))
				NextLine(aSt);
			else if (tok == _L8("TL") && nnum >= 1)
				g.iTl = nums[nnum - 1] / 100.0;
			else if (tok == _L8("Tc") && nnum >= 1)
				g.iTc = nums[nnum - 1] / 100.0;
			else if (tok == _L8("Tw") && nnum >= 1)
				g.iTw = nums[nnum - 1] / 100.0;
			else if (tok == _L8("Tz") && nnum >= 1)
				g.iTh = nums[nnum - 1] / 10000.0;
			else if (tok == _L8("Ts") && nnum >= 1)
				g.iRise = nums[nnum - 1] / 100.0;
			else if (tok == _L8("Tf") && nnum >= 1)
				{
				g.iFs = nums[nnum - 1] / 100.0;
				CPdfFont* f = NULL;
				TRAPD(err, f = FontL(name, aRes));
				if (err == KErrNoMemory)
					User::Leave(err);
				g.iFont = f;
				}
			else if (tok == _L8("q"))
				{
				if (aSt.iDepth < KGStack)
					aSt.iStack[aSt.iDepth] = g;
				++aSt.iDepth;
				}
			else if (tok == _L8("Q"))
				{
				if (aSt.iDepth > 0)
					{
					--aSt.iDepth;
					if (aSt.iDepth < KGStack)
						g = aSt.iStack[aSt.iDepth];
					}
				}
			else if (tok == _L8("cm") && nnum >= 6)
				{
				const TMat m = { nums[0] / 100.0, nums[1] / 100.0, nums[2] / 100.0, nums[3] / 100.0, nums[4] / 100.0,
					nums[5] / 100.0 };
				g.iCtm = MatMul(m, g.iCtm);
				}
			else if (tok == _L8("Do") && name.Length())
				XObjectL(name, aRes, aSt, aText, aImages, aDepth);
			else if (tok == _L8("BI"))
				{
				// an inline image: past its data, to "EI"
				while (p + 1 < n && !(d[p] == 'I' && d[p - 1] == 'D' && IsWs(d[p + 1]) && IsWs(d[p - 2])))
					++p;
				p += 2;
				while (p + 2 < n && !(d[p] == 'E' && d[p + 1] == 'I' && IsWs(d[p - 1])
						&& (p + 2 >= n || !IsRegular(d[p + 2]))))
					++p;
				p += 2;
				}
			ops.Reset();
			nnum = 0;
			arrDepth = 0;
			name.Set(KNullDesC8);
			}
		CleanupStack::PopAndDestroy(&ops);
		}

	// ---- fonts ----
	// the font /aName of the resources: from the cache, or read
	CPdfFont* FontL(const TDesC8& aName, const TDesC8& aRes)
		{
		TPtrC8 fv;
		if (!aName.Length() || !DictGet(aRes, _L8("Font"), fv))
			return NULL;
		HBufC8* hold = NULL;
		const TPtrC8 fonts = ResolveL(fv, hold);
		CleanupStack::PushL(hold);
		TPtrC8 ent;
		CPdfFont* font = NULL;
		if (DictGet(fonts, aName, ent))
			{
			TInt num;
			if (AsRef(ent, num))
				{
				for (TInt i = 0; i < iFonts.Count() && !font; ++i)
					if (iFonts[i]->iObj == num)
						font = iFonts[i];
				if (!font)
					{
					TInt s;
					HBufC8* obj = ObjectL(num, s);
					if (obj)
						{
						CleanupStack::PushL(obj);
						font = LoadFontL(*obj);
						font->iObj = num;
						CleanupStack::PopAndDestroy(obj);
						}
					}
				}
			else
				font = LoadFontL(ent);
			}
		CleanupStack::PopAndDestroy(hold);
		return font;
		}

	// a Type0 font's /W: "c [w1 w2 ...]" and "c1 c2 w"
	static void CidWidthsL(CPdfFont& aFont, const TDesC8& aW)
		{
		TInt ap = 0;
		TPtrC8 a, b, w;
		while (ArrayNext(aW, ap, a))
			{
			const TInt c1 = ToInt(a);
			if (!ArrayNext(aW, ap, b))
				break;
			if (IsArray(b))
				{
				TInt bp = 0;
				TInt c = c1;
				TPtrC8 it;
				while (ArrayNext(b, bp, it))
					{
					aFont.AddWidthL(c, c, ToNum100(it) / 100);
					++c;
					}
				}
			else
				{
				if (!ArrayNext(aW, ap, w))
					break;
				aFont.AddWidthL(c1, ToInt(b), ToNum100(w) / 100);
				}
			}
		}

	// a font's dictionary to a CPdfFont, kept in iFonts
	CPdfFont* LoadFontL(const TDesC8& aDict)
		{
		CPdfFont* f = new (ELeave) CPdfFont;
		CleanupStack::PushL(f);
		TPtrC8 v;
		const TPtrC8 sub = DictGet(aDict, _L8("Subtype"), v) ? AsName(v) : TPtrC8();
		TBool spacesFromMap = EFalse;
		if (sub == _L8("Type0"))
			{
			f->iCid = ETrue;
			if (DictGet(aDict, _L8("Encoding"), v))
				{
				const TPtrC8 enc = AsName(v);
				if (enc.Length())
					{
					if (enc.Find(_L8("UCS2")) >= 0 || enc.Find(_L8("UTF16")) >= 0)
						f->iUcs2 = ETrue;
					else if (enc != _L8("Identity-H") && enc != _L8("Identity-V"))
						spacesFromMap = ETrue;
					}
				else
					{
					// an embedded CMap: its code spaces
					HBufC8* h = NULL;
					TInt s = -1;
					ResolveL(v, h, &s);
					CleanupStack::PushL(h);
					if (h && s >= 0)
						{
						TMemSink mem(256 * 1024);
						StreamToL(*h, s, mem);
						f->ParseCMapL(mem.iBuf, EFalse, ETrue);
						}
					CleanupStack::PopAndDestroy(h);
					}
				}
			if (DictGet(aDict, _L8("DescendantFonts"), v))
				{
				HBufC8* ah = NULL;
				const TPtrC8 arr = ResolveL(v, ah);
				CleanupStack::PushL(ah);
				TPtrC8 first(arr);
				TInt ap = 0;
				if (IsArray(arr) && !ArrayNext(arr, ap, first))
					first.Set(KNullDesC8);
				HBufC8* dh = NULL;
				const TPtrC8 desc = ResolveL(first, dh);
				CleanupStack::PushL(dh);
				f->iDW = IntL(desc, _L8("DW"), 1000);
				TPtrC8 wv;
				if (DictGet(desc, _L8("W"), wv))
					{
					HBufC8* wh = NULL;
					const TPtrC8 w = ResolveL(wv, wh);
					CleanupStack::PushL(wh);
					CidWidthsL(*f, w);
					CleanupStack::PopAndDestroy(wh);
					}
				CleanupStack::PopAndDestroy(2, ah);		// dh, ah
				}
			}
		else
			{
			// a simple font: one byte a glyph
			f->SetBase(CPdfFont::EWinAnsi);
			const TInt first = IntL(aDict, _L8("FirstChar"), 0);
			TPtrC8 wv;
			if (sub != _L8("Type3") && DictGet(aDict, _L8("Widths"), wv))
				{
				HBufC8* wh = NULL;
				const TPtrC8 w = ResolveL(wv, wh);
				CleanupStack::PushL(wh);
				TInt ap = 0, code = first;
				TPtrC8 it;
				while (ArrayNext(w, ap, it) && code < 256)
					{
					f->AddWidthL(code, code, ToNum100(it) / 100);
					++code;
					}
				CleanupStack::PopAndDestroy(wh);
				}
			else
				f->iEstimate = ETrue;
			if (DictGet(aDict, _L8("Encoding"), v))
				{
				HBufC8* eh = NULL;
				const TPtrC8 enc = ResolveL(v, eh);
				CleanupStack::PushL(eh);
				TPtrC8 base(AsName(enc));
				TPtrC8 diffs;
				TBool hasDiffs = EFalse;
				if (!base.Length())
					{
					TPtrC8 bv;
					if (DictGet(enc, _L8("BaseEncoding"), bv))
						base.Set(AsName(bv));
					hasDiffs = DictGet(enc, _L8("Differences"), diffs);
					}
				if (base == _L8("MacRomanEncoding"))
					f->SetBase(CPdfFont::EMacRoman);
				else if (base == _L8("StandardEncoding"))
					f->SetBase(CPdfFont::EStandard);
				if (hasDiffs)
					{
					HBufC8* dh = NULL;
					const TPtrC8 da = ResolveL(diffs, dh);
					CleanupStack::PushL(dh);
					TInt ap = 0, code = 0;
					TPtrC8 item;
					while (ArrayNext(da, ap, item))
						{
						const TPtrC8 nm(AsName(item));
						if (nm.Length())
							f->SetNameL(code++, nm);
						else
							code = ToInt(item);
						}
					CleanupStack::PopAndDestroy(dh);
					}
				CleanupStack::PopAndDestroy(eh);
				}
			}
		if (DictGet(aDict, _L8("ToUnicode"), v))
			{
			HBufC8* th = NULL;
			TInt s = -1;
			ResolveL(v, th, &s);
			CleanupStack::PushL(th);
			if (th && s >= 0)
				{
				TMemSink mem(KMaxContent);
				StreamToL(*th, s, mem);
				f->ParseCMapL(mem.iBuf, ETrue, spacesFromMap);
				}
			CleanupStack::PopAndDestroy(th);
			}
		f->DoneL();
		iFonts.AppendL(f);
		CleanupStack::Pop(f);
		return f;
		}

	// the fonts of inline dictionaries (not kept between pages)
	void DropInlineFonts()
		{
		for (TInt i = iFonts.Count() - 1; i >= 0; --i)
			if (iFonts[i]->iObj < 0)
				{
				delete iFonts[i];
				iFonts.Remove(i);
				}
		}

	void XObjectL(const TDesC8& aName, const TDesC8& aRes, TTextState& aSt, TDes& aText,
			RPointerArray<CPdfImage>& aImages, TInt aDepth)
		{
		TPtrC8 v;
		if (!DictGet(aRes, _L8("XObject"), v))
			return;
		HBufC8* hold = NULL;
		const TPtrC8 xo = ResolveL(v, hold);
		CleanupStack::PushL(hold);
		TPtrC8 ref;
		TInt num;
		if (!DictGet(xo, aName, ref) || !AsRef(ref, num))
			{
			CleanupStack::PopAndDestroy(hold);
			return;
			}
		CleanupStack::PopAndDestroy(hold);
		TInt s;
		HBufC8* obj = ObjectL(num, s);
		if (!obj)
			return;
		CleanupStack::PushL(obj);
		TPtrC8 sub;
		DictGet(*obj, _L8("Subtype"), sub);
		if (AsName(sub) == _L8("Image") && s >= 0)
			{
			aSt.iLines->FlushL(aText);		// the text before it, then the image
			CleanupStack::Pop(obj);
			ImageL(num, obj, s, aText, aImages);		// takes obj
			return;
			}
		if (AsName(sub) == _L8("Form") && s >= 0 && aDepth < 4)
			{
			TMemSink content(KMaxContent);
			StreamToL(*obj, s, content);
			HBufC8* resHold = NULL;
			TPtrC8 res(aRes);
			TPtrC8 rv;
			if (DictGet(*obj, _L8("Resources"), rv))
				{
				res.Set(ResolveL(rv, resHold));
				if (!res.Length())
					res.Set(aRes);
				}
			CleanupStack::PushL(resHold);
			// the form's own graphics state: its /Matrix on the current one, all of it back after
			const TGState saved = aSt.iGs;
			const TInt depth = aSt.iDepth;
			TPtrC8 mv;
			if (DictGet(*obj, _L8("Matrix"), mv))
				{
				TReal m[6] = { 1, 0, 0, 1, 0, 0 };
				TInt ap = 0, k = 0;
				TPtrC8 it;
				while (k < 6 && ArrayNext(mv, ap, it))
					m[k++] = ToNum100(it) / 100.0;
				const TMat fm = { m[0], m[1], m[2], m[3], m[4], m[5] };
				aSt.iGs.iCtm = MatMul(fm, aSt.iGs.iCtm);
				}
			TRAPD(err, ContentL(content.iBuf, res, aSt, aText, aImages, aDepth + 1));
			aSt.iGs = saved;
			aSt.iDepth = depth;
			User::LeaveIfError(err);
			CleanupStack::PopAndDestroy(resHold);
			}
		CleanupStack::PopAndDestroy(obj);
		}

	// an image XObject (aDict, which it takes): what it is, and its place in the text
	void ImageL(TInt aNum, HBufC8* aDict, TInt aStream, TDes& aText, RPointerArray<CPdfImage>& aImages)
		{
		CleanupStack::PushL(aDict);
		for (TInt i = 0; i < aImages.Count(); ++i)
			if (aImages[i]->iObj == aNum)
				{
				CleanupStack::PopAndDestroy(aDict);		// shown once a page (a tiled background)
				return;
				}
		const TInt w = IntL(*aDict, _L8("Width"), 0);
		const TInt h = IntL(*aDict, _L8("Height"), 0);
		TPtrC8 v;
		const TBool mask = DictGet(*aDict, _L8("ImageMask"), v) && SkipWs(v, 0) < v.Length() && v[SkipWs(v, 0)] == 't';
		if (w <= 0 || h <= 0 || (w < 8 && h < 8) || mask || aImages.Count() >= KMaxImages
				|| aText.Length() > aText.MaxLength() - 8)
			{
			CleanupStack::PopAndDestroy(aDict);
			return;
			}
		CPdfImage* img = new (ELeave) CPdfImage;
		CleanupStack::Pop(aDict);
		img->iDict = aDict;
		CleanupStack::PushL(img);
		img->iObj = aNum;
		img->iStream = aStream;
		img->iWidth = w;
		img->iHeight = h;
		img->iLength = StreamLengthL(*aDict, aStream);
		TPtrC8 filter;
		TInt filters;
		TInt parms[4];
		FilterL(*aDict, filter, filters, parms);
		img->iPredictor = parms[0];
		img->iPColors = parms[1];
		img->iPBpc = parms[2];
		img->iPColumns = parms[3];
		img->iKind = CPdfImage::EUnsupported;
		if (filters == 1 && (filter == _L8("DCTDecode") || filter == _L8("DCT")))
			img->iKind = CPdfImage::EJpeg;
		else if (filters == 0 || (filters == 1 && (filter == _L8("FlateDecode") || filter == _L8("Fl"))))
			{
			img->iFlate = filters == 1;
			img->iBpc = IntL(*aDict, _L8("BitsPerComponent"), 8);
			if (ColourSpaceL(*aDict, *img) && (img->iBpc == 1 || img->iBpc == 2 || img->iBpc == 4 || img->iBpc == 8
					|| img->iBpc == 16) && !(img->iPalette && img->iBpc == 16))
				img->iKind = CPdfImage::ESamples;
			}
		aImages.AppendL(img);
		CleanupStack::Pop(img);
		const TInt len = aText.Length();
		if (len && aText[len - 1] != '\n')
			aText.Append('\n');
		aText.Append(TChar(0xFFFC));
		aText.Append(TChar(0xE000 + aImages.Count() - 1));
		aText.Append('\n');
		}

	// the image's colour space: components, a palette, inverted grey. EFalse: not one of these
	TBool ColourSpaceL(const TDesC8& aDict, CPdfImage& aImg)
		{
		TPtrC8 v;
		if (!DictGet(aDict, _L8("ColorSpace"), v))
			return EFalse;
		HBufC8* hold = NULL;
		const TPtrC8 cs = ResolveL(v, hold);
		CleanupStack::PushL(hold);
		TSpace sp = { 0, EFalse, NULL };
		const TBool ok = SpaceL(cs, sp, ETrue);
		CleanupStack::PopAndDestroy(hold);
		aImg.iComps = sp.iComps;
		aImg.iInvert = sp.iInvert;
		aImg.iPalette = sp.iPalette;
		// /Decode [1 0]: grey inverted
		TPtrC8 dec;
		if (ok && aImg.iComps == 1 && !aImg.iPalette && DictGet(aDict, _L8("Decode"), dec))
			{
			TInt p = 0;
			TPtrC8 first;
			if (ArrayNext(dec, p, first) && ToInt(first) == 1)
				aImg.iInvert = !aImg.iInvert;
			}
		return ok;
		}

	TBool SpaceL(const TDesC8& aCs, TSpace& aImg, TBool aIndexedAllowed)
		{
		TPtrC8 nm = AsName(aCs);
		TPtrC8 arg;
		TInt ap = 0;
		if (IsArray(aCs))
			{
			TPtrC8 first;
			if (!ArrayNext(aCs, ap, first))
				return EFalse;
			nm.Set(AsName(first));
			}
		if (nm == _L8("DeviceGray") || nm == _L8("CalGray") || nm == _L8("G"))
			{
			aImg.iComps = 1;
			return ETrue;
			}
		if (nm == _L8("DeviceRGB") || nm == _L8("CalRGB") || nm == _L8("RGB"))
			{
			aImg.iComps = 3;
			return ETrue;
			}
		if (nm == _L8("DeviceCMYK") || nm == _L8("CMYK"))
			{
			aImg.iComps = 4;
			return ETrue;
			}
		if (nm == _L8("ICCBased") && ArrayNext(aCs, ap, arg))
			{
			HBufC8* hold = NULL;
			const TPtrC8 icc = ResolveL(arg, hold);
			const TInt n = IntL(icc, _L8("N"), 3);
			delete hold;
			aImg.iComps = n;
			return n == 1 || n == 3 || n == 4;
			}
		if (nm == _L8("Separation") || nm == _L8("DeviceN"))
			{
			aImg.iComps = 1;
			aImg.iInvert = ETrue;		// a tint of 1 is the full ink
			return nm == _L8("Separation");
			}
		if ((nm == _L8("Indexed") || nm == _L8("I")) && aIndexedAllowed)
			{
			TPtrC8 base, hival, lookup;
			if (!ArrayNext(aCs, ap, base) || !ArrayNext(aCs, ap, hival) || !ArrayNext(aCs, ap, lookup))
				return EFalse;
			HBufC8* bh = NULL;
			const TPtrC8 b = ResolveL(base, bh);
			CleanupStack::PushL(bh);
			TSpace baseImg = { 0, EFalse, NULL };
			const TBool ok = SpaceL(b, baseImg, EFalse);
			CleanupStack::PopAndDestroy(bh);
			if (!ok || baseImg.iInvert)
				return EFalse;
			const TInt colours = ToInt(hival) + 1;
			// the lookup table: a string, a hex string or a stream
			HBufC8* table = NULL;
			TInt ls = -1;
			HBufC8* lh = NULL;
			const TPtrC8 l = ResolveL(lookup, lh, &ls);
			CleanupStack::PushL(lh);
			if (ls >= 0 && lh)
				{
				TMemSink mem(colours * 4 + 16);
				StreamToL(*lh, ls, mem);
				table = mem.TakeL();
				}
			else
				{
				const TInt i = SkipWs(l, 0);
				table = HBufC8::NewL(colours * 4 + 4);
				TPtr8 t = table->Des();
				if (i < l.Length() && l[i] == '(')
					{
					const TInt e = SkipValue(l, i, ETrue);
					for (TInt k = i + 1; k < e - 1 && t.Length() < t.MaxLength(); ++k)
						{
						TInt ch = l[k];
						if (ch == '\\' && k + 1 < e - 1)
							{
							ch = l[++k];
							if (ch >= '0' && ch <= '7')
								{
								TInt oct = ch - '0';
								for (TInt m = 0; m < 2 && k + 1 < e - 1 && l[k + 1] >= '0' && l[k + 1] <= '7'; ++m)
									oct = oct * 8 + (l[++k] - '0');
								ch = oct & 0xFF;
								}
							else if (ch == 'n') ch = '\n';
							else if (ch == 'r') ch = '\r';
							else if (ch == 't') ch = '\t';
							else if (ch == 'b') ch = '\b';
							else if (ch == 'f') ch = '\f';
							}
						t.Append((TUint8)ch);
						}
					}
				else if (i < l.Length() && l[i] == '<')
					{
					TInt hi = -1;
					for (TInt k = i + 1; k < l.Length() && l[k] != '>' && t.Length() < t.MaxLength(); ++k)
						{
						const TInt hv = HexVal(l[k]);
						if (hv < 0) continue;
						if (hi < 0) hi = hv;
						else
							{
							t.Append((TUint8)((hi << 4) | hv));
							hi = -1;
							}
						}
					}
				}
			CleanupStack::PopAndDestroy(lh);
			CleanupStack::PushL(table);
			// to RGB triplets
			HBufC8* pal = HBufC8::NewL(256 * 3);
			TPtr8 pp = pal->Des();
			const TDesC8& src = *table;
			for (TInt k = 0; k < 256; ++k)
				{
				TInt r = 0, g = 0, bl = 0;
				const TInt at = k * baseImg.iComps;
				if (k < colours && at + baseImg.iComps <= src.Length())
					{
					if (baseImg.iComps == 1)
						r = g = bl = src[at];
					else if (baseImg.iComps == 3)
						{
						r = src[at];
						g = src[at + 1];
						bl = src[at + 2];
						}
					else
						{
						r = 255 - Min(255, src[at] + src[at + 3]);
						g = 255 - Min(255, src[at + 1] + src[at + 3]);
						bl = 255 - Min(255, src[at + 2] + src[at + 3]);
						}
					}
				pp.Append((TUint8)r);
				pp.Append((TUint8)g);
				pp.Append((TUint8)bl);
				}
			CleanupStack::PopAndDestroy(table);
			delete aImg.iPalette;
			aImg.iPalette = pal;
			aImg.iComps = 1;
			return ETrue;
			}
		return EFalse;
		}

	CPdfFile* iFile;
	TOpenError iError;
	RArray<TXref> iXref;
	HBufC8* iTrailer;
	TBool iRebuilt;
	RArray<TInt> iPages;
	TInt iDepth;
	// the object stream read last
	TInt iStmNum;
	HBufC8* iStmData;
	TInt iStmFirst;
	RArray<TInt> iStmIndex;		// number, offset
	// the fonts read (by object number; the pages share them), and the one for text with no font
	RPointerArray<CPdfFont> iFonts;
	CPdfFont* iDefaultFont;
	};
}	// namespace FpPdf

#endif
