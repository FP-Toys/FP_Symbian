// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpsysinfo.cpp -- system information viewer using HAL and RFs.
//
// An S60 application since 2026-12-09 (the user: our applications should look like S60's): the title in the status
// pane, an S60 list of two lines a row (the name, and its value under it), Options (Refresh, Exit) and Exit on the
// soft keys. The texts are in fpsysinfo.rss; the Hebrew ones come from i18n/hebrew.xlsx (fpsysinfo.r57).
#include <e32base.h>
#include <e32debug.h>
#include <e32hal.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <f32file.h>
#include <hal.h>
#include <aknlists.h>
#include <akntitle.h>
#include <eikmenub.h>
#include <badesca.h>
#include <avkon.hrh>
#include <eikon.hrh>
#include <fpsysinfo.rsg>
#include "fpsysinfo.hrh"
#include "fpui.h"

namespace
{
const TUid KUidSysInfo = { 0xE0FB0071 };
}

class CSysInfoView : public CCoeControl
	{
public:
	~CSysInfoView()
		{
		delete iList;
		delete iStrings;
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		iStrings = iCoeEnv->ReadDesCArrayResourceL(R_FPSYSINFO_STRINGS);
		iList = new (ELeave) CAknDoubleStyleListBox;
		iList->SetContainerWindowL(*this);
		iList->ConstructL(this, EAknListBoxViewerFlags);
		iList->CreateScrollBarFrameL(ETrue);
		iList->ScrollBarFrame()->SetScrollBarVisibilityL(CEikScrollBarFrame::EOff, CEikScrollBarFrame::EAuto);
		SetRect(aRect);
		ActivateL();
		SetTitleL();
		RefreshL();
		}

	void RefreshL()
		{
		CDesCArray* items = static_cast<CDesCArray*>(iList->Model()->ItemTextArray());
		const TInt current = items->Count() ? iList->CurrentItemIndex() : 0;
		items->Reset();
		FillL(*items);
		iList->HandleItemAdditionL();
		if (items->Count())
			iList->SetCurrentItemIndex(Min(Max(current, 0), items->Count() - 1));
		iList->DrawDeferred();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType == EEventKey && FpUi::IsSelect(aKey.iCode))
			{
			// the selection key opens Options, as in S60's viewers
			iEikonEnv->AppUiFactory()->MenuBar()->TryDisplayMenuBarL();
			return EKeyWasConsumed;
			}
		return iList->OfferKeyEventL(aKey, aType);
		}

