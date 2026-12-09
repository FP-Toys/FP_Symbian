// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpjinstall.cpp -- fpinstall's MIDlet suites: a Java game or application (.jar, or a .jad beside its .jar), opened
// in fpfiles, becomes one or more entries in fphome's menu, which runs them with fpjava (phoneME, docs/j2me.md).
//
// Why (2026-11-30, the user's request: MIDlet games): phoneME's own installer (com.sun.midp.installer) keeps its suite
// store in the Java home on C:, which the Nokia 215 empties at every start, and asks its questions on LCDUI screens.
// This one is native and quick, and keeps everything on the memory card:
//   1. the attributes: the jar's META-INF/MANIFEST.MF (the zip's central directory, then the entry, stored or
//      deflated: ezlib with a raw window), and over them a .jad's (a .jad's attributes take precedence, MIDP 2.0)
//   2. the suite's folder: <drive>:\fpjava\<CRC-32 of MIDlet-Name and MIDlet-Vendor, 8 hex digits>\, so installing a
//      suite again replaces it and keeps its record stores (home\)
//   3. in it: app.jar (a copy), app.jad (all the attributes, UTF-8: phoneME's CldcMIDletSuiteLoader reads an internal
//      suite's application properties from the .jad named after its class, so getAppProperty works),
//      midlets.txt (UTF-16: the suite's name, then "name<TAB>class<TAB>icon" for each MIDlet-<n>, for fphome) and
//      home\ (the suite's Java home: its record stores)
// fphome starts a MIDlet as
//   fpjava.exe -home <folder>/home -1 <class> <folder>/app.jad -classpathext <folder>/app.jar
// No signature or permission check (the user's rule, as for .sis). Loops that GCC would turn into memcpy, memset or
// strlen are avoided (no DLL here exports them).
#include "fpjinstall.h"
#include "../common/fptext.h"	// FPTXT: the texts in Hebrew with the device language Hebrew
#include <e32debug.h>
#include <ezdecompressor.h>
#include <ezbufman.h>
#include <ezstream.h>

namespace
{
const TInt KMaxAttributes = 64 * 1024;		// a manifest or a .jad, at most
const TInt KMaxCentral = 1024 * 1024;		// the jar's central directory, at most
const TUint32 KZipEnd = 0x06054B50, KZipCentral = 0x02014B50, KZipLocal = 0x04034B50;
const TInt KRawDeflate = -15;				// zlib: a negative window, no zlib header (zip's method 8)
_LIT8(KManifestName, "META-INF/MANIFEST.MF");
const TInt KMaxIcon = 256 * 1024;			// a MIDlet's icon (a PNG of a few KB)
_LIT(KFolder, "\\fpjava\\");

inline TUint U16(const TUint8* aP)
	{
	return aP[0] | (aP[1] << 8);
	}

inline TUint32 U32(const TUint8* aP)
	{
	return aP[0] | (aP[1] << 8) | (aP[2] << 16) | (TUint32(aP[3]) << 24);
	}

// UTF-8 -> text (a sequence that does not decode, or a character beyond the BMP, becomes '?')
void FromUtf8(const TDesC8& aIn, TDes& aOut)
	{
	aOut.Zero();
	for (TInt i = 0; i < aIn.Length() && aOut.Length() < aOut.MaxLength(); )
		{
		TUint c = aIn[i++];
		TInt more = 0;
		if (c >= 0xF0)
			{
			c &= 0x07;
			more = 3;
			}
		else if (c >= 0xE0)
			{
			c &= 0x0F;
			more = 2;
			}
		else if (c >= 0xC0)
			{
			c &= 0x1F;
			more = 1;
			}
		else if (c >= 0x80)
			c = '?';
		for (; more > 0 && i < aIn.Length(); --more)
			c = (c << 6) | (aIn[i++] & 0x3F);
		aOut.Append(TChar(c > 0xFFFF || more > 0 ? '?' : c));
		}
	}

// all of a zip entry's deflated data in one buffer, into one buffer
class TInflateAll : public MEZBufferManager
	{
public:
	TInflateAll(const TDesC8& aIn, TDes8& aOut) : iIn(aIn), iOut(aOut), iDone(0) {}
	void InitializeL(CEZZStream& aZ)
		{
		aZ.SetInput(iIn);
		aZ.SetOutput(iOut);
		}
	void NeedInputL(CEZZStream&)
		{
		User::Leave(KErrCorrupt);			// the stream goes on past its data
		}
	void NeedOutputL(CEZZStream&)
		{
		User::Leave(KErrOverflow);			// bigger than the central directory says
		}
	void FinalizeL(CEZZStream& aZ)
		{
		iDone = aZ.OutputDescriptor().Length();
		}
	TInt Done() const { return iDone; }
private:
	const TDesC8& iIn;
	TDes8& iOut;
	TInt iDone;
	};

// a suite's attributes, in the order they came; a later Set of the same key replaces the value
class CAttributes : public CBase
	{
public:
	~CAttributes()
		{
		for (TInt i = 0; i < iKeys.Count(); ++i)
			{
			delete iKeys[i];
			delete iValues[i];
			}
		iKeys.Close();
		iValues.Close();
		}

