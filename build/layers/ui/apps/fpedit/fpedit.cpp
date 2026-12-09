// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpedit.cpp -- FP_Symbian's text editor ("Text" in Documents): a small application around CEikEdwin, in place of DEdit.
//
// Why (2026-11-30, docs/work-plan.md task 9, the user's request): DEdit is a third-party freeware package unpacked into
// the ROM; the user wanted our own editor, built here and also as a .sis, that:
//   1. opens .txt files (from the file browser, which starts it with the file's name, or with Options > Open file)
//   2. edits with the phone's keypad (multi-tap: our FEP, fpfep, types into the CEikEdwin as into any editor)
//   3. saves, and saves as another name
//   4. finds text in the document (Find, Find next: from the cursor on, then from the start again)
//   5. reads and writes UTF-8 (with or without a byte order mark); UTF-16 files (with their mark) and other 8-bit
//      files (taken as Latin-1) are read too, and written back as they came. A Latin-1 file that gains a character
//      beyond Latin-1 is written as UTF-8. The line ends are kept as the file had them (CR LF or LF)
// The look (2026-12-09, the user: our applications should look and behave like S60's, as fpword and fppdf now do): an
// Avkon application with its own resource file (fpedit.rss): the status pane's title (the file's name, '*' when
// changed), Options/Back (the selection key opens Options too; our FEP makes Back delete while the editor has text),
// one Options menu (Find, Find next, Save, Save as, Open file, New text, Details, Exit), Avkon's text and
// confirmation queries and notes, and the file picker as an S60 list (folders and text files; Back goes up, then to
// the drives).
// End (fphome closes the application in front) closes it without asking: there would be no time to answer.
// Loops that GCC would turn into memcpy/memset/strlen calls are avoided (no DLL here exports those: a link stub).
#include <apgwgnam.h>
#include <e32base.h>
#include <e32debug.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <eikedwin.h>
#include <txtfrmat.h>
#include <txtfmlyr.h>
#include <eikedwob.h>
#include <eikenv.h>
#include <eikon.hrh>
#include <apacmdln.h>
#include <coeutils.h>
#include <f32file.h>
#include <s32file.h>
#include <utf.h>
#include <aknlists.h>
#include <akntitle.h>
#include <aknnotewrappers.h>
#include <aknquerydialog.h>
#include <eikmenub.h>
#include <eikmenup.h>
#include <eikbtgpc.h>
#include <eikclbd.h>
#include <badesca.h>
#include <AknIconArray.h>
#include <AknIconUtils.h>
#include <gulicon.h>
#include <avkon.hrh>
#include <avkon.rsg>
#include <avkon.mbg>
#include <fpedit.rsg>
#include "fpedit.hrh"
#include "fpui.h"

