// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpsym_aknlistutils.h -- AknListUtils::DrawSeparator, which Symbian^3's Avkon added (RCL_3 classicui) and our 2010
// Avkon does not have. The matrix menu's list drawer (mmwidgets, mmlistboxitemdrawer.cpp) draws a separator line
// under each list item with it; components_ui.py "mmwidgets" -includes this. A 1-pixel line at the item's bottom, in
// the given colour at a quarter of its strength over the background (2026-12-02, docs/ui-roadmap.md step 3.0)
#ifndef FPSYM_AKNLISTUTILS_H
#define FPSYM_AKNLISTUTILS_H

#include <gdi.h>

class AknListUtils
	{
public:
	static void DrawSeparator(CGraphicsContext& aGc, const TRect& aRect, const TRgb& aColor)
		{
		TRgb c(aColor);
		c.SetAlpha(64);
		aGc.SetPenStyle(CGraphicsContext::ESolidPen);
		aGc.SetPenColor(c);
		aGc.DrawLine(TPoint(aRect.iTl.iX, aRect.iBr.iY - 1), TPoint(aRect.iBr.iX, aRect.iBr.iY - 1));
		}
	};

#endif
