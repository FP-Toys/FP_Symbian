// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// xmlentityreferences.cpp -- the string table of XMLEntityReferences.st (the legacy mini-DOM parser's), as the string
// table compiler would have written it: an fstringtable, so not case-sensitive. components_ui.py "xmlparser" adds it
#include <stringpool.h>
#include <stringtablesupport.h>
#include "xmlentityreferences.h"

_STLIT8(KLt, "&lt; <");
_STLIT8(KAmp, "&amp; &");
_STLIT8(KGt, "&gt; >");
_STLIT8(KQuot, "&quot; \"");
_STLIT8(KApos, "&apos; '");

static const void* const KStrings[] = { &KLt, &KAmp, &KGt, &KQuot, &KApos };

const TStringTable XMLEntityReferences::Table = { sizeof(KStrings) / sizeof(KStrings[0]), KStrings, EFalse };
