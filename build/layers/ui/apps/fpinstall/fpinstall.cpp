// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpinstall.cpp -- FP_Symbian's .sis installer: puts a Symbian 9 package (S60 3rd edition and later, SIS v2) on the
// phone without Symbian's software installer (SWI) and without its signature check.
//
// Why (2026-11-30, the user's task 2: "install .sis without signature verification"): FP_Symbian has no SWI (it needs
// the certificate store, the SIS registry and the security manager), and the packages people still have are old
// freeware, unsigned, self-signed or with expired certificates. fpfiles runs this with the package's full name on the
// command line when a .sis is opened, waits for it to end and shows the line it writes to c:\fpinstall.txt.
//
// What it does, after the SIS file format (Symbian's "SIS File Format" document; the field numbers in TSisField):
//   1. the controller (SISContents -> SISCompressed -> SISController): the package's UID and name, its languages
//      and its files (SISInstallBlock: SISFileDescription; SISIf / SISElseIf on the language or the phone, evaluated
//      here; embedded packages are installed in turn, each from its own SISDataUnit)
//   2. each file to install (EOpInstall, and EOpRun, which is installed and not run): its data (SISData ->
//      SISDataUnit -> SISFileData -> SISCompressed, zlib) is inflated by ezlib straight into the target file
//   3. the target drive. C: in the phone's RAM (the Nokia 215's, emptied at every start): "!" (the drive the user
//      would choose) and "c:" go to the memory card, E:, when there is one, else to C:. C: kept (on the card, made by
//      the "Memory" application, 2026-11-30): "c:" goes to C:, as on a Nokia, and the user chooses the drive of "!"
//      (a global list query: phone memory or memory card). Another drive letter is kept when that drive is there
//   4. the files written are listed in <drive>:\private\E0FB0034\<package UID>.txt, for an uninstaller later
// No signature, certificate, capability or dependency check: the user's rule. The loader and the app list server take
// the result as it is (patches_fpsym: sf_lepoc.cpp loads from a removable drive without a \sys\hash entry,
// aplappregfinder.cpp takes registration files from it without a SID checker). Skipped: EOpText (a text shown before
// installing, e.g. a licence) and EOpNull (a file the package's own application will create).
// The language: English when the package has it, else its first.
// Capabilities: \sys\bin and \resource need TCB, another process's \private AllFiles. The ROM's kernel configuration
// does not enforce platform security (rombuild.py leaves iKernelConfigFlags 0); with enforcement on, ezlib (All -Tcb)
// could not be loaded into this TCB process and the inflating would have to move into a DLL-free part.
// Loops that GCC would turn into memcpy/memset/strlen calls are avoided (no DLL here exports those: a link stub).
// A .jar or a .jad (a Java MIDlet suite, 2026-11-30) goes to fpjinstall.cpp instead.
#include <e32base.h>
#include <e32debug.h>
#include <f32file.h>
#include <hal.h>
#include <ezdecompressor.h>
#include <ezbufman.h>
#include <ezstream.h>
#include <aknglobalprogressdialog.h>
#include <akngloballistquery.h>
#include <badesca.h>
#include <avkon.hrh>
#include "fpjinstall.h"
#include "../common/fptext.h"	// FPTXT: the texts in Hebrew with the device language Hebrew

