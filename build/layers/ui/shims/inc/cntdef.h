// cntdef.h -- FP_Symbian ui layer: stand-in for the contacts model's basic types header.
//
// FP_Symbian (2026). EPL-1.0.
//
// The contacts model (cntmodel) is in none of the Phorepoc mirrors (2026-11-25: os.*, mw.*, app.contacts searched).
// Avkon reaches this header only through phonesrv's phclttypes.h (AknEcs.cpp, emergency calls), which includes it
// and uses nothing from it. The few basic types below are the contacts model's public ones, for any other includer.

#ifndef __CNTDEF_H__
#define __CNTDEF_H__

#include <e32std.h>

typedef TInt32 TContactItemId;
const TContactItemId KNullContactId = -1;
const TContactItemId KGoldenTemplateId = 0;

#endif
