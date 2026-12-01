// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpmem.cpp -- FP_Symbian's "Memory": where drive C: is, and moving it to the memory card.
//
// Why (2026-11-30, the user: installing to C: as the packages say, as on a Nokia, so that programs like Quickoffice,
// which look for their data on C:, work): on the Nokia 215, C: is a 4 MB RAM drive that every start empties. With
// \FPSYM\C.IMG on the memory card, the kernel makes that file C: at start (boards/ums9117 specific/sdcard.cpp), and
// what is put on C: stays. This application makes the file: 64 MB, a FAT16 image whose head (the boot sector, the
// FATs, the root and the bitmap font that must be on C:) is in the ROM, \resource\fpsym\cimage64.head
// (kernel/mkcdrive.py); the rest of the file is free space. It is hidden and a system file, so that a file browser
// does not show or delete it by accident.
//   left soft key     the action shown (move C: to the card / back to the phone's RAM), from the next start
//   right soft key    back
// The emulator's C: is a disk image already, and it has no memory card: there this only shows where C: is.
#include <e32base.h>
#include <e32debug.h>
#include <f32file.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include "fpui.h"

namespace
{
const TUid KUidFpMem = { 0xE0FB0039 };
_LIT(KImage, "E:\\FPSYM\\C.IMG");
_LIT(KImageOff, "E:\\FPSYM\\C.OFF");			// moved back to the RAM drive: kept, not used
_LIT(KFolder, "E:\\FPSYM\\");
_LIT(KHead, "Z:\\resource\\fpsym\\cimage64.head");
const TInt KImageBytes = 64 << 20;

enum TAction { EActNone, EActMake, EActUseCard, EActUseRam, EActUndo };
}

class CMemView : public CCoeControl
	{
public:
	~CMemView()
		{
		iFs.Close();
		}

	void ConstructL(const TRect& aRect)
		{
		User::LeaveIfError(iFs.Connect());
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		Reload();
		}

	void Reload()
		{
		TDriveInfo c;
		iCOnCard = iFs.Drive(c, EDriveC) == KErrNone && c.iType != EMediaRam;
		TVolumeInfo v;
		iCSize = iFs.Volume(v, EDriveC) == KErrNone ? v.iSize : 0;
		iCFree = iCSize ? v.iFree : 0;
		iCard = iFs.Volume(v, EDriveE) == KErrNone;
		iCardSize = iCard ? v.iSize : 0;
		iCardFree = iCard ? v.iFree : 0;
		TEntry e;
		iImage = iCard && iFs.Entry(KImage, e) == KErrNone;
		iImageOff = iCard && iFs.Entry(KImageOff, e) == KErrNone;
		TEntry z;
		iHead = iFs.Entry(KHead, z) == KErrNone;
		// the one action this state has
		iAction = EActNone;
		if (iCOnCard && iImage)
			iAction = EActUseRam;
		else if (!iCOnCard && iImage)
			iAction = EActUndo;
		else if (!iCOnCard && iImageOff)
			iAction = EActUseCard;
		else if (!iCOnCard && iCard && iHead)
			iAction = EActMake;
		DrawDeferred();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey)
			return EKeyWasNotConsumed;
		if (aKey.iCode == EKeyDevice0 && iAction != EActNone)
			Act();
		else if (aKey.iCode == EKeyDevice1 || aKey.iCode == EKeyBackspace)
			static_cast<CAknAppUi*>(iCoeEnv->AppUi())->Exit();
		return EKeyWasConsumed;
		}

