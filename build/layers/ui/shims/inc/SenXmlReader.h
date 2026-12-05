// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// SenXmlReader.h -- a stand-in for mw.websrv's CSenXmlReader (Web Services is not in this build), for LIW
// (mw.serviceapifw, liwxmlhandler.cpp), which reads its providers' metadata with it: a SAX reader over a buffer or a
// file. LIW uses elements and their text only, never attributes, so this is a small reader of its own, inline (no
// library to import): elements (with or without a namespace prefix, self-closing too), text, and it skips the XML
// declaration, comments, CDATA markers' brackets and DOCTYPE. The predefined entities in text are not decoded.
// Malformed input leaves KErrCorrupt, as the real reader leaves on a parse error. 2026-12-02, docs/ui-roadmap.md 3.0
#ifndef FPSYM_SENXMLREADER_H
#define FPSYM_SENXMLREADER_H

#include <e32base.h>
#include <f32file.h>
#include <xml/parserfeature.h>
#include <MSenContentHandlerClient.h>

class CSenXmlReader : public CBase
	{
public:
	static CSenXmlReader* NewL(TInt /*aParserFeature*/) { return new (ELeave) CSenXmlReader; }
	static CSenXmlReader* NewL() { return new (ELeave) CSenXmlReader; }
	void SetContentHandler(MSenContentHandlerClient& aHandler) { iHandler = &aHandler; }

	void ParseL(RFs& aFs, const TDesC& aFileName)
		{
		RFile file;
		User::LeaveIfError(file.Open(aFs, aFileName, EFileRead | EFileShareReadersOnly));
		CleanupClosePushL(file);
		TInt size = 0;
		User::LeaveIfError(file.Size(size));
		HBufC8* buf = HBufC8::NewLC(size);
		TPtr8 p(buf->Des());
		User::LeaveIfError(file.Read(p));
		ParseL(*buf);
		CleanupStack::PopAndDestroy(2, &file);
		}

	void ParseL(const TDesC8& aXml)
		{
		if (!iHandler)
			User::Leave(KErrNotReady);
		RAttributeArray noAttributes;
		CleanupClosePushL(noAttributes);
		Check(iHandler->StartDocument());
		const TInt n = aXml.Length();
		TInt i = 0;
		TInt depth = 0;
		while (i < n)
			{
			if (aXml[i] != '<')
				{
				const TInt start = i;
				while (i < n && aXml[i] != '<')
					++i;
				if (depth > 0)
					Check(iHandler->Characters(aXml.Mid(start, i - start), 0, i - start));
				continue;
				}
			// "<?...?>", "<!--...-->", "<!DOCTYPE ...>", "<![CDATA[...]]>"
			if (i + 1 < n && aXml[i + 1] == '?')
				{
				i = Find(aXml, i, _L8("?>")) + 2;
				continue;
				}
			if (aXml.Mid(i).Left(4) == _L8("<!--"))
				{
				i = Find(aXml, i, _L8("-->")) + 3;
				continue;
				}
			if (aXml.Mid(i).Left(9) == _L8("<![CDATA["))
				{
				const TInt start = i + 9;
				const TInt end = Find(aXml, start, _L8("]]>"));
				Check(iHandler->Characters(aXml.Mid(start, end - start), 0, end - start));
				i = end + 3;
				continue;
				}
			if (i + 1 < n && aXml[i + 1] == '!')
				{
				i = Find(aXml, i, _L8(">")) + 1;
				continue;
				}
			const TBool closing = i + 1 < n && aXml[i + 1] == '/';
			const TInt nameStart = i + (closing ? 2 : 1);
			TInt nameEnd = nameStart;
			while (nameEnd < n && !IsSpace(aXml[nameEnd]) && aXml[nameEnd] != '>' && aXml[nameEnd] != '/')
				++nameEnd;
			const TInt tagEnd = Find(aXml, nameEnd, _L8(">"));
			const TBool empty = !closing && aXml[tagEnd - 1] == '/';
			TPtrC8 name(aXml.Mid(nameStart, nameEnd - nameStart));
			if (!name.Length())
				User::Leave(KErrCorrupt);
			const TInt colon = name.Locate(':');
			TPtrC8 local(colon >= 0 ? name.Mid(colon + 1) : name);
			if (closing)
				{
				if (--depth < 0)
					User::Leave(KErrCorrupt);
				Check(iHandler->EndElement(KNullDesC8, local, name));
				}
			else
				{
				Check(iHandler->StartElement(KNullDesC8, local, name, noAttributes));
				if (empty)
					Check(iHandler->EndElement(KNullDesC8, local, name));
				else
					++depth;
				}
			i = tagEnd + 1;
			}
		if (depth != 0)
			User::Leave(KErrCorrupt);
		Check(iHandler->EndDocument());
		CleanupStack::PopAndDestroy(&noAttributes);
		}

private:
	static TBool IsSpace(TUint8 aC) { return aC == ' ' || aC == '\t' || aC == '\r' || aC == '\n'; }
	// the offset of aWhat at or after aFrom, or leaves KErrCorrupt
	static TInt Find(const TDesC8& aXml, TInt aFrom, const TDesC8& aWhat)
		{
		const TInt at = aXml.Mid(aFrom).Find(aWhat);
		if (at < 0)
			User::Leave(KErrCorrupt);
		return aFrom + at;
		}
	static void Check(TInt aErr) { if (aErr < KErrNone) User::Leave(aErr); }

	MSenContentHandlerClient* iHandler;
	};

#endif