namespace
{
const TUid KUidFpEdit = { 0xE0FB0035 };
const TInt KMaxFileBytes = 1024 * 1024;		// a larger file is not opened (the phone has 16 MB of RAM)
const TText KParagraph = 0x2029;			// CEditableText::EParagraphDelimiter
const TText KLineBreak = 0x2028;			// CEditableText::ELineBreak
_LIT(KTxtExt, ".txt");

enum TEncoding { EUtf8, EUtf8Bom, EUtf16Le, EUtf16Be, ELatin1 };
enum TAfter { EAfterNothing, EAfterExit, EAfterOpen, EAfterNew };
// the files the picker shows (besides folders): text files by their extension
const TText* const KTextExts[] =
	{
	(const TText*)L".txt", (const TText*)L".log", (const TText*)L".ini", (const TText*)L".csv", (const TText*)L".md",
	(const TText*)L".jad", (const TText*)L".xml", (const TText*)L".htm", (const TText*)L".html", (const TText*)L".cfg"
	};

// a whole UTF-8 sequence at every place (overlong forms and surrogates refused)
TBool IsUtf8(const TDesC8& aIn)
	{
	const TInt n = aIn.Length();
	for (TInt i = 0; i < n; )
		{
		const TUint c = aIn[i];
		TInt more;
		TUint min;
		if (c < 0x80)
			{
			++i;
			continue;
			}
		else if ((c & 0xE0) == 0xC0)
			{
			more = 1;
			min = 0x80;
			}
		else if ((c & 0xF0) == 0xE0)
			{
			more = 2;
			min = 0x800;
			}
		else if ((c & 0xF8) == 0xF0)
			{
			more = 3;
			min = 0x10000;
			}
		else
			return EFalse;
		if (i + more >= n)
			return EFalse;
		TUint v = c & (0x3F >> more);
		for (TInt k = 1; k <= more; ++k)
			{
			const TUint b = aIn[i + k];
			if ((b & 0xC0) != 0x80)
				return EFalse;
			v = (v << 6) | (b & 0x3F);
			}
		if (v < min || v > 0x10FFFF || (v >= 0xD800 && v <= 0xDFFF))
			return EFalse;
		i += more + 1;
		}
	return ETrue;
	}

// a file's bytes -> the editor's text (paragraph delimiters for the line ends), its encoding and its line ends
HBufC* DecodeL(const TDesC8& aIn, TEncoding& aEnc, TBool& aCrLf)
	{
	TPtrC8 in(aIn);
	if (in.Length() >= 3 && in[0] == 0xEF && in[1] == 0xBB && in[2] == 0xBF)
		{
		aEnc = EUtf8Bom;
		in.Set(in.Mid(3));
		}
	else if (in.Length() >= 2 && in[0] == 0xFF && in[1] == 0xFE)
		{
		aEnc = EUtf16Le;
		in.Set(in.Mid(2));
		}
	else if (in.Length() >= 2 && in[0] == 0xFE && in[1] == 0xFF)
		{
		aEnc = EUtf16Be;
		in.Set(in.Mid(2));
		}
	else
		aEnc = IsUtf8(in) ? EUtf8 : ELatin1;
	HBufC* raw = HBufC::NewLC(Max(in.Length(), 1));
	TPtr r = raw->Des();
	switch (aEnc)
		{
	case EUtf8:
	case EUtf8Bom:
		{
		const TInt left = CnvUtfConverter::ConvertToUnicodeFromUtf8(r, in);
		if (left < 0)
			User::Leave(left);
		break;
		}
	case EUtf16Le:
	case EUtf16Be:
		for (TInt i = 0; i + 1 < in.Length(); i += 2)
			r.Append(TChar(aEnc == EUtf16Le ? (in[i] | (in[i + 1] << 8)) : ((in[i] << 8) | in[i + 1])));
		break;
	default:
		r.Copy(in);			// Latin-1: each byte is its character
		break;
		}
	// the line ends -> paragraph delimiters; which kind the file had
	HBufC* out = HBufC::NewL(Max(r.Length(), 1));
	TPtr o = out->Des();
	TInt crlf = 0, lf = 0;
	for (TInt i = 0; i < r.Length(); ++i)
		{
		const TText c = r[i];
		if (c == '\r')
			{
			if (i + 1 < r.Length() && r[i + 1] == '\n')
				{
				++i;
				++crlf;
				}
			o.Append(KParagraph);
			}
		else if (c == '\n')
			{
			++lf;
			o.Append(KParagraph);
			}
		else
			o.Append(c);
		}
	aCrLf = crlf >= lf;
	CleanupStack::PopAndDestroy(raw);
	return out;
	}

// the editor's text -> the file's bytes, in aEnc (Latin-1 becomes UTF-8 when a character does not fit)
HBufC8* EncodeLC(const TDesC& aText, TEncoding& aEnc, TBool aCrLf)
	{
	HBufC* t = HBufC::NewLC(aText.Length() * 2 + 1);
	TPtr p = t->Des();
	TBool wide = EFalse;
	for (TInt i = 0; i < aText.Length(); ++i)
		{
		const TText c = aText[i];
		if (c == KParagraph || c == KLineBreak)
			{
			if (aCrLf)
				p.Append('\r');
			p.Append('\n');
			}
		else
			{
			p.Append(c);
			if (c > 0xFF)
				wide = ETrue;
			}
		}
	if (aEnc == ELatin1 && wide)
		aEnc = EUtf8;
	HBufC8* out = NULL;
	switch (aEnc)
		{
	case EUtf8:
	case EUtf8Bom:
		{
		HBufC8* u = CnvUtfConverter::ConvertFromUnicodeToUtf8L(p);
		if (aEnc == EUtf8)
			out = u;
		else
			{
			CleanupStack::PushL(u);
			out = HBufC8::NewL(u->Length() + 3);
			TPtr8 o = out->Des();
			o.Append(0xEF);
			o.Append(0xBB);
			o.Append(0xBF);
			o.Append(*u);
			CleanupStack::PopAndDestroy(u);
			}
		break;
		}
	case EUtf16Le:
	case EUtf16Be:
		{
		out = HBufC8::NewL(p.Length() * 2 + 2);
		TPtr8 o = out->Des();
		const TBool le = aEnc == EUtf16Le;
		o.Append(le ? 0xFF : 0xFE);
		o.Append(le ? 0xFE : 0xFF);
		for (TInt i = 0; i < p.Length(); ++i)
			{
			o.Append(le ? (p[i] & 0xFF) : (p[i] >> 8));
			o.Append(le ? (p[i] >> 8) : (p[i] & 0xFF));
			}
		break;
		}
	default:
		out = HBufC8::NewL(Max(p.Length(), 1));
		out->Des().Copy(p);
		break;
		}
	CleanupStack::PopAndDestroy(t);
	CleanupStack::PushL(out);
	return out;
	}

const TText* EncodingName(TEncoding aEnc)
	{
	switch (aEnc)
		{
	case EUtf8Bom: return (const TText*)L"UTF-8 BOM";
	case EUtf16Le: return (const TText*)L"UTF-16LE";
	case EUtf16Be: return (const TText*)L"UTF-16BE";
	case ELatin1: return (const TText*)L"Latin-1";
	default: return (const TText*)L"UTF-8";
		}
	}


// a picker line: a folder, a file or a drive
struct TPickEntry
	{
	TFileName iName;
	TBool iFolder;
	};
}