	void SetL(const TDesC8& aKey, const TDesC8& aValue)
		{
		HBufC8* value = aValue.AllocLC();
		for (TInt i = 0; i < iKeys.Count(); ++i)
			if (*iKeys[i] == aKey)
				{
				CleanupStack::Pop(value);
				delete iValues[i];
				iValues[i] = value;
				return;
				}
		HBufC8* key = aKey.AllocLC();
		iKeys.AppendL(key);
		TRAPD(r, iValues.AppendL(value));
		if (r != KErrNone)
			{
			iKeys.Remove(iKeys.Count() - 1);
			User::Leave(r);
			}
		CleanupStack::Pop(2, value);
		}

	TPtrC8 Get(const TDesC8& aKey) const
		{
		for (TInt i = 0; i < iKeys.Count(); ++i)
			if (*iKeys[i] == aKey)
				return *iValues[i];
		return TPtrC8();
		}

	// "Key: value" lines (a manifest's line that starts with a space goes on with the line before)
	void ParseL(const TDesC8& aText)
		{
		TPtrC8 text(aText);
		if (text.Length() >= 3 && text[0] == 0xEF && text[1] == 0xBB && text[2] == 0xBF)
			text.Set(text.Mid(3));					// a UTF-8 byte order mark
		HBufC8* key = NULL;
		RBuf8 value;
		CleanupClosePushL(value);
		value.CreateL(256);
		while (text.Length())
			{
			TInt end = 0;
			while (end < text.Length() && text[end] != '\n' && text[end] != '\r')
				++end;
			TPtrC8 line(text.Left(end));
			if (end < text.Length() && text[end] == '\r')
				++end;
			if (end < text.Length() && text[end] == '\n')
				++end;
			text.Set(text.Mid(end));
			if (line.Length() && line[0] == ' ' && key)
				{
				AppendL(value, line.Mid(1));
				continue;
				}
			if (key)
				{
				SetL(*key, value);
				delete key;
				key = NULL;
				}
			const TInt colon = line.Locate(':');
			if (colon <= 0)
				continue;
			TPtrC8 k(line.Left(colon));
			TPtrC8 v(line.Mid(colon + 1));
			key = Trim(k).AllocL();
			value.Zero();
			AppendL(value, Trim(v));
			}
		if (key)
			{
			TRAPD(r, SetL(*key, value));
			delete key;
			User::LeaveIfError(r);
			}
		CleanupStack::PopAndDestroy(&value);
		}

