// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// widgetregistryclient.h -- a stand-in for mw.web's widget registry client (no web runtime in this build), inline,
// for the Menu Content Service (mw.homescreensrv/menucontentsrv). The release's session connects to the widget
// registry server; here there are no widgets: Connect() succeeds (MCS leaves if it does not, at start), IsWidget() is
// false, no widget runs, and a property cannot be read (KErrNotFound). 2026-12-02, docs/ui-roadmap.md step 3.0
#ifndef FPSYM_WIDGETREGISTRYCLIENT_H
#define FPSYM_WIDGETREGISTRYCLIENT_H

#include <e32base.h>
#include <widgetregistryconstants.h>

class RWidgetRegistryClientSession
	{
public:
	TInt Connect() { return KErrNone; }
	void Close() {}
	TBool IsWidget(const TUid& /*aUid*/) { return EFalse; }
	TBool IsWidgetInFullView(const TUid& /*aUid*/) { return EFalse; }
	void RunningWidgetsL(RWidgetInfoArray& aWidgets) { aWidgets.ResetAndDestroy(); }
	CWidgetPropertyValue* GetWidgetPropertyValueL(const TUid& /*aUid*/, TWidgetPropertyId /*aId*/)
		{ User::Leave(KErrNotFound); return NULL; }
	};

#endif