private:
	void Act()
		{
		TInt r = KErrNone;
		switch (iAction)
			{
		case EActMake:
			iMessage = _L("Making the file...");
			DrawNow();
			r = MakeImage();
			iMessage = r == KErrNone ? _L("Done: C: on the card from the next start") : _L("Not made");
			break;
		case EActUseCard:
			r = iFs.Rename(KImageOff, KImage);
			iMessage = _L("C: on the card from the next start");
			break;
		case EActUseRam:
		case EActUndo:
			r = iFs.Rename(KImage, KImageOff);
			iMessage = _L("C: in the phone's RAM from the next start");
			break;
		default:
			break;
			}
		if (r != KErrNone)
			iMessage.Format(_L("Error %d"), r);
		RDebug::Print(_L("fpmem: %S"), &iMessage);
		Reload();
		}

	// E:\FPSYM\C.IMG: 64 MB, the head written at its start; hidden and a system file
	TInt MakeImage()
		{
		TVolumeInfo v;
		if (iFs.Volume(v, EDriveE) != KErrNone || v.iFree < TInt64(KImageBytes) + (4 << 20))
			return KErrDiskFull;
		RFile head;
		TInt r = head.Open(iFs, KHead, EFileRead | EFileShareReadersOnly);
		if (r != KErrNone)
			return r;
		TInt headSize = 0;
		head.Size(headSize);
		HBufC8* buf = HBufC8::New(headSize);
		if (!buf)
			{
			head.Close();
			return KErrNoMemory;
			}
		TPtr8 p = buf->Des();
		r = head.Read(p);
		head.Close();
		const TInt md = iFs.MkDirAll(KFolder);
		RFile img;
		if (r == KErrNone && md != KErrNone && md != KErrAlreadyExists)
			r = md;
		if (r == KErrNone)
			r = img.Create(iFs, KImage, EFileWrite);
		if (r == KErrNone)
			{
			r = img.SetSize(KImageBytes);
			if (r == KErrNone)
				r = img.Write(0, p);
			if (r == KErrNone)
				r = img.Flush();
			img.Close();
			if (r == KErrNone)
				r = iFs.SetAtt(KImage, KEntryAttHidden | KEntryAttSystem, 0);
			else
				iFs.Delete(KImage);
			}
		delete buf;
		RDebug::Printf("fpmem: made the card's C: image -> %d", r);
		return r;
		}

	void Draw(const TRect& /*aRect*/) const
		{
		CWindowGc& gc = SystemGc();
		const CFont& font = *iCoeEnv->NormalFont();
		const TInt line = FpUi::LineHeight(font);
		TPtrC left;
		switch (iAction)
			{
		case EActMake:		left.Set(_L("Use card")); break;
		case EActUseCard:	left.Set(_L("Use card")); break;
		case EActUseRam:	left.Set(_L("Use RAM")); break;
		case EActUndo:		left.Set(_L("Undo")); break;
		default:		break;
			}
		const TRect body = FpUi::Frame(gc, Rect(), font, _L("Memory"), left, _L("Back"));
		TInt y = body.iTl.iY;
		TBuf<64> s;
		const TRect r0(TPoint(body.iTl.iX, y), TSize(body.Width(), line));
		FpUi::Text(gc, font, r0, _L("Phone memory (C:)"), -1, FpUi::Accent());
		y += line;
		Line(gc, font, y, line, body, !iCOnCard ? _L("Phone RAM, emptied at start") :
			iImage ? _L("On the memory card") : _L("Kept between starts"));
		s.Format(_L("%d MB free of %d MB"), I64INT(iCFree >> 20), I64INT(iCSize >> 20));
		Line(gc, font, y, line, body, s);
		y += line / 2;
		const TRect r1(TPoint(body.iTl.iX, y), TSize(body.Width(), line));
		FpUi::Text(gc, font, r1, _L("Memory card (E:)"), -1, FpUi::Accent());
		y += line;
		if (iCard)
			{
			s.Format(_L("%d MB free of %d MB"), I64INT(iCardFree >> 20), I64INT(iCardSize >> 20));
			Line(gc, font, y, line, body, s);
			}
		else
			Line(gc, font, y, line, body, _L("No memory card"));
		y += line / 2;
		TPtrC next;
		switch (iAction)
			{
		case EActMake:		next.Set(_L("Use card: C: in a 64 MB file")); break;
		case EActUseCard:	next.Set(_L("Use card: C: on the card again")); break;
		case EActUseRam:	next.Set(_L("Use RAM: C: back in RAM")); break;
		case EActUndo:		next.Set(_L("Card from the next start")); break;
		default:		break;
			}
		if (next.Length())
			Line(gc, font, y, line, body, next);
		if (iMessage.Length())
			Line(gc, font, y, line, body, iMessage);
		}

	static void Line(CWindowGc& aGc, const CFont& aFont, TInt& aY, TInt aLine, const TRect& aBody, const TDesC& aText)
		{
		if (aY + aLine > aBody.iBr.iY)
			return;
		FpUi::Text(aGc, aFont, TRect(TPoint(aBody.iTl.iX, aY), TSize(aBody.Width(), aLine)), aText, -1,
			FpUi::Text());
		aY += aLine;
		}

	RFs iFs;
	TBool iCOnCard, iCard, iImage, iImageOff, iHead;
	TInt64 iCSize, iCFree, iCardSize, iCardFree;
	TAction iAction;
	TBuf<64> iMessage;
	};

class CMemAppUi : public CAknAppUi
	{
public:
	void ConstructL()
		{
		BaseConstructL(ENoAppResourceFile | ENoScreenFurniture);
		iView = new (ELeave) CMemView;
		iView->SetMopParent(this);
		iView->ConstructL(ApplicationRect());
		AddToStackL(iView);
		}
	~CMemAppUi()
		{
		if (iView)
			{
			RemoveFromStack(iView);
			delete iView;
			}
		}
	void HandleCommandL(TInt /*aCommand*/) { Exit(); }
	void HandleForegroundEventL(TBool aForeground)
		{
		CAknAppUi::HandleForegroundEventL(aForeground);
		if (aForeground && iView)
			iView->Reload();
		}
private:
	CMemView* iView;
	};

class CMemDocument : public CAknDocument
	{
public:
	CMemDocument(CEikApplication& aApp) : CAknDocument(aApp) {}
private:
	CEikAppUi* CreateAppUiL() { return new (ELeave) CMemAppUi; }
	};

class CMemApplication : public CAknApplication
	{
private:
	TUid AppDllUid() const { return KUidFpMem; }
	CApaDocument* CreateDocumentL() { return new (ELeave) CMemDocument(*this); }
	};

static CApaApplication* NewApplication()
	{
	return new CMemApplication;
	}

GLDEF_C TInt E32Main()
	{
	return EikStart::RunApplication(NewApplication);
	}