namespace
{
// SIS field types
enum TSisField
	{
	ESisString = 1, ESisArray = 2, ESisCompressed = 3, ESisUid = 9, ESisLanguage = 11, ESisContents = 12,
	ESisController = 13, ESisInfo = 14, ESisSupportedLanguages = 15, ESisFileDescription = 24, ESisIf = 26,
	ESisElseIf = 27, ESisInstallBlock = 28, ESisExpression = 29, ESisData = 30, ESisDataUnit = 31,
	ESisFileData = 32, ESisDataIndex = 40
	};
// SISExpression's operator
enum TSisOperator
	{
	EEqual = 1, ENotEqual, EGreater, ELess, EGreaterOrEqual, ELessOrEqual, EAnd, EOr, ENot,
	EExists, EAppProperties, EDevProperties, EString, EOption, EVariable, ENumber
	};
enum TSisOperation { EOpInstall = 1, EOpRun = 2, EOpText = 4, EOpNull = 8 };
enum TSisAlgorithm { EAlgorithmNone = 0, EAlgorithmDeflate = 1 };

const TUint32 KSisUid1 = 0x10201A7A;
const TInt KVariableLanguage = 0x1000;		// EVarLanguage; below it, the variables are HAL attributes
const TInt KLangEnglish = 1;
const TInt KMaxController = 4 * 1024 * 1024;
const TInt KChunk = 16 * 1024;
const TInt KMaxDepth = 4;					// embedded packages, and expressions, nested this deep at most
_LIT(KResultFile, "c:\\fpinstall.txt");
_LIT(KListFolder, "\\private\\E0FB0034\\");

inline TUint32 U32(const TUint8* aP)
	{
	return aP[0] | (aP[1] << 8) | (aP[2] << 16) | (TUint32(aP[3]) << 24);
	}

// UTF-16 little-endian bytes (a SISString's body) -> text
void ToText(const TDesC8& aUtf16, TDes& aOut)
	{
	const TInt n = Min(aUtf16.Length() / 2, aOut.MaxLength());
	aOut.SetLength(n);
	Mem::Copy(const_cast<TUint16*>(aOut.Ptr()), aUtf16.Ptr(), n * 2);
	}

// the fields in a buffer: [type, unless an array gives it] length [the length's high word] body, padded to 4 bytes
class TFields
	{
public:
	TFields(const TDesC8& aBuf) : iBuf(aBuf), iPos(0) {}
	// the next field -> its type and body; EFalse at the end, or for a field that does not fit
	TBool Next(TUint32& aType, TPtrC8& aBody, TUint32 aArrayType = 0)
		{
		const TInt head = aArrayType ? 4 : 8;
		TInt left = iBuf.Length() - iPos;
		if (left < head)
			return EFalse;
		const TUint8* p = iBuf.Ptr() + iPos;
		aType = aArrayType ? aArrayType : U32(p);
		TUint32 len = U32(p + head - 4);
		TInt at = iPos + head;
		if (len & 0x80000000u)
			{
			if (left < head + 4 || U32(p + head) != 0)		// 2 GB or more
				return EFalse;
			len &= 0x7FFFFFFFu;
			at += 4;
			}
		if (len > TUint32(iBuf.Length() - at))
			return EFalse;
		aBody.Set(iBuf.Mid(at, TInt(len)));
		iPos = Min(iBuf.Length(), at + TInt(len) + TInt((4 - (len & 3)) & 3));
		return ETrue;
		}
	// the next field, which must be of this type
	TBool Expect(TUint32 aType, TPtrC8& aBody)
		{
		TUint32 t;
		return Next(t, aBody) && t == aType;
		}
private:
	TPtrC8 iBuf;
	TInt iPos;
	};

// an SISArray's body: the elements' type, then the elements, without their type
class TElements
	{
public:
	TElements(const TDesC8& aArrayBody)
		: iType(aArrayBody.Length() >= 4 ? U32(aArrayBody.Ptr()) : 0),
		  iFields(aArrayBody.Length() >= 4 ? aArrayBody.Mid(4) : TPtrC8())
		{}
	TBool Next(TPtrC8& aElement)
		{
		TUint32 t;
		return iType && iFields.Next(t, aElement, iType);
		}
private:
	TUint32 iType;
	TFields iFields;
	};

// a field's place in the package file
struct TSpan
	{
	TInt iPos;		// the body
	TInt iLength;
	};

// ezlib's buffers: the compressed data from the package file (aSpan), the inflated data to the target file
// a global note or query whose request completes within 300 ms was never shown: the UI's notifier has no plug-in
// for it (2026-11-30, the emulator: KErrNotFound at once). Its completion cannot be told from the user's Cancel
// otherwise: EAknSoftkeyCancel is EEikBidCancel, -1, KErrNotFound's value
static TBool CompletedAtOnce(TRequestStatus& aStatus)
	{
	// polled: User::After keeps other requests' signals (aStatus's is left for the caller's WaitForRequest)
	for (TInt i = 0; i < 15 && aStatus == KRequestPending; ++i)
		User::After(20000);
	const TBool atOnce = aStatus != KRequestPending;
	if (atOnce)
		RDebug::Printf("fpinstall: a global note was not shown (%d)", aStatus.Int());
	return atOnce;
	}

// a global progress note: "Installing <name>", the files written of the files to write, with Cancel. The UI's
// notifier server draws it, so that it shows while the program that started the installer waits for it, as X-plore
// does (2026-11-30, on the phone: a 4 MB package took long enough that X-plore looked frozen, with nothing said).
// Without a notifier (no UI yet) there is no note, and the installing goes on
class TProgress
	{
public:
	TProgress() : iDialog(NULL), iTotal(0), iEnded(EFalse) {}
	void Start(const TDesC& aName, TInt aTotal)
		{
		iTotal = aTotal;
		TRAPD(r, StartL(aName));
		if (r != KErrNone)
			{
			RDebug::Printf("fpinstall: no progress note (%d)", r);
			delete iDialog;
			iDialog = NULL;
			}
		}
	void Update(TInt aDone)
		{
		if (iDialog && !Ended())
			iDialog->UpdateProgressDialog(aDone, iTotal);
		}
	// the user chose Cancel. A note that ended for another reason (2026-11-30, the emulator: its request completed
	// at once, so no note is up) does not stop the installing
	TBool Cancelled()
		{
		if (!Ended())
			return EFalse;
		const TInt s = iStatus.Int();
		return s == KErrCancel || s == EAknSoftkeyCancel;
		}
	// the note dismissed; its request completed (polled for at most 2 s, then cancelled), its signal taken once
	void End()
		{
		if (!iDialog)
			return;
		if (iStatus == KRequestPending)
			{
			iDialog->ProcessFinished();
			for (TInt i = 0; i < 100 && iStatus == KRequestPending; ++i)
				User::After(20000);
			if (iStatus == KRequestPending)
				iDialog->CancelProgressDialog();
			}
		User::WaitForRequest(iStatus);
		delete iDialog;
		iDialog = NULL;
		}
private:
	// the note's request completed (dismissed, cancelled, or never shown), said once in the log
	TBool Ended()
		{
		if (!iDialog || iStatus == KRequestPending)
			return EFalse;
		if (!iEnded)
			{
			iEnded = ETrue;
			RDebug::Printf("fpinstall: progress note ended (%d)", iStatus.Int());
			}
		return ETrue;
		}
	void StartL(const TDesC& aName)
		{
		iDialog = CAknGlobalProgressDialog::NewL();
		TBuf<96> prompt;
		prompt.Format(FPTXT("Installing %S", "מתקין את %S"), &aName);
		iDialog->ShowProgressDialogL(iStatus, prompt, 0, Max(iTotal, 1));
		if (CompletedAtOnce(iStatus))
			{
			User::WaitForRequest(iStatus);
			delete iDialog;
			iDialog = NULL;
			}
		}
private:
	CAknGlobalProgressDialog* iDialog;
	TRequestStatus iStatus;
	TInt iTotal;
	TBool iEnded;
	};

class TInflateBuffers : public MEZBufferManager
	{
public:
	TInflateBuffers(RFile& aIn, TInt aPos, TInt aLength, RFile& aOut, TDes8& aInBuf, TDes8& aOutBuf)
		: iIn(aIn), iPos(aPos), iLeft(aLength), iOut(aOut), iInBuf(aInBuf), iOutBuf(aOutBuf) {}
	void InitializeL(CEZZStream& aZ)
		{
		ReadL();
		aZ.SetInput(iInBuf);
		aZ.SetOutput(iOutBuf);
		}
	void NeedInputL(CEZZStream& aZ)
		{
		ReadL();
		aZ.SetInput(iInBuf);
		}
	void NeedOutputL(CEZZStream& aZ)
		{
		TPtrC8 od = aZ.OutputDescriptor();
		User::LeaveIfError(iOut.Write(od));
		aZ.SetOutput(iOutBuf);
		}
	void FinalizeL(CEZZStream& aZ)
		{
		TPtrC8 od = aZ.OutputDescriptor();
		User::LeaveIfError(iOut.Write(od));
		}
private:
	void ReadL()
		{
		const TInt n = Min(iLeft, iInBuf.MaxLength());
		User::LeaveIfError(iIn.Read(iPos, iInBuf, n));
		if (iInBuf.Length() != n)
			User::Leave(KErrCorrupt);
		iPos += n;
		iLeft -= n;
		}
	RFile& iIn;
	TInt iPos;
	TInt iLeft;
	RFile& iOut;
	TDes8& iInBuf;
	TDes8& iOutBuf;
	};

class CInstaller : public CBase
	{
public:
	~CInstaller()
		{
		iProgress.End();
		iSis.Close();
		iList.Close();
		iFs.Close();
		delete iInBuf;
		delete iOutBuf;
		delete iController;
		iUnits.Close();
		}