	// the attributes as a .jad (UTF-8, "Key: value" lines)
	void WriteL(RFs& aFs, const TDesC& aName) const
		{
		RFile f;
		User::LeaveIfError(f.Replace(aFs, aName, EFileWrite));
		CleanupClosePushL(f);
		for (TInt i = 0; i < iKeys.Count(); ++i)
			{
			User::LeaveIfError(f.Write(*iKeys[i]));
			User::LeaveIfError(f.Write(_L8(": ")));
			User::LeaveIfError(f.Write(*iValues[i]));
			User::LeaveIfError(f.Write(_L8("\r\n")));
			}
		User::LeaveIfError(f.Flush());
		CleanupStack::PopAndDestroy(&f);
		}

private:
	static TPtrC8 Trim(const TDesC8& aIn)
		{
		TInt from = 0, to = aIn.Length();
		while (from < to && (aIn[from] == ' ' || aIn[from] == '\t'))
			++from;
		while (to > from && (aIn[to - 1] == ' ' || aIn[to - 1] == '\t'))
			--to;
		return aIn.Mid(from, to - from);
		}

	static void AppendL(RBuf8& aTo, const TDesC8& aMore)
		{
		if (aTo.Length() + aMore.Length() > aTo.MaxLength())
			aTo.ReAllocL(aTo.Length() + aMore.Length() + 256);
		aTo.Append(aMore);
		}

