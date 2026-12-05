// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// imcvcodc.h -- a stand-in for the messaging codecs header (app.messaging's imut, not in this build), with what the SVG
// engine uses of it (SVGImageElementImpl.cpp: an image embedded in an SVG as base64 data): TImCodecB64::Decode, inline,
// so the engine imports nothing from imut.dll. Decode returns 0 (KErrNone) on success, as the engine's caller tests
// it, and leaves aDst with the decoded bytes; characters outside the base64 alphabet (white space) are skipped.
// 2026-12-02, docs/ui-roadmap.md step 1.2
#ifndef FPSYM_IMCVCODC_H
#define FPSYM_IMCVCODC_H

#include <e32std.h>

class TImCodecB64
	{
public:
	TImCodecB64() {}
	void Initialise() {}
	TInt Decode(const TDesC8& aSrc, TDes8& aDst)
		{
		aDst.Zero();
		TUint acc = 0;
		TInt bits = 0;
		for (TInt i = 0; i < aSrc.Length(); ++i)
			{
			const TUint8 c = aSrc[i];
			TInt v;
			if (c >= 'A' && c <= 'Z') v = c - 'A';
			else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
			else if (c >= '0' && c <= '9') v = c - '0' + 52;
			else if (c == '+') v = 62;
			else if (c == '/') v = 63;
			else if (c == '=') break;
			else continue;
			acc = (acc << 6) | v;
			bits += 6;
			if (bits >= 8)
				{
				bits -= 8;
				if (aDst.Length() >= aDst.MaxLength())
					return KErrOverflow;
				aDst.Append(TUint8((acc >> bits) & 0xFF));
				}
			}
		return KErrNone;
		}
	};

#endif