	void InstallL(const TDesC& aPackage)
		{
		User::LeaveIfError(iFs.Connect());
		iInBuf = HBufC8::NewL(KChunk);
		iOutBuf = HBufC8::NewL(KChunk);
		ChooseDriveL();
		User::LeaveIfError(iSis.Open(iFs, aPackage, EFileRead | EFileShareReadersOnly));
		TBuf8<16> uids;
		User::LeaveIfError(iSis.Read(0, uids, 16));
		if (uids.Length() < 16 || U32(uids.Ptr()) != KSisUid1)
			{
			iWhy = FPTXT("not a Symbian 9 package", "זו לא חבילת Symbian 9");
			User::Leave(KErrNotSupported);
			}
		// SISContents: [checksums], the compressed controller, the data
		TUint32 type;
		TSpan contents;
		FieldAtL(16, 0, type, contents);
		if (type != ESisContents)
			User::Leave(KErrCorrupt);
		TSpan controller = { 0, -1 }, data = { 0, -1 };
		for (TInt pos = contents.iPos; pos < contents.iPos + contents.iLength; )
			{
			TSpan f;
			pos = FieldAtL(pos, 0, type, f);
			if (type == ESisCompressed && controller.iLength < 0)
				controller = f;
			else if (type == ESisData)
				data = f;
			}
		if (controller.iLength < 12 || data.iLength < 0)
			User::Leave(KErrCorrupt);
		ReadControllerL(controller);
		IndexDataL(data);
		TPtrC8 body;
		TFields top(*iController);
		if (!top.Expect(ESisController, body))
			User::Leave(KErrCorrupt);
		// first the files this phone gets (the language and the conditions chosen as for installing, nothing
		// written), for the progress note; then the installing
		iCounting = ETrue;
		InstallControllerL(body, 0);
		iCounting = EFalse;
		iProgress.Start(iName, iTotal);
		TRAPD(r, InstallControllerL(body, 0));
		iProgress.End();
		User::LeaveIfError(r);
		WriteListL();
		}

	TInt Files() const { return iFiles; }
	const TDesC& Name() const { return iName; }
	TChar Drive() const { return iDrive; }
	const TDesC& Why() const { return iWhy; }

private:
	// the memory card when there is one (with a volume on it), else C:
	// where the package goes. C: in the phone's RAM (emptied at every start): everything to the memory card when there
	// is one. C: kept (on the card, the "Memory" application: 2026-11-30): as on a Nokia, what the package puts on C:
	// goes to C:, and the user chooses the drive of the rest ("!": phone memory or memory card)
	void ChooseDriveL()
		{
		TVolumeInfo volume;
		const TBool card = iFs.Volume(volume, EDriveE) == KErrNone;
		TDriveInfo c;
		iCKept = iFs.Drive(c, EDriveC) == KErrNone && c.iType != EMediaRam;
		iDrive = TChar(card ? 'E' : 'C');
		if (iCKept)
			iDrive = card ? AskDriveL() : TChar('C');
		iCDrive = iCKept ? TChar('C') : iDrive;
		RDebug::Printf("fpinstall: installing to %c: (C: files to %c:)", TUint(iDrive), TUint(iCDrive));
		}