	RPointerArray<HBufC8> iKeys;
	RPointerArray<HBufC8> iValues;
	};

// a whole small file
HBufC8* ReadFileLC(RFs& aFs, const TDesC& aName, TInt aMax)
	{
	RFile f;
	User::LeaveIfError(f.Open(aFs, aName, EFileRead | EFileShareReadersOnly));
	CleanupClosePushL(f);
	TInt size;
	User::LeaveIfError(f.Size(size));
	if (size > aMax)
		User::Leave(KErrTooBig);
	HBufC8* b = HBufC8::NewL(size);
	CleanupStack::PushL(b);
	TPtr8 p = b->Des();
	User::LeaveIfError(f.Read(p, size));
	CleanupStack::Pop(b);
	CleanupStack::PopAndDestroy(&f);
	CleanupStack::PushL(b);
	return b;
	}

// an entry of the jar (the manifest, a MIDlet's icon), stored or deflated, of at most aMax bytes; NULL (on the
// cleanup stack) when the jar has none
HBufC8* ReadEntryLC(RFs& aFs, const TDesC& aJar, const TDesC8& aEntry, TInt aMax)
	{
	RFile f;
	User::LeaveIfError(f.Open(aFs, aJar, EFileRead | EFileShareReadersOnly));
	CleanupClosePushL(f);
	TInt size;
	User::LeaveIfError(f.Size(size));
	// the end of the central directory: in the last 64 KB + 22 bytes (its comment is 64 KB at most)
	const TInt tail = Min(size, 22 + 0xFFFF);
	HBufC8* t = HBufC8::NewLC(tail);
	TPtr8 tp = t->Des();
	User::LeaveIfError(f.Read(size - tail, tp, tail));
	TInt end = KErrNotFound;
	for (TInt i = tp.Length() - 22; i >= 0 && end < 0; --i)
		if (U32(tp.Ptr() + i) == KZipEnd)
			end = i;
	if (end < 0)
		User::Leave(KErrCorrupt);
	const TInt entries = TInt(U16(tp.Ptr() + end + 10));
	const TInt cdSize = TInt(U32(tp.Ptr() + end + 12));
	const TInt cdPos = TInt(U32(tp.Ptr() + end + 16));
	CleanupStack::PopAndDestroy(t);
	if (cdSize < 0 || cdSize > KMaxCentral || cdPos < 0 || cdPos + cdSize > size)
		User::Leave(KErrCorrupt);
	HBufC8* cd = HBufC8::NewLC(cdSize);
	TPtr8 cp = cd->Des();
	User::LeaveIfError(f.Read(cdPos, cp, cdSize));
	if (cp.Length() != cdSize)
		User::Leave(KErrCorrupt);
	// the manifest's entry
	TInt method = -1, packed = 0, unpacked = 0, local = 0;
	for (TInt n = 0, pos = 0; n < entries && method < 0; ++n)
		{
		if (pos + 46 > cp.Length() || U32(cp.Ptr() + pos) != KZipCentral)
			User::Leave(KErrCorrupt);
		const TUint8* h = cp.Ptr() + pos;
		const TInt nameLen = TInt(U16(h + 28));
		if (pos + 46 + nameLen > cp.Length())
			User::Leave(KErrCorrupt);
		if (TPtrC8(h + 46, nameLen).CompareF(aEntry) == 0)
			{
			method = TInt(U16(h + 10));
			packed = TInt(U32(h + 20));
			unpacked = TInt(U32(h + 24));
			local = TInt(U32(h + 42));
			}
		pos += 46 + nameLen + TInt(U16(h + 30)) + TInt(U16(h + 32));
		}
	CleanupStack::PopAndDestroy(cd);
	if (method < 0)
		{
		CleanupStack::PopAndDestroy(&f);
		CleanupStack::PushL(static_cast<HBufC8*>(NULL));
		return NULL;
		}
	if (unpacked < 0 || unpacked > aMax || packed < 0 || packed > aMax || local < 0)
		User::Leave(KErrTooBig);
	// its data: after the local header, its name and its extra field (these two can differ from the central ones)
	TBuf8<30> lh;
	User::LeaveIfError(f.Read(local, lh, 30));
	if (lh.Length() < 30 || U32(lh.Ptr()) != KZipLocal)
		User::Leave(KErrCorrupt);
	const TInt data = local + 30 + TInt(U16(lh.Ptr() + 26)) + TInt(U16(lh.Ptr() + 28));
	HBufC8* out = HBufC8::NewLC(unpacked + 16);
	TPtr8 op = out->Des();
	if (method == 0)
		{
		User::LeaveIfError(f.Read(data, op, unpacked));
		if (op.Length() != unpacked)
			User::Leave(KErrCorrupt);
		}
	else if (method == 8)
		{
		HBufC8* in = HBufC8::NewLC(packed);
		TPtr8 ip = in->Des();
		User::LeaveIfError(f.Read(data, ip, packed));
		if (ip.Length() != packed)
			User::Leave(KErrCorrupt);
		TInflateAll buffers(*in, op);
		CEZDecompressor* z = CEZDecompressor::NewLC(buffers, KRawDeflate);
		while (z->InflateL())
			{
			}
		CleanupStack::PopAndDestroy(z);
		op.SetLength(buffers.Done());
		CleanupStack::PopAndDestroy(in);
		}
	else
		User::Leave(KErrNotSupported);
	CleanupStack::Pop(out);
	CleanupStack::PopAndDestroy(&f);
	CleanupStack::PushL(out);
	return out;
	}

// "name, icon, class" -> its three parts, trimmed
void SplitMidlet(const TDesC8& aLine, TPtrC8& aName, TPtrC8& aIcon, TPtrC8& aClass)
	{
	TPtrC8 part[3];
	TPtrC8 rest(aLine);
	for (TInt i = 0; i < 3; ++i)
		{
		TInt comma = i < 2 ? rest.Locate(',') : KErrNotFound;
		TPtrC8 p(comma >= 0 ? rest.Left(comma) : rest);
		rest.Set(comma >= 0 ? rest.Mid(comma + 1) : TPtrC8());
		TInt from = 0, to = p.Length();
		while (from < to && p[from] == ' ')
			++from;
		while (to > from && p[to - 1] == ' ')
			--to;
		part[i].Set(p.Mid(from, to - from));
		}
	aName.Set(part[0]);
	aIcon.Set(part[1]);
	aClass.Set(part[2]);
	}

// the last part of a jar's URL (MIDlet-Jar-URL: "game.jar", or "http://host/dir/game.jar?x=1")
TPtrC8 UrlFileName(const TDesC8& aUrl)
	{
	TPtrC8 u(aUrl);
	const TInt q = u.Locate('?');
	if (q >= 0)
		u.Set(u.Left(q));
	const TInt slash = u.LocateReverse('/');
	return slash >= 0 ? u.Mid(slash + 1) : u;
	}

void WriteText(RFile& aFile, const TDesC& aText)
	{
	aFile.Write(TPtrC8(reinterpret_cast<const TUint8*>(aText.Ptr()), aText.Size()));
	}
}

