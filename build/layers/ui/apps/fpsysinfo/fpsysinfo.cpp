// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpsysinfo.cpp -- system information viewer using HAL and RFs.
//
// Keys:
//   up / down            scroll
//   left soft key        refresh
//   right soft key       exit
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
#include "fpui.h"

namespace
{
const TUid KUidSysInfo = { 0xE0FB0071 };
const TInt KMaxLines = 40;
}

class CSysInfoView : public CCoeControl
	{
public:
	void ConstructL(const TRect& aRect)
		{
		CreateWindowL(); SetRect(aRect); ActivateL();
		Refresh();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;
		if (aKey.iCode == EKeyDevice1)
			{ static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter(); return EKeyWasConsumed; }
		if (aKey.iCode == EKeyDevice0)
			{ Refresh(); DrawDeferred(); return EKeyWasConsumed; }
		if (aKey.iCode == EKeyUpArrow)
			{ if (iTop > 0) iTop--; DrawDeferred(); return EKeyWasConsumed; }
		if (aKey.iCode == EKeyDownArrow)
			{ if (iTop < iCount - 1) iTop++; DrawDeferred(); return EKeyWasConsumed; }
		return EKeyWasNotConsumed;
		}

private:
	void AddLine(const TDesC& aLabel, const TDesC& aVal)
		{
		if (iCount >= KMaxLines) return;
		iLines[iCount].Copy(aLabel.Left(20));
		iLines[iCount].Append(_L(": "));
		iLines[iCount].Append(aVal.Left(30));
		iCount++;
		}
	void AddLine(const TDesC& aLabel, TInt aVal)
		{
		TBuf<20> v; v.Num(aVal);
		AddLine(aLabel, v);
		}

	void Refresh()
		{
		iCount = 0; iTop = 0;

		// OS version
		TVersion ver = User::Version();
		TBuf<30> vbuf;
		vbuf.Format(_L("%d.%d build %d"), ver.iMajor, ver.iMinor, ver.iBuild);
		AddLine(_L("OS"), vbuf);

		// date/time
		TTime now; now.HomeTime();
		TBuf<30> tbuf;
		TRAP_IGNORE(now.FormatL(tbuf, _L("%D%M%Y %H:%T:%S")));
		AddLine(_L("Time"), tbuf);

		// uptime
		TUint ticks = User::NTickCount();
		TUint secs = ticks / 64; // ~64 Hz tick
		TBuf<30> upBuf;
		upBuf.Format(_L("%dh %dm %ds"), secs/3600, (secs%3600)/60, secs%60);
		AddLine(_L("Uptime"), upBuf);

		// HAL info
		TInt val = 0;
		if (HAL::Get(HALData::EMachineUid, val) == KErrNone) { TBuf<20> h; h.Format(_L("0x%08X"), val); AddLine(_L("Machine UID"), h); }
		if (HAL::Get(HALData::ECPUSpeed, val) == KErrNone) AddLine(_L("CPU (kHz)"), val);
		if (HAL::Get(HALData::EDisplayXPixels, val) == KErrNone) AddLine(_L("Screen W"), val);
		if (HAL::Get(HALData::EDisplayYPixels, val) == KErrNone) AddLine(_L("Screen H"), val);
		if (HAL::Get(HALData::EDisplayColors, val) == KErrNone) AddLine(_L("Colors"), val);

		// memory
		TMemoryInfoV1Buf memBuf;
		if (UserHal::MemoryInfo(memBuf) == KErrNone)
			{
			TBuf<20> ramTotal; ramTotal.Format(_L("%d KB"), (TInt)(memBuf().iTotalRamInBytes / 1024));
			TBuf<20> ramFree;  ramFree.Format(_L("%d KB"), (TInt)(memBuf().iFreeRamInBytes / 1024));
			AddLine(_L("RAM Total"), ramTotal);
			AddLine(_L("RAM Free"), ramFree);
			TBuf<20> romSz; romSz.Format(_L("%d KB"), (TInt)(memBuf().iTotalRomInBytes / 1024));
			AddLine(_L("ROM"), romSz);
			}

		if (HAL::Get(HALData::EKeyboard, val) == KErrNone) AddLine(_L("Keyboard"), val);
		if (HAL::Get(HALData::ELanguageIndex, val) == KErrNone) AddLine(_L("Language"), val);

		// drive info
		RFs& fs = iCoeEnv->FsSession();
		TVolumeInfo vol;
		if (fs.Volume(vol, EDriveC) == KErrNone)
			{
			TBuf<30> cInfo;
			cInfo.Format(_L("%d/%d MB"), (TInt)(vol.iFree/1048576), (TInt)(vol.iSize/1048576));
			AddLine(_L("C: free/total"), cInfo);
			}
		if (fs.Volume(vol, EDriveE) == KErrNone)
			{
			TBuf<30> eInfo;
			eInfo.Format(_L("%d/%d MB"), (TInt)(vol.iFree/1048576), (TInt)(vol.iSize/1048576));
			AddLine(_L("E: free/total"), eInfo);
			}
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);
		TRect body = FpUi::Frame(gc, Rect(), *font, _L("System Info"), _L("Refresh"), _L("Exit"));

		TInt rows = body.Height() / lh;
		for (TInt i = 0; i < rows && (iTop + i) < iCount; i++)
			{
			TRect row(TPoint(body.iTl.iX, body.iTl.iY + i * lh), TSize(body.Width(), lh));
			// alternate subtle background
			if (i % 2 == 0) FpUi::Fill(gc, row, TRgb(0x14, 0x1C, 0x2A));
			FpUi::Text(gc, *font, row, iLines[iTop + i], -1, FpUi::Text());
			}
		}

	TBuf<60> iLines[KMaxLines];
	TInt iCount;
	TInt iTop;
	};

class CSysInfoAppUi : public CAknAppUi
	{ void ConstructL(){BaseConstructL(ENoAppResourceFile|ENoScreenFurniture);iView=new(ELeave)CSysInfoView;iView->ConstructL(ClientRect());AddToStackL(iView);}
	  ~CSysInfoAppUi(){if(iView){RemoveFromStack(iView);delete iView;}}
	  // RunAppShutter (Exit) and the system ask for the exit with EEikCmdExit; without this the app stayed open
	  void HandleCommandL(TInt aCommand) { if (aCommand == EEikCmdExit) Exit(); }
	  CSysInfoView* iView; };
class CSysInfoDoc : public CAknDocument { public: CSysInfoDoc(CAknApplication& a):CAknDocument(a){} CEikAppUi* CreateAppUiL(){return new(ELeave)CSysInfoAppUi;} };
class CSysInfoApp : public CAknApplication { TUid AppDllUid() const{return KUidSysInfo;} CApaDocument* CreateDocumentL(){return new(ELeave)CSysInfoDoc(*this);} };
EXPORT_C CApaApplication* NewApplication() { return new CSysInfoApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