	// a global list query: "Install to": phone memory or memory card. Without the UI's notifier: phone memory
	TChar AskDriveL()
		{
		CAknGlobalListQuery* query = NULL;
		TRAPD(r, query = CAknGlobalListQuery::NewL());
		if (r != KErrNone)
			return 'C';
		CleanupStack::PushL(query);
		CDesCArrayFlat* items = new (ELeave) CDesCArrayFlat(2);
		CleanupStack::PushL(items);
		items->AppendL(FPTXT("Phone memory (C:)", "זיכרון הטלפון (C:)"));
		items->AppendL(FPTXT("Memory card (E:)", "כרטיס זיכרון (E:)"));
		TRAP_IGNORE(query->SetHeadingL(FPTXT("Install to", "התקן אל")));
		TRequestStatus status;
		TRAP(r, query->ShowListQueryL(items, status, 0));
		if (r != KErrNone)
			{
			CleanupStack::PopAndDestroy(2, query);
			return 'C';
			}
		const TBool shown = !CompletedAtOnce(status);
		User::WaitForRequest(status);
		CleanupStack::PopAndDestroy(2, query);
		RDebug::Printf("fpinstall: install to: %d", status.Int());
		if (!shown)
			return 'C';		// no notifier: phone memory, as the package says
		if (status.Int() == 1)
			return 'E';
		if (status.Int() != 0)
			{
			iWhy = FPTXT("cancelled", "בוטל");
			User::Leave(KErrCancel);
			}
		return 'C';
		}

	// the field at aPos in the package file -> its type and body; the position after it
	TInt FieldAtL(TInt aPos, TUint32 aArrayType, TUint32& aType, TSpan& aBody)
		{
		TBuf8<12> h;
		User::LeaveIfError(iSis.Read(aPos, h, 12));
		const TInt head = aArrayType ? 4 : 8;
		if (h.Length() < head)
			User::Leave(KErrCorrupt);
		aType = aArrayType ? aArrayType : U32(h.Ptr());
		TUint32 len = U32(h.Ptr() + head - 4);
		TInt at = aPos + head;
		if (len & 0x80000000u)
			{
			if (h.Length() < head + 4 || U32(h.Ptr() + head) != 0)
				User::Leave(KErrTooBig);
			len &= 0x7FFFFFFFu;
			at += 4;
			}
		aBody.iPos = at;
		aBody.iLength = TInt(len);
		return at + TInt(len) + TInt((4 - (len & 3)) & 3);
		}

	// an SISArray field at aPos (its header included) -> its elements, in order
	void ElementsAtL(TInt aPos, RArray<TSpan>& aOut)
		{
		TUint32 type;
		TSpan array;
		FieldAtL(aPos, 0, type, array);
		if (type != ESisArray || array.iLength < 4)
			User::Leave(KErrCorrupt);
		TBuf8<4> t;
		User::LeaveIfError(iSis.Read(array.iPos, t, 4));
		if (t.Length() < 4)
			User::Leave(KErrCorrupt);
		const TUint32 elementType = U32(t.Ptr());
		for (TInt pos = array.iPos + 4; pos < array.iPos + array.iLength; )
			{
			TSpan e;
			pos = FieldAtL(pos, elementType, type, e);
			aOut.AppendL(e);
			}
		}

	// the controller, inflated
	void ReadControllerL(const TSpan& aCompressed)
		{
		TBuf8<12> h;
		User::LeaveIfError(iSis.Read(aCompressed.iPos, h, 12));
		if (h.Length() < 12 || U32(h.Ptr() + 8) != 0 || U32(h.Ptr() + 4) > TUint32(KMaxController))
			User::Leave(KErrCorrupt);
		const TUint32 algorithm = U32(h.Ptr());
		const TInt size = TInt(U32(h.Ptr() + 4));
		HBufC8* in = HBufC8::NewLC(aCompressed.iLength - 12);
		TPtr8 inPtr = in->Des();
		User::LeaveIfError(iSis.Read(aCompressed.iPos + 12, inPtr, aCompressed.iLength - 12));
		iController = HBufC8::NewL(size);
		TPtr8 out = iController->Des();
		if (algorithm == EAlgorithmDeflate)
			CEZDecompressor::DecompressL(out, *in);
		else if (algorithm == EAlgorithmNone)
			out.Copy(inPtr.Left(Min(size, inPtr.Length())));
		else
			User::Leave(KErrNotSupported);
		CleanupStack::PopAndDestroy(in);
		RDebug::Printf("fpinstall: controller %d bytes", iController->Length());
		}

	// SISData: SISArray<SISDataUnit>; each unit: SISArray<SISFileData>; each file: an SISCompressed field
	void IndexDataL(const TSpan& aData)
		{
		RArray<TSpan> units;
		CleanupClosePushL(units);
		ElementsAtL(aData.iPos, units);
		for (TInt u = 0; u < units.Count(); ++u)
			{
			RArray<TSpan> files;
			CleanupClosePushL(files);
			ElementsAtL(units[u].iPos, files);
			for (TInt i = 0; i < files.Count(); ++i)
				{
				TUint32 type;
				TSpan compressed;
				FieldAtL(files[i].iPos, 0, type, compressed);
				if (type != ESisCompressed || compressed.iLength < 12)
					User::Leave(KErrCorrupt);
				TUnitFile f = { u, compressed };
				iUnits.AppendL(f);
				}
			CleanupStack::PopAndDestroy(&files);
			}
		CleanupStack::PopAndDestroy(&units);
		}

	// file aIndex of data unit aUnit
	const TSpan* DataL(TInt aUnit, TInt aIndex) const
		{
		TInt seen = 0;
		for (TInt i = 0; i < iUnits.Count(); ++i)
			{
			if (iUnits[i].iUnit != aUnit)
				continue;
			if (seen++ == aIndex)
				return &iUnits[i].iData;
			}
		User::Leave(KErrCorrupt);
		return NULL;
		}

