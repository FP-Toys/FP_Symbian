// AknLayoutByteCodes.h -- FP_Symbian ui layer: stand-in for the layout compiler's header (not in the open release).
//
// FP_Symbian (2026). EPL-1.0.
//
// The byte codes of the layout data that aknlayoutcompiler generated (layouts/aknlayout2/generated/*: the
// KByteCodedData_* arrays) and that AknLayout2.cpp / AknLayout2Scalable.cpp / AknLayout2Adaptation.cpp decode
// (DecodeBytes): a byte below these codes is a value itself. The values were read from the generated data
// (2026-11-25), not guessed:
//   KByteWord  0xff  two bytes follow: "0xf0,0xff,0x01,0x40" in a full-screen QVGA line = W 240, H 0x0140 = 320
//   KByteEmpty 0xfe  nothing follows: the empty cells of the same line (C, r, b)
//   KByteP1    0xfd  one signed byte follows, parent + offset: "0xfd,0x00,0xfd,0x00" = W, H of the parent
//   KByteP2    0xfc  two bytes follow, parent + 16-bit offset: "0xfc,0xfe,0xdb" = parent - 293
//   KByteLong  0xfb  four bytes follow (AknLayout2Scalable only): the one code left. 0xfb occurs 15866 times in
//                    Qvga_akn_app, against 160-980 for each of 0xe8..0xfa, so it is a code, not data.

#ifndef AKNLAYOUTBYTECODES_H
#define AKNLAYOUTBYTECODES_H

const TUint8 KByteLong  = 0xfb;
const TUint8 KByteP2    = 0xfc;
const TUint8 KByteP1    = 0xfd;
const TUint8 KByteEmpty = 0xfe;
const TUint8 KByteWord  = 0xff;

#endif
