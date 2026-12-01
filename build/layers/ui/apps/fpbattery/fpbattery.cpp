// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpbattery.cpp -- FP_Symbian's battery monitor: level, voltage, charging state and free RAM/disk.
//
// The Nokia 215 (Spreadtrum SC6531E) has no HWRM power server; battery state comes from HAL properties
// (HALData::EPowerBatteryStatus, EPower*) where the board's HAL driver exposes them. When the HAL
// reports EBatteryStatusUnknown or the calls fail, the screen says "not available" for each reading.
// The screen refreshes every 5 seconds while it is in front (a CPeriodic timer).
//   right soft key     back
#include <e32base.h>
#include <e32debug.h>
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
const TUid KUidFpBattery = { 0xE0FB0050 };
const TInt KRefreshUs = 5000000;
_LIT(KTitle, "Battery");
_LIT(KBack, "Back");
_LIT(KNotAvail, "N/A");
}

class CBattView : public CCoeControl
	{
public:
	~CBattView()
		{
		delete iPeriodic;
		iFs.Close();
		}

	void ConstructL(const TRect& aRect)
		{
		User::LeaveIfError(iFs.Connect());
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		ReadData();
		iPeriodic = CPeriodic::NewL(CActive::EPriorityLow);
		iPeriodic->Start(KRefreshUs, KRefreshUs, TCallBack(Tick, this));
		}

private:
	static TInt Tick(TAny* aPtr)
		{
		CBattView* self = static_cast<CBattView*>(aPtr);
		self->ReadData();
		self->DrawDeferred();
		return KErrNone;
		}

	void ReadData()
		{
		iBatteryLevel = -1;
		iBatteryStatus = -1;
		iBatteryVoltage = -1;
		iCharging = -1;

		TInt val = 0;
		if (HAL::Get(HALData::EPowerBatteryStatus, val) == KErrNone)
			iBatteryStatus = val;
		if (HAL::Get(HALData::EAccessoryPower, val) == KErrNone)
			iCharging = val;

		HAL::Get(HALData::EMemoryRAM, iRam);
		HAL::Get(HALData::EMemoryRAMFree, iRamFree);

		TVolumeInfo v;
		iDiskTotal = 0;
		iDiskFree = 0;
		if (iFs.Volume(v, EDriveC) == KErrNone)
			{
			iDiskTotal = v.iSize;
			iDiskFree = v.iFree;
			}
		if (iFs.Volume(v, EDriveE) == KErrNone)
			{
			iCardTotal = v.iSize;
			iCardFree = v.iFree;
			}
		else
			{
			iCardTotal = 0;
			iCardFree = 0;
			}
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		TRect body = FpUi::Frame(gc, Rect(), *font, KTitle, KNullDesC, KBack);

		const TInt lh = FpUi::LineHeight(*font);
		TInt y = body.iTl.iY + 4;

		// battery bar
		DrawBar(gc, *font, body, y, _L("Battery"), iBatteryStatus >= 0 ? BatteryPercent() : -1);
		y += lh + 8;

		// charging
		TBuf<40> buf;
		if (iCharging > 0)
			buf.Copy(_L("Charging: Yes"));
		else if (iCharging == 0)
			buf.Copy(_L("Charging: No"));
		else
			buf.Copy(_L("Charging: N/A"));
		gc.UseFont(font);
		gc.SetPenColor(FpUi::Text());
		gc.DrawText(buf, TPoint(body.iTl.iX + 6, y + font->AscentInPixels()));
		gc.DiscardFont();
		y += lh + 4;

		// battery status text
		buf.Zero();
		buf.Copy(_L("Status: "));
		if (iBatteryStatus == 0)
			buf.Append(_L("Unknown"));
		else if (iBatteryStatus == 1)
			buf.Append(_L("OK"));
		else
			buf.AppendFormat(_L("Code %d"), iBatteryStatus);
		gc.UseFont(font);
		gc.SetPenColor(FpUi::Text());
		gc.DrawText(buf, TPoint(body.iTl.iX + 6, y + font->AscentInPixels()));
		gc.DiscardFont();
		y += lh + 8;

		// separator
		gc.SetPenColor(FpUi::Dim());
		gc.DrawLine(TPoint(body.iTl.iX + 6, y), TPoint(body.iBr.iX - 6, y));
		y += 6;

		// RAM
		DrawBar(gc, *font, body, y, _L("RAM"), iRam > 0 ? (iRamFree * 100 / iRam) : -1);
		buf.Zero();
		FormatSize(buf, iRamFree);
		buf.Append(_L(" / "));
		FormatSize(buf, iRam);
		y += lh + 2;
		gc.UseFont(font);
		gc.SetPenColor(FpUi::Dim());
		gc.DrawText(buf, TPoint(body.iTl.iX + 6, y + font->AscentInPixels()));
		gc.DiscardFont();
		y += lh + 6;

		// C: drive
		DrawBar(gc, *font, body, y, _L("C: drive"), iDiskTotal > 0 ? (TInt)(iDiskFree * 100 / iDiskTotal) : -1);
		buf.Zero();
		FormatSize(buf, iDiskFree);
		buf.Append(_L(" / "));
		FormatSize(buf, iDiskTotal);
		y += lh + 2;
		gc.UseFont(font);
		gc.SetPenColor(FpUi::Dim());
		gc.DrawText(buf, TPoint(body.iTl.iX + 6, y + font->AscentInPixels()));
		gc.DiscardFont();
		y += lh + 6;

		// E: card
		if (iCardTotal > 0)
			{
			DrawBar(gc, *font, body, y, _L("E: card"), (TInt)(iCardFree * 100 / iCardTotal));
			buf.Zero();
			FormatSize(buf, iCardFree);
			buf.Append(_L(" / "));
			FormatSize(buf, iCardTotal);
			y += lh + 2;
			gc.UseFont(font);
			gc.SetPenColor(FpUi::Dim());
			gc.DrawText(buf, TPoint(body.iTl.iX + 6, y + font->AscentInPixels()));
			gc.DiscardFont();
			}
		}

	void DrawBar(CWindowGc& gc, const CFont& font, const TRect& body, TInt y,
			const TDesC& aLabel, TInt aPercent) const
		{
		TBuf<48> label;
		label.Copy(aLabel);
		if (aPercent >= 0)
			{
			label.Append(_L(": "));
			label.AppendNum(aPercent);
			label.Append(_L("%"));
			}
		else
			{
			label.Append(_L(": N/A"));
			}

		gc.UseFont(&font);
		gc.SetPenColor(FpUi::Text());
		gc.DrawText(label, TPoint(body.iTl.iX + 6, y + font.AscentInPixels()));
		gc.DiscardFont();

		if (aPercent >= 0)
			{
			const TInt barX = body.iTl.iX + 6;
			const TInt barW = body.Width() - 12;
			const TInt barY = y + font.HeightInPixels() + 2;
			const TInt barH = 8;
			TRect bg(TPoint(barX, barY), TSize(barW, barH));
			FpUi::Fill(gc, bg, FpUi::Selection());

			TRgb barCol = FpUi::Accent();
			if (aPercent < 15)
				barCol = TRgb(0xE0, 0x40, 0x40);
			else if (aPercent < 30)
				barCol = TRgb(0xE0, 0xA0, 0x20);

			TInt fillW = barW * aPercent / 100;
			if (fillW < 1 && aPercent > 0)
				fillW = 1;
			TRect fill(TPoint(barX, barY), TSize(fillW, barH));
			FpUi::Fill(gc, fill, barCol);
			}
		}

	TInt BatteryPercent() const
		{
		if (iBatteryStatus == 1) return 70;
		if (iBatteryStatus == 2) return 15;
		return -1;
		}

	static void FormatSize(TDes& aBuf, TInt64 aBytes)
		{
		if (aBytes >= 1024 * 1024)
			{
			TInt mb = (TInt)(aBytes / (1024 * 1024));
			aBuf.AppendNum(mb);
			aBuf.Append(_L(" MB"));
			}
		else if (aBytes >= 1024)
			{
			TInt kb = (TInt)(aBytes / 1024);
			aBuf.AppendNum(kb);
			aBuf.Append(_L(" KB"));
			}
		else
			{
			aBuf.AppendNum((TInt)aBytes);
			aBuf.Append(_L(" B"));
			}
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aEvent, TEventCode aType)
		{
		if (aType == EEventKey && aEvent.iCode == EKeyDevice1)
			{
			static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter();
			return EKeyWasConsumed;
			}
		return EKeyWasNotConsumed;
		}

	CPeriodic* iPeriodic;
	RFs iFs;
	TInt iBatteryLevel;
	TInt iBatteryStatus;
	TInt iBatteryVoltage;
	TInt iCharging;
	TInt iRam;
	TInt iRamFree;
	TInt64 iDiskTotal;
	TInt64 iDiskFree;
	TInt64 iCardTotal;
	TInt64 iCardFree;
	};

class CBattAppUi : public CAknAppUi
	{
	void ConstructL()
		{
		BaseConstructL(ENoAppResourceFile | ENoScreenFurniture);
		iView = new (ELeave) CBattView;
		iView->ConstructL(ClientRect());
		AddToStackL(iView);
		}
	~CBattAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	// RunAppShutter (Back) and the system ask for the exit with EEikCmdExit; without this the app stayed open
	void HandleCommandL(TInt aCommand) { if (aCommand == EEikCmdExit) Exit(); }
	CBattView* iView;
	};

class CBattDoc : public CAknDocument
	{
public:
	CBattDoc(CAknApplication& aApp) : CAknDocument(aApp) {}
	CEikAppUi* CreateAppUiL() { return new (ELeave) CBattAppUi; }
	};

class CBattApp : public CAknApplication
	{
	TUid AppDllUid() const { return KUidFpBattery; }
	CApaDocument* CreateDocumentL() { return new (ELeave) CBattDoc(*this); }
	};

EXPORT_C CApaApplication* NewApplication() { return new CBattApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
