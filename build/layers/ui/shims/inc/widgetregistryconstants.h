// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// widgetregistryconstants.h -- a stand-in for mw.web's widget registry types (no web runtime in this build), with
// what the Menu Content Service uses of them (widgetregistryclient.h, ours too). 2026-12-02
#ifndef FPSYM_WIDGETREGISTRYCONSTANTS_H
#define FPSYM_WIDGETREGISTRYCONSTANTS_H

#include <e32base.h>

enum TWidgetPropertyId { EUid, EBundleIdentifier, EBundleName, EMimeType = 25 };

class CWidgetInfo : public CBase
	{
public:
	TUid iUid;
	};
typedef RPointerArray<CWidgetInfo> RWidgetInfoArray;

// the value of a property; MCS reads a text one as TPtrC( *value )
class CWidgetPropertyValue : public CBase
	{
public:
	operator const TDesC&() const { return KNullDesC; }
	};

#endif