	void InstallControllerL(const TDesC8& aController, TInt aDepth)
		{
		TFields fields(aController);
		TUint32 type;
		TPtrC8 body, info, languages, block;
		TInt unit = 0;
		while (fields.Next(type, body))
			{
			if (type == ESisInfo)
				info.Set(body);
			else if (type == ESisSupportedLanguages)
				languages.Set(body);
			else if (type == ESisInstallBlock)
				block.Set(body);
			else if (type == ESisDataIndex && body.Length() >= 4)
				unit = TInt(U32(body.Ptr()));
			}
		// the language: English if the package has it, else its first
		TInt chosen = -1, first = -1, at = 0;
		TPtrC8 array, language;
		TFields lf(languages);
		if (lf.Expect(ESisArray, array))
			{
			TElements langs(array);
			for (; langs.Next(language); ++at)
				{
				if (language.Length() < 4)
					continue;
				const TInt l = TInt(U32(language.Ptr()));
				if (first < 0)
					first = at;
				if (l == KLangEnglish && chosen < 0)
					{
					chosen = at;
					iLanguage = l;
					}
				}
			}
		if (chosen < 0 && first >= 0)
			{
			chosen = first;
			TElements langs(array);
			for (TInt i = 0; langs.Next(language); ++i)
				if (i == first && language.Length() >= 4)
					iLanguage = TInt(U32(language.Ptr()));
			}
		ReadInfo(info, Max(chosen, 0), aDepth == 0);
		const TInt saved = iUnit;
		iUnit = unit;
		InstallBlockL(block, aDepth);
		iUnit = saved;
		}

	// SISInfo: SISUid, the vendor's unique name, the names (one per language), ...
	void ReadInfo(const TDesC8& aInfo, TInt aLanguageIndex, TBool aTop)
		{
		TFields f(aInfo);
		TPtrC8 uid, vendor, names, name;
		if (!f.Expect(ESisUid, uid) || uid.Length() < 4 || !f.Expect(ESisString, vendor) || !f.Expect(ESisArray, names))
			return;
		TUint32 u = U32(uid.Ptr());
		TElements e(names);
		TBuf<64> text;
		for (TInt i = 0; e.Next(name); ++i)
			if (i == 0 || i == aLanguageIndex)
				ToText(name, text);
		RDebug::Print(_L("fpinstall: package %S (0x%08x)"), &text, u);
		if (aTop)
			{
			iUid = u;
			iName = text;
			}
		}

	// SISInstallBlock: the files, the embedded packages, the if-blocks
	void InstallBlockL(const TDesC8& aBlock, TInt aDepth)
		{
		TFields f(aBlock);
		TPtrC8 files, embedded, ifs, e;
		if (!f.Expect(ESisArray, files) || !f.Expect(ESisArray, embedded) || !f.Expect(ESisArray, ifs))
			User::Leave(KErrCorrupt);
		TElements fe(files);
		while (fe.Next(e))
			InstallFileL(e);
		TElements ee(embedded);
		while (ee.Next(e))
			{
			if (aDepth < KMaxDepth)
				InstallControllerL(e, aDepth + 1);
			}
		TElements ie(ifs);
		while (ie.Next(e))
			{
			TFields iff(e);
			TPtrC8 expression, block, elses, el;
			if (!iff.Expect(ESisExpression, expression) || !iff.Expect(ESisInstallBlock, block) ||
					!iff.Expect(ESisArray, elses))
				User::Leave(KErrCorrupt);
			if (Evaluate(expression, 0))
				{
				InstallBlockL(block, aDepth);
				continue;
				}
			TElements ele(elses);
			while (ele.Next(el))
				{
				TFields ef(el);
				TPtrC8 ex, eb;
				if (!ef.Expect(ESisExpression, ex) || !ef.Expect(ESisInstallBlock, eb))
					User::Leave(KErrCorrupt);
				if (Evaluate(ex, 0))
					{
					InstallBlockL(eb, aDepth);
					break;
					}
				}
			}
		}

	// SISExpression: operator, integer value, [string], [left], [right]
	TInt Evaluate(const TDesC8& aExpression, TInt aDepth)
		{
		if (aExpression.Length() < 8 || aDepth > 32)
			return 0;
		const TUint32 op = U32(aExpression.Ptr());
		const TInt value = TInt(U32(aExpression.Ptr() + 4));
		TFields f(aExpression.Mid(8));
		TUint32 type;
		TPtrC8 body, text, left, right;
		TInt subs = 0;
		while (f.Next(type, body))
			{
			if (type == ESisString)
				text.Set(body);
			else if (type == ESisExpression)
				(subs++ ? right : left).Set(body);
			}
		switch (op)
			{
		case EEqual:			return Evaluate(left, aDepth + 1) == Evaluate(right, aDepth + 1);
		case ENotEqual:			return Evaluate(left, aDepth + 1) != Evaluate(right, aDepth + 1);
		case EGreater:			return Evaluate(left, aDepth + 1) > Evaluate(right, aDepth + 1);
		case ELess:				return Evaluate(left, aDepth + 1) < Evaluate(right, aDepth + 1);
		case EGreaterOrEqual:	return Evaluate(left, aDepth + 1) >= Evaluate(right, aDepth + 1);
		case ELessOrEqual:		return Evaluate(left, aDepth + 1) <= Evaluate(right, aDepth + 1);
		case EAnd:				return Evaluate(left, aDepth + 1) && Evaluate(right, aDepth + 1);
		case EOr:				return Evaluate(left, aDepth + 1) || Evaluate(right, aDepth + 1);
		case ENot:				return !Evaluate(left, aDepth + 1);
		case EExists:
			{
			// the file's name: this expression's string, or its left one's (a string primitive)
			if (!text.Length() && left.Length() > 8)
				{
				TFields lf(left.Mid(8));
				TPtrC8 s;
				if (lf.Expect(ESisString, s))
					text.Set(s);
				}
			TFileName name;
			ToText(text, name);
			TEntry entry;
			return name.Length() && iFs.Entry(name, entry) == KErrNone;
			}
		case ENumber:			return value;
		case EVariable:			return Variable(value);
		default:				return 0;		// options (none chosen), application and device properties
			}
		}

