// AknLayoutConsts.h -- FP_Symbian ui layer: stand-in for the layout compiler's header (not in the open release).
//
// FP_Symbian (2026). EPL-1.0.
//
// AknLayoutConfig.cpp hashes the screen style name of wsini.ini (S60_SCR_STYLE_NAMEn) as
//     hash = hash * KAknLayoutScreenStyleNameHashMult + character
// and compares it with the styleHash the layout compiler wrote into each layout pack
// (layouts/aknlayout2/generated/*/*_pack.cpp, "TInt const styleHash = 0x996f7aa6; // screen style QVGA1").
// The multiplier was solved from those packs (2026-11-25): 131 is the only 32-bit value for which all nine
// (name, hash) pairs agree: NHD, NHD4, QHDTOUCH, QVGA1, QVGA2, VGA, VGA3, VGA4TOUCH, VGATOUCH.

#ifndef AKNLAYOUTCONSTS_H
#define AKNLAYOUTCONSTS_H

const TInt KAknLayoutScreenStyleNameHashMult = 131;

#endif