TBool FpJava::IsMidletPackage(const TDesC& aPackage)
	{
	TParsePtrC parse(aPackage);
	return parse.Ext().CompareF(_L(".jar")) == 0 || parse.Ext().CompareF(_L(".jad")) == 0;
	}

void FpJava::InstallL(RFs& aFs, const TDesC& aPackage, TChar aDrive, TDes& aName, TInt& aCount, TDes& aWhy)
	{
	aCount = 0;
	TParsePtrC parse(aPackage);
	const TBool fromJad = parse.Ext().CompareF(_L(".jad")) == 0;
	CAttributes* attrs = new (ELeave) CAttributes;
	CleanupStack::PushL(attrs);
	// the jar, and the .jad's attributes when there is one
	TFileName jar(aPackage);
	HBufC8* jad = NULL;
	if (fromJad)
		{
		jad = ReadFileLC(aFs, aPackage, KMaxAttributes);
		CAttributes* jadAttrs = new (ELeave) CAttributes;
		CleanupStack::PushL(jadAttrs);
		jadAttrs->ParseL(*jad);
		// the jar beside the .jad: by its URL's file name, else by the .jad's own name
		TFileName byUrl;
		FromUtf8(UrlFileName(jadAttrs->Get(_L8("MIDlet-Jar-URL"))), byUrl);
		jar = parse.DriveAndPath();
		jar.Append(byUrl);
		TEntry e;
		if (!byUrl.Length() || aFs.Entry(jar, e) != KErrNone)
			{
			jar = parse.DriveAndPath();
			jar.Append(parse.Name());
			jar.Append(_L(".jar"));
			if (aFs.Entry(jar, e) != KErrNone)
				{
				aWhy.Format(FPTXT("the .jar is not beside the .jad (%S)", "קובץ ה-.jar לא נמצא ליד ה-.jad (%S)"), &byUrl);
				User::Leave(KErrNotFound);
				}
			}
		CleanupStack::PopAndDestroy(jadAttrs);
		}
	HBufC8* manifest = NULL;
	TRAPD(r, manifest = ReadEntryLC(aFs, jar, KManifestName, KMaxAttributes); CleanupStack::Pop(manifest));
	if (r != KErrNone)
		{
		aWhy.Format(FPTXT("cannot read the .jar (error %d)", "לא ניתן לקרוא את ה-.jar (שגיאה %d)"), r);
		User::Leave(r);
		}
	if (manifest)
		{
		CleanupStack::PushL(manifest);
		attrs->ParseL(*manifest);
		CleanupStack::PopAndDestroy(manifest);
		}
	if (jad)
		attrs->ParseL(*jad);				// a .jad's attributes over the manifest's
	const TPtrC8 name8 = attrs->Get(_L8("MIDlet-Name"));
	const TPtrC8 vendor8 = attrs->Get(_L8("MIDlet-Vendor"));
	if (!attrs->Get(_L8("MIDlet-1")).Length())
		{
		aWhy = FPTXT("no MIDlet-1 in the suite's attributes", "אין MIDlet-1 במאפייני החבילה");
		User::Leave(KErrNotSupported);
		}
	// the suite's folder
	TUint32 crc = 0;
	Mem::Crc32(crc, name8.Ptr(), name8.Length());
	Mem::Crc32(crc, "\n", 1);
	Mem::Crc32(crc, vendor8.Ptr(), vendor8.Length());
	TFileName folder;
	folder.Append(aDrive);
	folder.Append(':');
	folder.Append(KFolder);
	folder.AppendNumFixedWidth(crc, EHex, 8);
	folder.Append('\\');
	TFileName home(folder);
	home.Append(_L("home\\"));
	r = aFs.MkDirAll(home);
	if (r != KErrNone && r != KErrAlreadyExists)
		User::Leave(r);
	RDebug::Print(_L("fpinstall: MIDlet suite in %S"), &folder);
	// app.jar
	TFileName file(folder);
	file.Append(_L("app.jar"));
	if (file.CompareF(jar) != 0)
		{
		CFileMan* fm = CFileMan::NewL(aFs);
		CleanupStack::PushL(fm);
		aFs.SetAtt(file, 0, KEntryAttReadOnly);
		r = fm->Copy(jar, file, CFileMan::EOverWrite);
		CleanupStack::PopAndDestroy(fm);
		if (r != KErrNone)
			{
			aWhy.Format(FPTXT("cannot copy the .jar (error %d)", "לא ניתן להעתיק את ה-.jar (שגיאה %d)"), r);
			User::Leave(r);
			}
		aFs.SetAtt(file, 0, KEntryAttReadOnly);
		}
	// app.jad: all the attributes
	file = folder;
	file.Append(_L("app.jad"));
	attrs->WriteL(aFs, file);
	// midlets.txt: the suite's name, then the MIDlets
	FromUtf8(name8.Length() ? name8 : _L8("MIDlet suite"), aName);
	file = folder;
	file.Append(_L("midlets.txt"));
	RFile list;
	User::LeaveIfError(list.Replace(aFs, file, EFileWrite));
	CleanupClosePushL(list);
	TBuf<160> line(aName);
	line.Append(_L("\r\n"));
	WriteText(list, line);
	for (TInt n = 1; ; ++n)
		{
		TBuf8<16> key(_L8("MIDlet-"));
		key.AppendNum(n);
		const TPtrC8 m = attrs->Get(key);
		if (!m.Length())
			break;
		TPtrC8 mName, mIcon, mClass;
		SplitMidlet(m, mName, mIcon, mClass);
		if (!mClass.Length())
			continue;
		TBuf<64> part;
		FromUtf8(mName.Length() ? mName : name8, part);
		line = part;
		line.Append('\t');
		FromUtf8(mClass, part);
		line.Append(part);
		line.Append('\t');
		FromUtf8(mIcon, part);
		line.Append(part);
		line.Append(_L("\r\n"));
		WriteText(list, line);
		++aCount;
		RDebug::Print(_L("fpinstall: MIDlet %d: %S"), n, &line);
		// its icon (a PNG in the jar; the suite's MIDlet-Icon when it names none) as icon<line>.png in the suite's
		// folder: fpmidlet makes it the application's icon in place of the cup (2026-12-03)
		TPtrC8 icon(mIcon.Length() ? mIcon : attrs->Get(_L8("MIDlet-Icon")));
		while (icon.Length() && icon[0] == '/')
			icon.Set(icon.Mid(1));
		if (icon.Length())
			{
			HBufC8* png = NULL;
			TRAPD(ir, png = ReadEntryLC(aFs, jar, icon, KMaxIcon); CleanupStack::Pop(png));
			if (ir == KErrNone && png)
				{
				TFileName iconFile(folder);
				iconFile.AppendFormat(_L("icon%d.png"), aCount);
				RFile out;
				ir = out.Replace(aFs, iconFile, EFileWrite);
				if (ir == KErrNone)
					{
					ir = out.Write(*png);
					out.Close();
					}
				}
			delete png;
			RDebug::Printf("fpinstall: MIDlet %d's icon -> %d", aCount, ir);
			}
		}
	User::LeaveIfError(list.Flush());
	CleanupStack::PopAndDestroy(&list);
	if (jad)
		CleanupStack::PopAndDestroy(jad);
	CleanupStack::PopAndDestroy(attrs);
	if (!aCount)
		{
		aWhy = FPTXT("no MIDlet with a class in the suite", "אין בחבילה MIDlet עם מחלקה");
		User::Leave(KErrNotSupported);
		}
	}