class CEditView : public CCoeControl, public MEikEdwinObserver
	{
public:
	~CEditView()
		{
		delete iEditor;
		delete iPickList;
		delete iStrings;
		iPick.ResetAndDestroy();
		}

	// the text in the system font at its normal size (the editors' default format, a size in twips, came out at about
	// 8 pixels here, too small to read Hebrew, 2026-12-03), black on the white page
	void SetEditorFormatL(CEikEdwin& aEditor)
		{
		const CFont* normal = iCoeEnv->NormalFont();
		TCharFormat format;
		TCharFormatMask mask;
		format.iFontSpec = normal->FontSpecInTwips();
		format.iFontPresentation.iTextColor = KRgbBlack;
		mask.SetAttrib(EAttFontTypeface);
		mask.SetAttrib(EAttFontHeight);
		mask.SetAttrib(EAttColor);
		CCharFormatLayer* layer = CCharFormatLayer::NewL(format, mask);
		aEditor.SetCharFormatLayer(layer);		// takes it
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		iStrings = iCoeEnv->ReadDesCArrayResourceL(R_FPEDIT_STRINGS);
		iEditor = new (ELeave) CEikEdwin;
		iEditor->SetContainerWindowL(*this);
		iEditor->ConstructL(CEikEdwin::ENoAutoSelection | CEikEdwin::EAllowUndo, 0, 0, 0);
		iEditor->SetEdwinObserver(this);
		SetEditorFormatL(*iEditor);
		iEditor->CreateScrollBarFrameL()->SetScrollBarVisibilityL(CEikScrollBarFrame::EOff,
				CEikScrollBarFrame::EAuto);
		ConstructPickerL();
		iEnc = EUtf8;
		iCrLf = ETrue;
		SetRect(aRect);
		ActivateL();
		SetMode(EEdit);
		}

	// a file given on the command line (the file browser's), or by Options > Open file
	void OpenL(const TDesC& aFile)
		{
		RFs& fs = iCoeEnv->FsSession();
		RFile f;
		TInt r = f.Open(fs, aFile, EFileRead | EFileShareReadersOnly);
		if (r != KErrNone)
			{
			RDebug::Print(_L("fpedit: open %S -> %d"), &aFile, r);
			NoteL(Str(EFpEditStrCannotOpen));
			return;
			}
		CleanupClosePushL(f);
		TInt size = 0;
		User::LeaveIfError(f.Size(size));
		if (size > KMaxFileBytes)
			{
			CleanupStack::PopAndDestroy(&f);
			NoteL(Str(EFpEditStrTooBig));
			return;
			}
		HBufC8* bytes = HBufC8::NewLC(Max(size, 1));
		TPtr8 b = bytes->Des();
		User::LeaveIfError(f.Read(b, size));
		HBufC* text = DecodeL(b, iEnc, iCrLf);
		CleanupStack::PopAndDestroy(2, &f);
		CleanupStack::PushL(text);
		iEditor->SetTextL(text);
		iEditor->SetCursorPosL(0, EFalse);
		CleanupStack::PopAndDestroy(text);
		iFile = aFile;
		iModified = EFalse;
		UpdateCbaL();
		RDebug::Print(_L("fpedit: opened %S, %d bytes, %s, %s"), &aFile, size, EncodingName(iEnc),
			iCrLf ? (const TText*)L"CR LF" : (const TText*)L"LF");
		UpdateTitleL();
		}

	const TDesC& File() const { return iFile; }

	// ---- commands: the Options menu and the soft keys (CEditAppUi::HandleCommandL) ----
	void CommandL(TInt aCommand)
		{
		switch (aCommand)
			{
		case EAknSoftkeyBack:
			if (iMode == EPicker)
				PickBackL();
			else
				AskSaveThenL(EAfterExit);
			break;
		case EAknSoftkeySelect:
			if (iMode == EPicker)
				PickOpenL();
			break;
		case EAknCmdExit:
		case EFpEditCmdExit:		// Options > Exit: the question first, when the text changed
			AskSaveThenL(EAfterExit);
			break;
		case EFpEditCmdFind:
			FindAskL();
			break;
		case EFpEditCmdFindNext:
			if (iFind.Length())
				FindL();
			else
				FindAskL();
			break;
		case EFpEditCmdSave:
			SaveOrAskNameL();
			break;
		case EFpEditCmdSaveAs:
			SaveAsL();
			break;
		case EFpEditCmdOpen:
			AskSaveThenL(EAfterOpen);
			break;
		case EFpEditCmdNew:
			AskSaveThenL(EAfterNew);
			break;
		case EFpEditCmdDetails:
			DetailsL();
			break;
		default:
			break;
			}
		}

	void DynInitMenuPaneL(TInt aResourceId, CEikMenuPane* aPane)
		{
		if (aResourceId != R_FPEDIT_MENU)
			return;
		aPane->SetItemDimmed(EFpEditCmdFindNext, !iFind.Length());
		}

private:
	// ---- CCoeControl ----
	TInt CountComponentControls() const { return 2; }
	CCoeControl* ComponentControl(TInt aIndex) const
		{
		return aIndex == 0 ? static_cast<CCoeControl*>(iEditor) : static_cast<CCoeControl*>(iPickList);
		}

	void SizeChanged()
		{
		if (iEditor)
			iEditor->SetRect(Rect());
		if (iPickList)
			iPickList->SetRect(Rect());
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (iMode == EPicker)
			{
			if (aType == EEventKey && FpUi::IsSelect(aKey.iCode))
				{
				PickOpenL();
				return EKeyWasConsumed;
				}
			return iPickList->OfferKeyEventL(aKey, aType);
			}
		// the selection key opens Options, as in S60's Notepad (the soft keys are the CBA's: CommandL)
		if (aType == EEventKey && (aKey.iCode == EKeyDevice3 || aKey.iCode == EKeyOK))
			{
			iEikonEnv->AppUiFactory()->MenuBar()->TryDisplayMenuBarL();
			return EKeyWasConsumed;
			}
		return iEditor->OfferKeyEventL(aKey, aType);
		}

	// the page under the editor (the editor and the list cover the rest)
	void Draw(const TRect& aRect) const
		{
		CWindowGc& gc = SystemGc();
		gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
		gc.SetBrushColor(KRgbWhite);
		gc.Clear(aRect);
		}

	// ---- MEikEdwinObserver ----
	void HandleEdwinEventL(CEikEdwin* aEdwin, TEdwinEvent aEvent)
		{
		if (aEdwin != iEditor || aEvent != EEventTextUpdate)
			return;
		if (!iModified)
			{
			iModified = ETrue;
			UpdateTitleL();
			}
		UpdateCbaL();		// Clear / Back
		}

	// ---- the screens: the text, or the file picker ----
	enum TMode { EEdit, EPicker };

	void SetMode(TMode aMode)
		{
		iMode = aMode;
		iEditor->MakeVisible(aMode == EEdit);
		iPickList->MakeVisible(aMode == EPicker);
		iEditor->SetFocus(aMode == EEdit);
		iPickList->SetFocus(aMode == EPicker);
		TRAP_IGNORE(UpdateTitleL(); UpdateCbaL());
		DrawDeferred();
		}

	// the status pane's title: the file's name ('*' when changed), or the picker's folder
	void UpdateTitleL()
		{
		CEikStatusPane* sp = iEikonEnv->AppUiFactory()->StatusPane();
		if (!sp)
			return;
		CAknTitlePane* title = static_cast<CAknTitlePane*>(sp->ControlL(TUid::Uid(EEikStatusPaneUidTitle)));
		TBuf<KMaxFileName + 2> t;
		if (iMode == EPicker)
			t.Copy(iPickFolder.Length() ? TPtrC(iPickFolder) : Str(EFpEditStrDrives));
		else
			{
			if (iFile.Length())
				t.Copy(TParsePtrC(iFile).NameAndExt());
			else
				{
				t.Copy(Str(EFpEditStrUntitled).Left(t.MaxLength() - 6));
				t.Append(KTxtExt);
				}
			if (iModified)
				t.Append('*');
			}
		title->SetTextL(t);
		}

	// Options/Back with the text, Select/Back in the picker. While the editor has text our FEP makes the right soft
	// key delete (the 215 has no Clear key), so it says Clear then, as this editor's soft keys did before
	void UpdateCbaL()
		{
		CEikButtonGroupContainer* cba = static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->Cba();
		if (!cba)
			return;
		const TInt id = iMode == EPicker ? R_AVKON_SOFTKEYS_SELECT_BACK : R_AVKON_SOFTKEYS_OPTIONS_BACK;
		const TBool clear = iMode == EEdit && iEditor->TextLength() > 0;
		if (id == iCbaId && clear == iCbaClear)
			return;
		iCbaId = id;
		iCbaClear = clear;
		cba->SetCommandSetL(id);
		if (clear)
			cba->SetCommandL(CEikButtonGroupContainer::ERightSoftkeyPosition, EAknSoftkeyBack, Str(EFpEditStrClear));
		cba->DrawDeferred();
		}

	TPtrC Str(TInt aIndex) const
		{
		return iStrings && aIndex < iStrings->Count() ? TPtrC((*iStrings)[aIndex]) : TPtrC(KNullDesC);
		}

	// a string of r_fpedit_strings with its %U and %N filled in
	void Format(TDes& aOut, TInt aString, const TDesC& aText, TInt aNumber = 0) const
		{
		aOut.Copy(Str(aString).Left(aOut.MaxLength()));
		TInt at = aOut.Find(_L("%U"));
		if (at >= 0)
			{
			aOut.Delete(at, 2);
			aOut.Insert(at, aText.Left(aOut.MaxLength() - aOut.Length()));
			}
		at = aOut.Find(_L("%N"));
		if (at >= 0)
			{
			TBuf<12> n;
			n.AppendNum(aNumber);
			aOut.Delete(at, 2);
			if (aOut.Length() + n.Length() <= aOut.MaxLength())
				aOut.Insert(at, n);
			}
		}

	// Avkon's notes (they go by themselves)
	void NoteL(const TDesC& aText)
		{
		CAknInformationNote* note = new (ELeave) CAknInformationNote;
		note->ExecuteLD(aText);
		}

	// ---- queries (Avkon's: fpedit.rss) ----
	TBool QueryTextL(const TDesC& aPrompt, TDes& aText)
		{
		CAknTextQueryDialog* dlg = CAknTextQueryDialog::NewL(aText);
		dlg->PrepareLC(R_FPEDIT_TEXT_QUERY);
		dlg->SetPromptL(aPrompt);
		return dlg->RunLD() != 0;
		}

	TBool ConfirmL(const TDesC& aText)
		{
		CAknQueryDialog* dlg = CAknQueryDialog::NewL();
		dlg->PrepareLC(R_FPEDIT_CONFIRM_QUERY);
		dlg->SetPromptL(aText);
		return dlg->RunLD() != 0;
		}

	// ---- find ----
	void FindAskL()
		{
		TBuf<128> text(iFind);
		if (QueryTextL(Str(EFpEditStrFind), text) && text.Length())
			{
			iFind = text;
			FindL();
			}
		}

	void FindL()
		{
		const TInt from = iEditor->CursorPos();
		TInt at = iEditor->FindTextL(&iFind, from, CEikEdwin::ENoBusyMessage);
		if (at == KErrNotFound && from > 0)
			at = iEditor->FindTextL(&iFind, 0, CEikEdwin::ENoBusyMessage);		// from the start again
		if (at == KErrNotFound)
			{
			NoteL(Str(EFpEditStrNotFound));
			return;
			}
		iEditor->SetSelectionL(at + iFind.Length(), at);
		}

	// the file's encoding and size, as it will be saved
	void DetailsL()
		{
		TInt size = 0;
		TEntry e;
		if (iFile.Length() && iCoeEnv->FsSession().Entry(iFile, e) == KErrNone)
			size = e.iSize;
		TBuf<128> text;
		Format(text, EFpEditStrDetails, TPtrC(EncodingName(iEnc)), size);
		CAknInformationNote* note = new (ELeave) CAknInformationNote(ETrue);
		note->ExecuteLD(text);
		}

	// ---- saving ----
	void SaveOrAskNameL()
		{
		if (iFile.Length())
			SaveToL(iFile);
		else
			SaveAsL();
		}

	void SaveAsL()
		{
		TBuf<128> text;
		if (iFile.Length())
			text.Copy(TParsePtrC(iFile).NameAndExt().Left(text.MaxLength()));
		else
			{
			text.Copy(Str(EFpEditStrUntitled).Left(text.MaxLength() - 4));
			text.Append(KTxtExt);
			}
		if (!QueryTextL(Str(EFpEditStrSaveAs), text) || !text.Length())
			{
			iAfter = EAfterNothing;
			return;
			}
		// a name in the current file's folder (or the default one); ".txt" when it has no extension
		TFileName name(Folder());
		name.Append(text.Left(name.MaxLength() - name.Length() - 4));
		if (!TParsePtrC(name).ExtPresent())
			name.Append(KTxtExt);
		TEntry e;
		if (name.CompareF(iFile) != 0 && iCoeEnv->FsSession().Entry(name, e) == KErrNone)
			{
			TBuf<128> q;
			Format(q, EFpEditStrReplaceFile, TParsePtrC(name).NameAndExt());
			if (!ConfirmL(q))
				{
				iAfter = EAfterNothing;
				return;
				}
			}
		SaveToL(name);
		}

	void SaveToL(const TDesC& aName)
		{
		RFs& fs = iCoeEnv->FsSession();
		HBufC* text = iEditor->GetTextInHBufL();
		if (!text)
			text = KNullDesC().AllocL();
		CleanupStack::PushL(text);
		TEncoding enc = iEnc;
		HBufC8* bytes = EncodeLC(*text, enc, iCrLf);
		// a new file beside it, then in its place: a full disk does not leave half a file
		TFileName tmp(aName);
		tmp.Append(_L("~"));
		RFile f;
		TInt r = f.Replace(fs, tmp, EFileWrite);
		if (r == KErrNone)
			{
			r = f.Write(*bytes);
			if (r == KErrNone)
				r = f.Flush();
			f.Close();
			}
		if (r == KErrNone)
			r = fs.Replace(tmp, aName);
		else
			fs.Delete(tmp);
		RDebug::Print(_L("fpedit: save %S (%d bytes, %s) -> %d"), &aName, bytes->Length(), EncodingName(enc), r);
		CleanupStack::PopAndDestroy(2, text);
		if (r != KErrNone)
			{
			TBuf<64> m;
			Format(m, EFpEditStrNotSaved, KNullDesC, r);
			NoteL(m);
			iAfter = EAfterNothing;
			return;
			}
		iFile = aName;
		iEnc = enc;
		iModified = EFalse;
		UpdateTitleL();
		CAknConfirmationNote* note = new (ELeave) CAknConfirmationNote;
		note->ExecuteLD(Str(EFpEditStrSaved));
		ContinueL();
		}

	// ---- leaving the text: the question first when it changed ----
	void AskSaveThenL(TAfter aAfter)
		{
		iAfter = aAfter;
		if (iModified && ConfirmL(Str(EFpEditStrSaveChanges)))
			SaveOrAskNameL();		// ContinueL when it is saved
		else
			ContinueL();
		}

	void ContinueL()
		{
		const TAfter after = iAfter;
		iAfter = EAfterNothing;
		switch (after)
			{
		case EAfterExit:
			static_cast<CEikAppUi*>(iCoeEnv->AppUi())->HandleCommandL(EEikCmdExit);
			break;
		case EAfterOpen:
			OpenPickerL(Folder());
			break;
		case EAfterNew:
			{
			const TPtrC empty;
			iEditor->SetTextL(&empty);
			iEditor->HandleTextChangedL();
			}
			iFile.Zero();
			iEnc = EUtf8;
			iCrLf = ETrue;
			iModified = EFalse;
			UpdateTitleL();
			UpdateCbaL();
			DrawDeferred();
			break;
		default:
			break;
			}
		}

	// ---- the file picker: an S60 list (a folder and a page icon from Avkon's own icon file), the title pane naming
	// the folder ----
	void ConstructPickerL()
		{
		iPickList = new (ELeave) CAknSingleGraphicStyleListBox;
		iPickList->SetContainerWindowL(*this);
		iPickList->ConstructL(this, EAknListBoxSelectionList);
		iPickList->CreateScrollBarFrameL(ETrue);
		iPickList->ScrollBarFrame()->SetScrollBarVisibilityL(CEikScrollBarFrame::EOff, CEikScrollBarFrame::EAuto);
		iPickList->View()->SetListEmptyTextL(Str(EFpEditStrNoFiles));
		CAknIconArray* icons = new (ELeave) CAknIconArray(2);
		CleanupStack::PushL(icons);
		TRAPD(err, AppendIconL(*icons, EMbmAvkonQgn_prop_folder_small, EMbmAvkonQgn_prop_folder_small_mask);
				AppendIconL(*icons, EMbmAvkonQgn_prop_nrtyp_note, EMbmAvkonQgn_prop_nrtyp_note_mask));
		if (err != KErrNone)
			RDebug::Printf("fpedit: the picker's icons not loaded (%d)", err);
		iPickIcons = icons->Count() == 2;
		iPickList->ItemDrawer()->ColumnData()->SetIconArray(icons);
		CleanupStack::Pop(icons);
		}

	static void AppendIconL(CAknIconArray& aIcons, TInt aId, TInt aMask)
		{
		CFbsBitmap* bitmap = NULL;
		CFbsBitmap* mask = NULL;
		AknIconUtils::CreateIconL(bitmap, mask, AknIconUtils::AvkonIconFileName(), aId, aMask);
		AknIconUtils::SetSize(bitmap, TSize(20, 20));
		CGulIcon* icon = CGulIcon::NewL(bitmap, mask);
		CleanupStack::PushL(icon);
		aIcons.AppendL(icon);
		CleanupStack::Pop(icon);
		}

	// the current file's folder; with none, the memory card's root, else C:'s
	TFileName Folder() const
		{
		if (iFile.Length())
			return TParsePtrC(iFile).DriveAndPath();
		TVolumeInfo v;
		return TFileName(iCoeEnv->FsSession().Volume(v, EDriveE) == KErrNone ? _L("E:\\") : _L("C:\\"));
		}

	void OpenPickerL(const TDesC& aFolder)
		{
		iPick.ResetAndDestroy();
		iPickFolder = aFolder;
		RFs& fs = iCoeEnv->FsSession();
		if (!aFolder.Length())
			{
			// the drives: C:, and E: when there is a card
			const TText drives[] = { 'C', 'E' };
			for (TInt i = 0; i < 2; ++i)
				{
				TVolumeInfo v;
				if (fs.Volume(v, drives[i] - 'A') != KErrNone)
					continue;
				TPickEntry* e = new (ELeave) TPickEntry;
				e->iName.Append(drives[i]);
				e->iName.Append(_L(":"));
				e->iFolder = ETrue;
				iPick.AppendL(e);
				}
			}
		else
			{
			CDir* dir = NULL;
			if (fs.GetDir(aFolder, KEntryAttMaskSupported, ESortByName | EDirsFirst, dir) == KErrNone)
				{
				CleanupStack::PushL(dir);
				for (TInt i = 0; i < dir->Count(); ++i)
					{
					const TEntry& en = (*dir)[i];
					if (en.IsHidden() || en.IsSystem())
						continue;
					TBool show = en.IsDir();
					for (TInt k = 0; !show && k < TInt(sizeof(KTextExts) / sizeof(KTextExts[0])); ++k)
						show = TParsePtrC(en.iName).Ext().CompareF(TPtrC(KTextExts[k])) == 0;
					if (!show)
						continue;
					TPickEntry* e = new (ELeave) TPickEntry;
					e->iName = en.iName;
					e->iFolder = en.IsDir();
					iPick.AppendL(e);
					}
				CleanupStack::PopAndDestroy(dir);
				}
			}
		CDesCArray* items = static_cast<CDesCArray*>(iPickList->Model()->ItemTextArray());
		items->Reset();
		for (TInt i = 0; i < iPick.Count(); ++i)
			{
			TBuf<KMaxFileName + 4> row;
			if (iPickIcons)
				row.Append(iPick[i]->iFolder ? _L("0") : _L("1"));
			row.Append('\t');
			row.Append(iPick[i]->iName.Left(KMaxFileName));
			items->AppendL(row);
			}
		iPickList->HandleItemAdditionL();
		if (iPick.Count())
			iPickList->SetCurrentItemIndex(0);
		SetMode(EPicker);
		}

	void PickOpenL()
		{
		const TInt sel = iPickList->CurrentItemIndex();
		if (sel < 0 || sel >= iPick.Count())
			return;
		const TPickEntry& e = *iPick[sel];
		TFileName path(iPickFolder);
		path.Append(e.iName);
		if (e.iFolder)
			{
			path.Append('\\');
			OpenPickerL(path);
			}
		else
			{
			SetMode(EEdit);
			OpenL(path);
			}
		}

	// the folder above; from a drive's root, the drives; from the drives, back to the text
	void PickBackL()
		{
		if (!iPickFolder.Length())
			{
			SetMode(EEdit);
			return;
			}
		TFileName up(iPickFolder);
		up.SetLength(up.Length() - 1);
		const TInt slash = up.LocateReverse('\\');
		up.SetLength(slash >= 0 ? slash + 1 : 0);
		OpenPickerL(up.Length() > 3 || (up.Length() == 3 && up[2] == '\\') ? up : TFileName());
		}

	CEikEdwin* iEditor;
	CAknSingleGraphicStyleListBox* iPickList;
	TBool iPickIcons;		// the picker's two icons loaded
	CDesCArray* iStrings;	// r_fpedit_strings (TFpEditString)
	TMode iMode;
	TInt iCbaId;			// the soft keys shown (UpdateCbaL)
	TBool iCbaClear;		// the right one says Clear
	TBuf<128> iFind;
	TFileName iFile;
	TEncoding iEnc;
	TBool iCrLf;
	TBool iModified;
	TAfter iAfter;
	RPointerArray<TPickEntry> iPick;
	TFileName iPickFolder;
	};

