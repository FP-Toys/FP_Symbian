// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpui.h -- FP_Symbian's own applications' look: one header, inline (the emitter links no static libraries).
//
// Our applications are full-screen CONE controls on CAknAppUi (ENoAppResourceFile | ENoScreenFurniture), as fphome:
// no resource file of their own, no S60 status pane or soft-key bar. Each draws a title band at the top and the
// soft-key labels at the bottom (left: options or the action, right: back), like a keypad phone. The keys they get
// (the Nokia 215's driver in its S60 mode, build/boards/ums9117/specific/keypad.cpp; QEMU's F5/F6/F7 on the
// emulator): EKeyDevice0 left soft key, EKeyDevice1 right soft key, EKeyDevice3 or EKeyOK the selection key, the
// arrows, the digits, '*' and '#'. The End key closes any application (fphome captures it).
#ifndef FPUI_H
#define FPUI_H

#include <e32std.h>
#include <gdi.h>
#include <w32std.h>
#include <e32keys.h>
#include <coemain.h>
#include <AknBidiTextUtils.h>
#include "fpsettings.h"
#include "fptext.h"		// FpUi::Hebrew, FPTXT: the texts in Hebrew

namespace FpUi
	{
	// the dark look (Settings > Personal > Display > Dark mode, 2026-12-06): read once per process from fpsettings.ini
	// (fpsettings.h); the home screen, which keeps running, sets it again when the file changes (SetDark)
	inline TInt& DarkState()	{ static TInt state = -1; return state; }
	inline TBool Dark()
		{
		TInt& s = DarkState();
		if (s < 0)
			{
			TFpSettings settings;
			if (CCoeEnv::Static())
				settings.Load(CCoeEnv::Static()->FsSession());
			s = settings.iDark ? 1 : 0;
			}
		return s != 0;
		}
	inline void SetDark(TBool aDark)	{ DarkState() = aDark ? 1 : 0; }
	inline TRgb Pick(TUint32 aLight, TUint32 aDark)
		{
		const TUint32 c = Dark() ? aDark : aLight;
		return TRgb(TInt(c >> 16) & 255, TInt(c >> 8) & 255, TInt(c) & 255);
		}

	// colours: the default skin's look (fpskin.py, docs/ui-roadmap.md step 1.3, 2026-12-02): a light background,
	// grey-blue texts as the skin's colour table has them (0x4b5879), the highlight light pink with a maroon text
	// (0x9c3958), the bands light gradients. The dark look: the dark skin's colours (fpskin.py --dark)
	inline TRgb Background()	{ return Pick(0xEEF2F7, 0x1B2230); }
	inline TRgb Band()			{ return Pick(0xFFFFFF, 0x2C3546); }
	inline TRgb SoftBand()		{ return Pick(0xDAE2EC, 0x252D3B); }
	inline TRgb Selection()		{ return Pick(0xF3DCE5, 0x5C2B40); }
	inline TRgb SelectionEdge()	{ return Pick(0xC0839B, 0xB9758F); }
	inline TRgb Text()			{ return Pick(0x4B5879, 0xD6DEE8); }
	inline TRgb TitleText()		{ return Pick(0x455A78, 0xE4EAF2); }
	inline TRgb SelectedText()	{ return Pick(0x9C3958, 0xF6C3D5); }
	inline TRgb Strong()		{ return Pick(0x2A3650, 0xF4F6FA); }
	inline TRgb Dim()			{ return Pick(0x8A96A8, 0x8494AA); }
	inline TRgb Accent()		{ return Pick(0x9C3958, 0xE5809F); }
	inline TRgb Panel()			{ return Pick(0xFBFCFE, 0x2A3242); }
	inline TRgb PanelEdge()		{ return Pick(0x8396B0, 0x62728A); }
	inline TRgb Stripe()		{ return Pick(0xE4EAF2, 0x232B39); }

	// a key event: is it the selection key (centre)?
	inline TBool IsSelect(TUint aCode)	{ return aCode == EKeyDevice3 || aCode == EKeyOK || aCode == EKeyEnter; }

	inline TInt LineHeight(const CFont& aFont)	{ return aFont.HeightInPixels() + 10; }

	inline void Fill(CWindowGc& aGc, const TRect& aRect, TRgb aColour)
		{
		aGc.SetPenStyle(CGraphicsContext::ENullPen);
		aGc.SetBrushStyle(CGraphicsContext::ESolidBrush);
		aGc.SetBrushColor(aColour);
		aGc.DrawRect(aRect);
		aGc.SetBrushStyle(CGraphicsContext::ENullBrush);
		aGc.SetPenStyle(CGraphicsContext::ESolidPen);
		}

	inline TRgb Mix(TRgb aA, TRgb aB, TInt aNum, TInt aDen)
		{
		if (aDen <= 0)
			return aA;
		return TRgb(aA.Red() + (aB.Red() - aA.Red()) * aNum / aDen, aA.Green() + (aB.Green() - aA.Green()) * aNum / aDen,
			aA.Blue() + (aB.Blue() - aA.Blue()) * aNum / aDen);
		}

	// a vertical gradient, one line a row
	inline void Gradient(CWindowGc& aGc, const TRect& aRect, TRgb aTop, TRgb aBottom)
		{
		const TInt h = aRect.Height();
		aGc.SetPenStyle(CGraphicsContext::ESolidPen);
		for (TInt y = 0; y < h; ++y)
			{
			aGc.SetPenColor(Mix(aTop, aBottom, y, h - 1));
			aGc.DrawLine(TPoint(aRect.iTl.iX, aRect.iTl.iY + y), TPoint(aRect.iBr.iX, aRect.iTl.iY + y));
			}
		}

	// the highlight of a list row: the skin's light pink with its maroon-pink edge
	inline void Highlight(CWindowGc& aGc, const TRect& aRect)
		{
		Gradient(aGc, aRect, Pick(0xFFFFFF, 0x6E3550), Selection());
		aGc.SetBrushStyle(CGraphicsContext::ENullBrush);
		aGc.SetPenColor(SelectionEdge());
		aGc.DrawRoundRect(aRect, TSize(4, 4));
		}

	// a popup panel (menus, dialogs): light, with a grey-blue edge
	inline void PopupPanel(CWindowGc& aGc, const TRect& aRect)
		{
		Gradient(aGc, aRect, Panel(), Pick(0xE8EEF5, 0x202837));
		aGc.SetBrushStyle(CGraphicsContext::ENullBrush);
		aGc.SetPenColor(PanelEdge());
		aGc.DrawRoundRect(aRect, TSize(6, 6));
		}

	// the side text starts on: 1 (right) when the device's language is Hebrew, else -1 (left); for FpUi::Text's aAlign
	inline TInt Leading()	{ return Hebrew() ? 1 : -1; }
	// does aText hold right-to-left letters (Hebrew, Arabic)
	inline TBool HasRtl(const TDesC& aText)
		{
		for (TInt i = 0; i < aText.Length(); ++i)
			if (aText[i] >= 0x0590 && aText[i] <= 0x08FF)
				return ETrue;
		return EFalse;
		}

	// text in a band: aAlign -1 left, 0 centre, 1 right
	inline void DrawIn(CWindowGc& aGc, const CFont& aFont, const TRect& aBand, const TDesC& aText, TInt aAlign,
			TRgb aColour);

	inline void Text(CWindowGc& aGc, const CFont& aFont, const TRect& aBand, const TDesC& aText, TInt aAlign,
			TRgb aColour)
		{
		// a line wider than its band is drawn in a smaller copy of the font (down to 55%): the system font, DejaVu
		// Sans Condensed since 2026-12-03 (Hebrew), is wider than the bitmap one these screens were laid out with
		const TInt room = aBand.Width() - 12;
		if (room > 0 && aFont.TextWidthInPixels(aText) > room && CCoeEnv::Static())
			{
			CWsScreenDevice& dev = *CCoeEnv::Static()->ScreenDevice();
			TFontSpec spec = aFont.FontSpecInTwips();
			const TInt full = spec.iHeight;
			for (TInt pc = 92; pc >= 55; pc -= 6)
				{
				spec.iHeight = full * pc / 100;
				CFont* f = NULL;
				if (dev.GetNearestFontInTwips(f, spec) != KErrNone || !f)
					break;
				if (f->TextWidthInPixels(aText) <= room || pc - 6 < 55)
					{
					DrawIn(aGc, *f, aBand, aText, aAlign, aColour);
					dev.ReleaseFont(f);
					return;
					}
				dev.ReleaseFont(f);
				}
			}
		DrawIn(aGc, aFont, aBand, aText, aAlign, aColour);
		}

	inline void DrawIn(CWindowGc& aGc, const CFont& aFont, const TRect& aBand, const TDesC& aText, TInt aAlign,
			TRgb aColour)
		{
		// Hebrew (and any right-to-left text) in display order: DrawText draws the characters as stored, so a Hebrew
		// folder name or message came out backwards (the phone, 2026-12-03)
		TBuf<256 + KAknBidiExtraSpacePerLine> visual;
		TPtrC shown(aText);
		TBool rtl = EFalse;
		for (TInt i = 0; i < aText.Length() && !rtl; ++i)
			rtl = aText[i] >= 0x0590 && aText[i] <= 0x08FF;
		if (rtl && aText.Length() <= 256)
			{
			AknBidiTextUtils::ConvertToVisualAndClip(aText, visual, aFont, KMaxTInt / 2, KMaxTInt / 2,
				AknBidiTextUtils::EImplicit, 0xFFFF);
			shown.Set(visual);
			}
		aGc.UseFont(&aFont);
		aGc.SetPenColor(aColour);
		const TInt w = aFont.TextWidthInPixels(shown);
		TInt x = aBand.iTl.iX + 6;
		if (aAlign == 0)
			x = aBand.iTl.iX + (aBand.Width() - w) / 2;
		else if (aAlign > 0)
			x = aBand.iBr.iX - 6 - w;
		const TInt y = aBand.iTl.iY + (aBand.Height() + aFont.AscentInPixels() - aFont.DescentInPixels()) / 2;
		aGc.DrawText(shown, TPoint(x, y));
		aGc.DiscardFont();
		}

	// Text, cut with "..." to at most aMaxWidth pixels (0: the band's width less the margins). The system font
	// (DejaVu Sans Condensed since 2026-12-03, for Hebrew) is wider than the bitmap one these screens were made with
	inline void TextFit(CWindowGc& aGc, const CFont& aFont, const TRect& aBand, const TDesC& aText, TInt aAlign,
			TRgb aColour, TInt aMaxWidth = 0)
		{
		const TInt max = aMaxWidth > 0 ? aMaxWidth : aBand.Width() - 12;
		if (aFont.TextWidthInPixels(aText) <= max)
			{
			Text(aGc, aFont, aBand, aText, aAlign, aColour);
			return;
			}
		TBuf<256> cut(aText.Left(Min(aText.Length(), 250)));
		_LIT(KDots, "\x2026");
		const TInt dots = aFont.TextWidthInPixels(KDots);
		while (cut.Length() > 0 && aFont.TextWidthInPixels(cut) + dots > max)
			cut.SetLength(cut.Length() - 1);
		cut.Append(KDots);
		Text(aGc, aFont, aBand, cut, aAlign, aColour);
		}

	// the system font at aPercent of its size (secondary text); release it with the screen device's ReleaseFont.
	// NULL when there is none (then the caller uses aFont)
	inline CFont* ScaledFont(CWsScreenDevice& aDevice, const CFont& aFont, TInt aPercent)
		{
		TFontSpec spec = aFont.FontSpecInTwips();
		spec.iHeight = spec.iHeight * aPercent / 100;
		CFont* f = NULL;
		if (aDevice.GetNearestFontInTwips(f, spec) != KErrNone)
			return NULL;
		return f;
		}

	// the background, the title band; returns the rectangle between the title and the soft-key band
	inline TRect Frame(CWindowGc& aGc, const TRect& aRect, const CFont& aFont, const TDesC& aTitle,
			const TDesC& aLeft, const TDesC& aRight, const TDesC& aMiddle = KNullDesC)
		{
		const TInt h = LineHeight(aFont);
		Gradient(aGc, aRect, Pick(0xF6F8FB, 0x222A39), Pick(0xD5DFEB, 0x131820));
		const TRect title(aRect.iTl, TSize(aRect.Width(), h));
		Gradient(aGc, title, Band(), Pick(0xE6ECF3, 0x1F2633));
		aGc.SetPenColor(Pick(0xB7C4D4, 0x3C475A));
		aGc.DrawLine(TPoint(title.iTl.iX, title.iBr.iY - 1), TPoint(title.iBr.iX, title.iBr.iY - 1));
		Text(aGc, aFont, title, aTitle, Hebrew() ? 1 : -1, TitleText());	// a Hebrew title on the right, as Avkon's
		const TRect soft(TPoint(aRect.iTl.iX, aRect.iBr.iY - h), aRect.iBr);
		Gradient(aGc, soft, Pick(0xEDF1F6, 0x283041), Pick(0xCAD5E3, 0x161B25));
		aGc.SetPenColor(Pick(0xA9B7C9, 0x3C475A));
		aGc.DrawLine(soft.iTl, TPoint(soft.iBr.iX, soft.iTl.iY));
		Text(aGc, aFont, soft, aLeft, -1, Text());
		Text(aGc, aFont, soft, aMiddle, 0, Text());
		Text(aGc, aFont, soft, aRight, 1, Text());
		return TRect(TPoint(aRect.iTl.iX, title.iBr.iY), TPoint(aRect.iBr.iX, soft.iTl.iY));
		}

	// a seven-segment digit (0..9; 10 = '-', 11 = blank) in aBox, segment thickness aT: the big digits of the
	// clock and the calculator, with no large font in the ROM (only the bitmap CEUROPE.GDR)
	inline void SegmentDigit(CWindowGc& aGc, const TRect& aBox, TInt aT, TInt aDigit, TRgb aColour)
		{
		// segments a b c d e f g, as bits 0..6
		static const TUint8 KSeg[12] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x40, 0x00 };
		if (aDigit < 0 || aDigit > 11)
			return;
		const TUint s = KSeg[aDigit];
		const TInt x0 = aBox.iTl.iX, y0 = aBox.iTl.iY, x1 = aBox.iBr.iX, y1 = aBox.iBr.iY;
		const TInt ym = (y0 + y1) / 2;
		aGc.SetPenStyle(CGraphicsContext::ENullPen);
		aGc.SetBrushStyle(CGraphicsContext::ESolidBrush);
		aGc.SetBrushColor(aColour);
		if (s & 0x01) aGc.DrawRect(TRect(x0 + aT, y0, x1 - aT, y0 + aT));					// a
		if (s & 0x02) aGc.DrawRect(TRect(x1 - aT, y0 + aT, x1, ym));						// b
		if (s & 0x04) aGc.DrawRect(TRect(x1 - aT, ym, x1, y1 - aT));						// c
		if (s & 0x08) aGc.DrawRect(TRect(x0 + aT, y1 - aT, x1 - aT, y1));					// d
		if (s & 0x10) aGc.DrawRect(TRect(x0, ym, x0 + aT, y1 - aT));						// e
		if (s & 0x20) aGc.DrawRect(TRect(x0, y0 + aT, x0 + aT, ym));						// f
		if (s & 0x40) aGc.DrawRect(TRect(x0 + aT, ym - aT / 2, x1 - aT, ym + (aT + 1) / 2));	// g
		aGc.SetBrushStyle(CGraphicsContext::ENullBrush);
		aGc.SetPenStyle(CGraphicsContext::ESolidPen);
		}
	}

#endif // FPUI_H
