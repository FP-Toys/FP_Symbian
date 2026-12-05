// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// xmlentityreferences.h -- what Symbian's string table compiler made of the legacy mini-DOM parser's
// XMLParser/STRINGS/XMLEntityReferences.st (our emitter has no STRINGTABLE step): the XML built-in entities, each as
// "<reference> <character>". The table itself: apps/menusubst/xmlentityreferences.cpp. 2026-12-02 (step 3.0)
#ifndef STRINGTABLE_XMLEntityReferences
#define STRINGTABLE_XMLEntityReferences

#include <stringpool.h>

class XMLEntityReferences
	{
public:
	enum TStrings { ELT, EAmp, EGt, EDbleQuote, ESingleQuote };
	static const TStringTable Table;
	};

#endif