class CEditAppUi : public CAknAppUi
	{
	// hidden from the menu (its registration), but not from Active applications while it runs (2026-12-07): the
	// framework marks the window group hidden from the registration (CEikonEnv::UpdateTaskNameL, after ConstructL
	// too), and the list leaves hidden ones out. So again each time it comes to the front
	void ShowInTaskList()
		{
		CApaWindowGroupName* wgName = NULL;
		TRAPD(err, wgName = CApaWindowGroupName::NewL(iCoeEnv->WsSession(), iCoeEnv->RootWin().Identifier()));
		if (err == KErrNone)
			{
			if (wgName->Hidden())
				{
				wgName->SetHidden(EFalse);
				wgName->SetWindowGroupName(iCoeEnv->RootWin());
				}
			delete wgName;
			}
		}
	void HandleForegroundEventL(TBool aForeground)
		{
		CAknAppUi::HandleForegroundEventL(aForeground);
		if (aForeground)
			ShowInTaskList();
		}
public:
	void ConstructL()
		{
		// an S60 application (2026-12-09): its resource file (fpedit.rss), the skin, the status pane and the CBA
		BaseConstructL(EAknEnableSkin);
		ShowInTaskList();
		iView = new (ELeave) CEditView;
		iView->SetMopParent(this);
		iView->ConstructL(ClientRect());
		AddToStackL(iView);
		if (iPendingFile.Length())
			iView->OpenL(iPendingFile);
		}
	~CEditAppUi()
		{
		if (iView)
			{
			RemoveFromStack(iView);
			delete iView;
			}
		}
	// the system's exit (End, the task list, shutdown) closes it at once: see the header about End; the rest is the
	// view's (Back and Options > Exit ask about unsaved changes first)
	void HandleCommandL(TInt aCommand)
		{
		if (aCommand == EEikCmdExit || !iView)
			Exit();
		else
			iView->CommandL(aCommand);
		}
	void DynInitMenuPaneL(TInt aResourceId, CEikMenuPane* aMenuPane)
		{
		if (iView)
			iView->DynInitMenuPaneL(aResourceId, aMenuPane);
		}
	void HandleResourceChangeL(TInt aType)
		{
		CAknAppUi::HandleResourceChangeL(aType);
		if (iView && aType == KEikDynamicLayoutVariantSwitch)
			iView->SetRect(ClientRect());
		}
	// the document on the command line (the file browser's) stays as it is: Uikon's own version puts the
	// application's default document name in its place (empty here), and then nothing was opened (2026-11-30).
	// ETrue for a file that is there: CEikonEnv then calls the document's OpenFileL with it
	TBool ProcessCommandParametersL(TApaCommand /*aCommand*/, TFileName& aDocumentName, const TDesC8& /*aTail*/)
		{
		RDebug::Print(_L("fpedit: command line document '%S'"), &aDocumentName);
		return aDocumentName.Length() && ConeUtils::FileExists(aDocumentName);
		}
	// a document named on the command line (the file browser's): opened now, or after ConstructL
	void OpenFileL(const TDesC& aFile)
		{
		if (!iView)
			iPendingFile = aFile;
		else if (iView->File().CompareF(aFile) != 0)		// not the one opened from the command line already
			iView->OpenL(aFile);
		}
private:
	CEditView* iView;
	TFileName iPendingFile;
	};