	TInt Variable(TInt aId)
		{
		if (aId == KVariableLanguage)
			return iLanguage;
		TInt v = 0;
		if (aId >= 0 && aId < HALData::ENumHalAttributes && HAL::Get(HALData::TAttribute(aId), v) == KErrNone)
			return v;
		return 0;
		}

	// SISFileDescription: target, MIME type, [capabilities], hash, then operation, its options, length,
	// uncompressed length (TUint64 each) and the file's index in the data unit (28 bytes)
	void InstallFileL(const TDesC8& aDescription)
		{
		if (aDescription.Length() < 28)
			User::Leave(KErrCorrupt);
		const TUint8* tail = aDescription.Ptr() + aDescription.Length() - 28;
		const TUint32 op = U32(tail);
		const TInt index = TInt(U32(tail + 24));
		TFields f(aDescription);
		TPtrC8 target;
		if (!f.Expect(ESisString, target))
			User::Leave(KErrCorrupt);
		TFileName name;
		ToText(target, name);
		// operation 0 counts as install: DEdit's package (2026-12-01) has it on every language variant of its
		// resource file (the files of its if-blocks), and skipping them left DEdit without DEdit.RSC (USER 23)
		if ((op != 0 && op != EOpInstall && op != EOpRun) || !name.Length())
			{
			RDebug::Print(_L("fpinstall: skip (operation %d) %S"), op, &name);
			return;
			}
		if (iCounting)
			{
			++iTotal;
			return;
			}
		if (iProgress.Cancelled())
			{
			iWhy = FPTXT("cancelled", "בוטל");
			User::Leave(KErrCancel);
			}
		Retarget(name);
		const TSpan* data = DataL(iUnit, index);
		WriteFileL(*data, name);
		++iFiles;
		iList.AppendL(name);
		iProgress.Update(iFiles);
		}

	// "!:\..." and "c:\..." to the chosen drive; another drive's letter is kept when the drive is there
	void Retarget(TFileName& aName)
		{
		if (aName.Length() >= 2 && aName[1] == ':')
			{
			TChar d(aName[0]);
			d.UpperCase();
			TInt drive;
			TVolumeInfo volume;
			if (d == 'C' || d == 'Z')
				aName[0] = TUint16(iCDrive);		// C: itself when it is kept, else the drive of the rest
			else if (d == '!' || RFs::CharToDrive(d, drive) != KErrNone || iFs.Volume(volume, drive) != KErrNone)
				aName[0] = TUint16(iDrive);
			}
		else if (aName.Length() && aName[0] == '\\' && aName.Length() + 2 <= aName.MaxLength())
			{
			TBuf<2> d;
			d.Append(iDrive);
			d.Append(':');
			aName.Insert(0, d);
			}
		}

	void WriteFileL(const TSpan& aCompressed, const TDesC& aName)
		{
		TBuf8<12> h;
		User::LeaveIfError(iSis.Read(aCompressed.iPos, h, 12));
		if (h.Length() < 12)
			User::Leave(KErrCorrupt);
		const TUint32 algorithm = U32(h.Ptr());
		const TInt r = iFs.MkDirAll(aName);
		if (r != KErrNone && r != KErrAlreadyExists)
			User::Leave(r);
		iFs.SetAtt(aName, 0, KEntryAttReadOnly);		// a file installed before, made read-only
		RFile out;
		User::LeaveIfError(out.Replace(iFs, aName, EFileWrite));
		CleanupClosePushL(out);
		TPtr8 in = iInBuf->Des();
		TPtr8 outBuf = iOutBuf->Des();
		const TInt pos = aCompressed.iPos + 12, length = aCompressed.iLength - 12;
		if (algorithm == EAlgorithmDeflate)
			{
			TInflateBuffers buffers(iSis, pos, length, out, in, outBuf);
			CEZDecompressor* z = CEZDecompressor::NewLC(buffers);
			while (z->InflateL())
				{
				}
			CleanupStack::PopAndDestroy(z);
			}
		else if (algorithm == EAlgorithmNone)
			{
			for (TInt done = 0; done < length; )
				{
				const TInt n = Min(length - done, in.MaxLength());
				User::LeaveIfError(iSis.Read(pos + done, in, n));
				if (in.Length() != n)
					User::Leave(KErrCorrupt);
				User::LeaveIfError(out.Write(in));
				done += n;
				}
			}
		else
			User::Leave(KErrNotSupported);
		User::LeaveIfError(out.Flush());
		CleanupStack::PopAndDestroy(&out);
		RDebug::Print(_L("fpinstall: wrote %S"), &aName);
		}

	// <drive>:\private\E0FB0034\<package UID>.txt: the files written, one a line (UTF-16)
	void WriteListL()
		{
		TFileName list;
		list.Append(iDrive);
		list.Append(':');
		list.Append(KListFolder);
		list.AppendNumFixedWidth(iUid, EHex, 8);
		list.Append(_L(".txt"));
		const TInt r = iFs.MkDirAll(list);
		if (r != KErrNone && r != KErrAlreadyExists)
			return;
		RFile f;
		if (f.Replace(iFs, list, EFileWrite) != KErrNone)
			return;
		TBuf<80> head(_L("#"));				// the package's name (2026-11-30: for the removal's line)
		head.Append(iName);
		head.Append(_L("\r\n"));
		f.Write(TPtrC8(reinterpret_cast<const TUint8*>(head.Ptr()), head.Size()));
		for (TInt i = 0; i < iList.Count(); ++i)
			{
			TFileName line(iList[i]);
			line.Append(_L("\r\n"));
			f.Write(TPtrC8(reinterpret_cast<const TUint8*>(line.Ptr()), line.Size()));
			}
		f.Close();
		}

