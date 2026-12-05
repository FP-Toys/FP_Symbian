// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// MSenContentHandlerClient.h -- a stand-in for mw.websrv's SAX callback interface (Web Services is not in this
// build), with the callbacks LIW's CLiwXmlHandler implements (mw.serviceapifw, liwxmlhandler.h). SenXmlReader.h
// (ours too) calls them. 2026-12-02, docs/ui-roadmap.md step 3.0
#ifndef FPSYM_MSENCONTENTHANDLERCLIENT_H
#define FPSYM_MSENCONTENTHANDLERCLIENT_H

#include <e32base.h>
#include <xml/attribute.h>

using namespace Xml;

class MSenContentHandlerClient
	{
public:
	virtual TInt StartDocument() { return KErrNone; }
	virtual TInt EndDocument() { return KErrNone; }
	virtual TInt StartElement(const TDesC8& /*aURI*/, const TDesC8& /*aLocalName*/, const TDesC8& /*aName*/,
		const RAttributeArray& /*aAttributes*/) { return KErrNone; }
	virtual TInt EndElement(const TDesC8& /*aURI*/, const TDesC8& /*aLocalName*/, const TDesC8& /*aName*/)
		{ return KErrNone; }
	virtual TInt Characters(const TDesC8& /*aBuf*/, const TInt /*aStart*/, const TInt /*aLength*/)
		{ return KErrNone; }
	virtual TInt Error(TInt /*aErrorCode*/) { return KErrNone; }
	};

#endif