class CEditDocument : public CAknDocument
	{
public:
	CEditDocument(CEikApplication& aApp) : CAknDocument(aApp) {}
	// the file browser starts the editor with the file's name (CApaCommandLine's document name)
	CFileStore* OpenFileL(TBool /*aDoOpen*/, const TDesC& aFilename, RFs& /*aFs*/)
		{
		RDebug::Print(_L("fpedit: document %S"), &aFilename);
		if (iEditUi)
			iEditUi->OpenFileL(aFilename);
		return NULL;
		}
	void OpenFileL(CFileStore*& aFileStore, RFile& aFile)
		{
		aFileStore = NULL;
		TFileName name;
		aFile.FullName(name);
		if (iEditUi)
			iEditUi->OpenFileL(name);
		}
private:
	CEikAppUi* CreateAppUiL()
		{
		iEditUi = new (ELeave) CEditAppUi;
		return iEditUi;
		}
	CEditAppUi* iEditUi;
	};

class CEditApplication : public CAknApplication
	{
private:
	TUid AppDllUid() const { return KUidFpEdit; }
	CApaDocument* CreateDocumentL() { return new (ELeave) CEditDocument(*this); }
	};

static CApaApplication* NewApplication()
	{
	return new CEditApplication;
	}

GLDEF_C TInt E32Main()
	{
	return EikStart::RunApplication(NewApplication);
	}
