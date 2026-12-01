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

namespace FpUi
	{
	// colours
	inline TRgb Background()	{ return TRgb(0x10, 0x18, 0x28); }
	inline TRgb Band()			{ return TRgb(0x1E, 0x6F, 0xD9); }
	inline TRgb SoftBand()		{ return TRgb(0x0A, 0x10, 0x1C); }
	inline TRgb Selection()		{ return TRgb(0x2E, 0x3B, 0x55); }
	inline TRgb Text()			{ return TRgb(0xE8, 0xEC, 0xF2); }
	inline TRgb Dim()			{ return TRgb(0x8A, 0x96, 0xA8); }
	inline TRgb Accent()		{ return TRgb(0x5C, 0xB8, 0xFF); }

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

	// text in a band: aAlign -1 left, 0 centre, 1 right
	inline void Text(CWindowGc& aGc, const CFont& aFont, const TRect& aBand, const TDesC& aText, TInt aAlign,
			TRgb aColour)
		{
		aGc.UseFont(&aFont);
		aGc.SetPenColor(aColour);
		const TInt w = aFont.TextWidthInPixels(aText);
		TInt x = aBand.iTl.iX + 6;
		if (aAlign == 0)
			x = aBand.iTl.iX + (aBand.Width() - w) / 2;
		else if (aAlign > 0)
			x = aBand.iBr.iX - 6 - w;
		const TInt y = aBand.iTl.iY + (aBand.Height() + aFont.AscentInPixels() - aFont.DescentInPixels()) / 2;
		aGc.DrawText(aText, TPoint(x, y));
		aGc.DiscardFont();
		}

	// the background, the title band; returns the rectangle between the title and the soft-key band
	inline TRect Frame(CWindowGc& aGc, const TRect& aRect, const CFont& aFont, const TDesC& aTitle,
			const TDesC& aLeft, const TDesC& aRight, const TDesC& aMiddle = KNullDesC)
		{
		const TInt h = LineHeight(aFont);
		Fill(aGc, aRect, Background());
		const TRect title(aRect.iTl, TSize(aRect.Width(), h));
		Fill(aGc, title, Band());
		Text(aGc, aFont, title, aTitle, -1, KRgbWhite);
		const TRect soft(TPoint(aRect.iTl.iX, aRect.iBr.iY - h), aRect.iBr);
		Fill(aGc, soft, SoftBand());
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