private:
	TInt CountComponentControls() const { return iList ? 1 : 0; }
	CCoeControl* ComponentControl(TInt) const { return iList; }
	void SizeChanged() { if (iList) iList->SetRect(Rect()); }
	void HandleResourceChange(TInt aType)
		{
		CCoeControl::HandleResourceChange(aType);
		if (aType == KEikDynamicLayoutVariantSwitch)
			SetRect(static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->ClientRect());
		}

	TPtrC Str(TInt aIndex) const
		{
		return iStrings && aIndex < iStrings->Count() ? TPtrC((*iStrings)[aIndex]) : TPtrC(KNullDesC);
		}

	void SetTitleL()
		{
		CEikStatusPane* sp = iEikonEnv->AppUiFactory()->StatusPane();
		if (!sp) return;
		CAknTitlePane* title = static_cast<CAknTitlePane*>(sp->ControlL(TUid::Uid(EEikStatusPaneUidTitle)));
		title->SetTextL(Str(EFpSysStrTitle));
		}

	// a row: "\tname\tvalue\t" (CAknDoubleStyleListBox)
	static void AddL(CDesCArray& aItems, const TDesC& aLabel, const TDesC& aValue)
		{
		TBuf<128> row;
		row.Append('\t');
		row.Append(aLabel.Left(50));
		row.Append('\t');
		row.Append(aValue.Left(70));
		row.Append('\t');
		aItems.AppendL(row);
		}
	static void AddL(CDesCArray& aItems, const TDesC& aLabel, TInt aValue)
		{
		TBuf<20> v;
		v.Num(aValue);
		AddL(aItems, aLabel, v);
		}

	// FP_Symbian's own version (2026-12-02): the first line of Z:\resource\versions\sw.txt ("V 0.0.3"), which the
	// build writes from build/boards/ums9117/VERSION; the Symbian release under it is the kernel's build
	void FpVersion(TDes& aVersion) const
		{
		aVersion.Copy(_L("?"));
		RFile f;
		if (f.Open(iCoeEnv->FsSession(), _L("Z:\\resource\\versions\\sw.txt"), EFileRead | EFileShareReadersOnly)
				!= KErrNone)
			return;
		TBuf8<128> raw;
		f.Read(raw);
		f.Close();
		// UTF-16 with a byte order mark: the characters up to the first line end, after "V "
		TBuf<64> first;
		for (TInt i = 2; i + 1 < raw.Length(); i += 2)
			{
			const TUint16 c = TUint16(raw[i] | (raw[i + 1] << 8));
			if (c == '\n' || c == '\r' || first.Length() == first.MaxLength())
				break;
			first.Append(c);
			}
		if (first.Left(2) == _L("V "))
			first.Delete(0, 2);
		if (first.Length())
			aVersion = first.Left(aVersion.MaxLength());
		}

	void FillL(CDesCArray& aItems)
		{
		TBuf<64> value;
		FpVersion(value);
		AddL(aItems, Str(EFpSysStrVersion), value);
		const TVersion kv = User::Version();
		value.Format(Str(EFpSysStrBasedOnValue), kv.iBuild);
		AddL(aItems, Str(EFpSysStrBasedOn), value);
		// EKA2: the kernel and user library's own version (User::Version)
		value.Format(Str(EFpSysStrKernelValue), kv.iMajor, kv.iMinor, kv.iBuild);
		AddL(aItems, Str(EFpSysStrKernel), value);

		TTime now;
		now.HomeTime();
		value.Zero();
		TRAP_IGNORE(now.FormatL(value, _L("%D%M%Y%/0%1%/1%2%/2%3%/3 %H:%T:%S")));
		AddL(aItems, Str(EFpSysStrTime), value);

		const TUint secs = User::NTickCount() / 64;		// ~64 Hz tick
		value.Format(Str(EFpSysStrUptimeValue), secs / 3600, (secs % 3600) / 60, secs % 60);
		AddL(aItems, Str(EFpSysStrUptime), value);

		TInt val = 0;
		if (HAL::Get(HALData::EMachineUid, val) == KErrNone)
			{
			value.Format(_L("0x%08X"), val);
			AddL(aItems, Str(EFpSysStrMachineUid), value);
			}
		if (HAL::Get(HALData::ECPUSpeed, val) == KErrNone) AddL(aItems, Str(EFpSysStrCpu), val);
		if (HAL::Get(HALData::EDisplayXPixels, val) == KErrNone) AddL(aItems, Str(EFpSysStrScreenWidth), val);
		if (HAL::Get(HALData::EDisplayYPixels, val) == KErrNone) AddL(aItems, Str(EFpSysStrScreenHeight), val);
		if (HAL::Get(HALData::EDisplayColors, val) == KErrNone) AddL(aItems, Str(EFpSysStrColours), val);

		TMemoryInfoV1Buf mem;
		if (UserHal::MemoryInfo(mem) == KErrNone)
			{
			value.Format(_L("%d KB"), TInt(mem().iTotalRamInBytes / 1024));
			AddL(aItems, Str(EFpSysStrRamTotal), value);
			value.Format(_L("%d KB"), TInt(mem().iFreeRamInBytes / 1024));
			AddL(aItems, Str(EFpSysStrRamFree), value);
			value.Format(_L("%d KB"), TInt(mem().iTotalRomInBytes / 1024));
			AddL(aItems, Str(EFpSysStrRom), value);
			}
		if (HAL::Get(HALData::EKeyboard, val) == KErrNone) AddL(aItems, Str(EFpSysStrKeyboard), val);
		if (HAL::Get(HALData::ELanguageIndex, val) == KErrNone) AddL(aItems, Str(EFpSysStrLanguage), val);

		RFs& fs = iCoeEnv->FsSession();
		TVolumeInfo vol;
		if (fs.Volume(vol, EDriveC) == KErrNone)
			{
			value.Format(_L("%d/%d MB"), TInt(vol.iFree / 1048576), TInt(vol.iSize / 1048576));
			AddL(aItems, Str(EFpSysStrDriveC), value);
			}
		if (fs.Volume(vol, EDriveE) == KErrNone)
			{
			value.Format(_L("%d/%d MB"), TInt(vol.iFree / 1048576), TInt(vol.iSize / 1048576));
			AddL(aItems, Str(EFpSysStrDriveE), value);
			}
		}

	CAknDoubleStyleListBox* iList;
	CDesCArray* iStrings;	// r_fpsysinfo_strings (TFpSysInfoString)
	};

class CSysInfoAppUi : public CAknAppUi
	{
public:
	void ConstructL()
		{
		BaseConstructL(EAknEnableSkin);
		iView = new (ELeave) CSysInfoView;
		iView->SetMopParent(this);
		iView->ConstructL(ClientRect());
		AddToStackL(iView);
		}
	~CSysInfoAppUi()
		{
		if (iView)
			{
			RemoveFromStack(iView);
			delete iView;
			}
		}
	void HandleCommandL(TInt aCommand)
		{
		switch (aCommand)
			{
		case EFpSysInfoCmdRefresh:
			if (iView) iView->RefreshL();
			break;
		case EEikCmdExit:
		case EAknCmdExit:
		case EAknSoftkeyExit:
		case EAknSoftkeyBack:
			Exit();
			break;
		default:
			break;
			}
		}
private:
	CSysInfoView* iView;
	};

class CSysInfoDoc : public CAknDocument
	{
public:
	CSysInfoDoc(CAknApplication& aApp) : CAknDocument(aApp) {}
	CEikAppUi* CreateAppUiL() { return new (ELeave) CSysInfoAppUi; }
	};

class CSysInfoApp : public CAknApplication
	{
	TUid AppDllUid() const { return KUidSysInfo; }
	CApaDocument* CreateDocumentL() { return new (ELeave) CSysInfoDoc(*this); }
	};

EXPORT_C CApaApplication* NewApplication() { return new CSysInfoApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