	struct TUnitFile
		{
		TInt iUnit;
		TSpan iData;
		};

	RFs iFs;
	RFile iSis;
	HBufC8* iInBuf;
	HBufC8* iOutBuf;
	HBufC8* iController;
	RArray<TUnitFile> iUnits;
	RArray<TFileName> iList;
	TInt iUnit;					// the data unit of the package being installed
	TInt iLanguage;
	TInt iFiles;
	TBool iCounting;			// the first pass: the files counted, not written
	TInt iTotal;				// the files to write
	TProgress iProgress;
	TUint32 iUid;
	TBuf<64> iName;
	TBuf<64> iWhy;
	TChar iDrive;				// the package's own drive ("!", and drives the phone has not)
	TChar iCDrive;				// where "c:" goes: C: when it is kept, else iDrive
	TBool iCKept;				// C: is not the RAM drive
	};

// c:\fpinstall.txt: one line, for fpfiles to show (UTF-16)
void Result(const TDesC& aLine)
	{
	RFs fs;
	if (fs.Connect() != KErrNone)
		return;
	RFile f;
	if (f.Replace(fs, KResultFile, EFileWrite) == KErrNone)
		{
		f.Write(TPtrC8(reinterpret_cast<const TUint8*>(aLine.Ptr()), aLine.Size()));
		f.Close();
		}
	fs.Close();
	}

// a MIDlet suite (fpjinstall.cpp), to the memory card when there is one, else to C:
// the installed MIDlets as applications of their own: fpmidlet registers new ones in apparc and takes gone ones out
// (apps/fpmidlet, 2026-12-03); waited for, so that the menu sees the change at once
void SyncMidlets()
	{
	RProcess p;
	if (p.Create(_L("fpmidlet.exe"), _L("-sync")) != KErrNone)
		return;
	TRequestStatus s;
	p.Logon(s);
	p.Resume();
	User::WaitForRequest(s);
	RDebug::Printf("fpinstall: MIDlet registrations -> %d", s.Int());
	p.Close();
	}

TInt RunMidlet(const TDesC& aPackage)
	{
	RFs fs;
	TInt err = fs.Connect();
	TBuf<64> name, why;
	TInt count = 0;
	TVolumeInfo volume;
	const TChar drive(err == KErrNone && fs.Volume(volume, EDriveE) == KErrNone ? 'E' : 'C');
	if (err == KErrNone)
		{
		TProgress progress;
		progress.Start(TParsePtrC(aPackage).NameAndExt(), 1);
		TRAP(err, FpJava::InstallL(fs, aPackage, drive, name, count, why));
		progress.Update(1);
		progress.End();
		fs.Close();
		}
	TBuf<160> line;
	if (err == KErrNone)
		line.Format(count == 1 ? FPTXT("Installed %S: %d MIDlet on %c:", "%S הותקן: %d MIDlet ב-%c:") : FPTXT("Installed %S: %d MIDlets on %c:", "%S הותקן: %d MIDlets ב-%c:"),
			&name, count, TUint(drive));
	else if (why.Length())
		line.Format(FPTXT("Not installed: %S", "לא הותקן: %S"), &why);
	else
		line.Format(FPTXT("Not installed (error %d)", "לא הותקן (שגיאה %d)"), err);
	RDebug::Print(_L("fpinstall: %S"), &line);
	if (err == KErrNone)
		SyncMidlets();		// the new MIDlets into apparc: the menu's Applications folder shows them
	Result(line);
	return err;
	}

// "-remove <file>": the package that installed <file> (an application's .exe, from the home screen's menu: docs/
// work-plan.md task 16, 2026-11-30) is removed: every file its list (<drive>:\private\E0FB0034\<UID>.txt, on C: or
// E:) names, the folders they leave empty, and the list. A file this installer did not put there (the ROM's) is
// not in any list: nothing is removed
TInt RunRemove(const TDesC& aFile)
	{
	RFs fs;
	TInt err = fs.Connect();
	if (err != KErrNone)
		return err;
	// a MIDlet's name from apparc (fpmidlet: <drive>:\fpjava\<suite>\midlet<n>): its suite goes, folder and all, and
	// its registrations with it. Not a suite in the ROM
	const TInt java = aFile.FindF(_L("\\fpjava\\"));
	if (java == 2 && aFile.Length() > 2 && TChar(aFile[0]).GetUpperCase() != 'Z')
		{
		TPtrC rest(aFile.Mid(java + 8));
		const TInt end = rest.Locate('\\');
		TFileName suite(aFile.Left(java + 8 + (end > 0 ? end + 1 : rest.Length())));
		TInt r = KErrArgument;
		if (end > 0)
			{
			CFileMan* fm = NULL;
			TRAP(r, fm = CFileMan::NewL(fs));
			if (r == KErrNone)
				{
				r = fm->RmDir(suite);
				delete fm;
				}
			}
		fs.Close();
		RDebug::Print(_L("fpinstall: remove the MIDlet suite %S -> %d"), &suite, r);
		SyncMidlets();
		Result(r == KErrNone ? FPTXT("Removed the Java application", "יישום ה-Java הוסר") : FPTXT("Not removed", "לא הוסר"));
		return r;
		}
	TBuf<64> name;
	TInt removed = 0;
	TBool found = EFalse;
	const TText drives[] = { 'C', 'E' };
	for (TInt d = 0; d < 2 && !found; ++d)
		{
		TFileName folder;
		folder.Append(drives[d]);
		folder.Append(':');
		folder.Append(KListFolder);
		CDir* lists = NULL;
		if (fs.GetDir(folder, KEntryAttNormal, ESortNone, lists) != KErrNone)
			continue;
		for (TInt i = 0; i < lists->Count() && !found; ++i)
			{
			TFileName list(folder);
			list.Append((*lists)[i].iName);
			RFile f;
			if (f.Open(fs, list, EFileRead) != KErrNone)
				continue;
			TInt size = 0;
			f.Size(size);
			HBufC8* b = HBufC8::New(size);
			if (!b)
				{
				f.Close();
				continue;
				}
			TPtr8 bp = b->Des();
			f.Read(bp);
			f.Close();
			const TPtrC text(reinterpret_cast<const TUint16*>(bp.Ptr()), bp.Length() / 2);
			// is aFile one of its lines?
			for (TPtrC rest(text); rest.Length() && !found; )
				{
				const TInt end = rest.Locate('\n');
				TPtrC line(end >= 0 ? rest.Left(end) : rest);
				rest.Set(end >= 0 ? rest.Mid(end + 1) : TPtrC());
				if (line.Length() && line[line.Length() - 1] == '\r')
					line.Set(line.Left(line.Length() - 1));
				found = line.CompareF(aFile) == 0;
				}
			if (found)
				{
				for (TPtrC rest(text); rest.Length(); )
					{
					const TInt end = rest.Locate('\n');
					TPtrC line(end >= 0 ? rest.Left(end) : rest);
					rest.Set(end >= 0 ? rest.Mid(end + 1) : TPtrC());
					if (line.Length() && line[line.Length() - 1] == '\r')
						line.Set(line.Left(line.Length() - 1));
					if (line.Length() && line[0] == '#')
						{
						name = line.Mid(1).Left(name.MaxLength());
						continue;
						}
					if (!line.Length())
						continue;
					fs.SetAtt(line, 0, KEntryAttReadOnly);
					if (fs.Delete(line) == KErrNone)
						++removed;
					// the folders it leaves empty, up to the drive's own (RmDir fails on one that is not)
					TFileName dir(TParsePtrC(line).DriveAndPath());
					while (dir.Length() > 3 && fs.RmDir(dir) == KErrNone)
						{
						dir.SetLength(dir.Length() - 1);
						dir.SetLength(dir.LocateReverse('\\') + 1);
						}
					}
				fs.Delete(list);
				}
			delete b;
			}
		delete lists;
		}
	fs.Close();
	TBuf<160> line;
	if (found)
		{
		if (!name.Length())
			name = FPTXT("the package", "החבילה");
		line.Format(FPTXT("Removed %S: %d files", "%S הוסר: %d קבצים"), &name, removed);
		}
	else
		{
		line = FPTXT("Not removed: not installed by this phone's installer", "לא הוסר: לא הותקן על ידי המתקין של הטלפון");
		err = KErrNotFound;
		}
	RDebug::Print(_L("fpinstall: %S"), &line);
	if (err == KErrNone)
		SyncMidlets();
	Result(line);
	return err;
	}

TInt Run()
	{
	TFileName package;
	User::CommandLine(package);
	package.Trim();
	if (package.Left(8).CompareF(_L("-remove ")) == 0)
		{
		TPtrC file(package.Mid(8));
		if (file.Length() >= 2 && file[0] == '"' && file[file.Length() - 1] == '"')
			file.Set(file.Mid(1, file.Length() - 2));
		RDebug::Print(_L("fpinstall: remove the package of %S"), &file);
		return RunRemove(file);
		}
	if (package.Length() >= 2 && package[0] == '"' && package[package.Length() - 1] == '"')
		package = package.Mid(1, package.Length() - 2);
	RDebug::Print(_L("fpinstall: %S"), &package);
	if (FpJava::IsMidletPackage(package))
		return RunMidlet(package);
	CInstaller* installer = new CInstaller;
	if (!installer)
		return KErrNoMemory;
	TRAPD(err, installer->InstallL(package));
	TBuf<160> line;
	if (err == KErrNone)
		line.Format(FPTXT("Installed %S: %d files on %c:", "%S הותקן: %d קבצים ב-%c:"), &installer->Name(), installer->Files(),
			TUint(installer->Drive()));
	else if (installer->Why().Length())
		line.Format(FPTXT("Not installed: %S", "לא הותקן: %S"), &installer->Why());
	else
		line.Format(FPTXT("Not installed (error %d) after %d files", "לא הותקן (שגיאה %d) אחרי %d קבצים"), err, installer->Files());
	RDebug::Print(_L("fpinstall: %S"), &line);
	Result(line);
	delete installer;
	return err;
	}
}

GLDEF_C TInt E32Main()
	{
	__UHEAP_MARK;
	// the background's priority: the installing keeps the processor busy, and at a foreground priority it starved
	// AknCapServer, which draws the progress note (2026-12-04, the emulator: the note came up only once the files
	// were written, its bar not moving, and from eshell not at all)
	RProcess().SetPriority(EPriorityBackground);
	CTrapCleanup* cleanup = CTrapCleanup::New();
	TInt err = KErrNoMemory;
	if (cleanup)
		{
		err = Run();
		delete cleanup;
		}
	__UHEAP_MARKEND;
	return err;
	}
