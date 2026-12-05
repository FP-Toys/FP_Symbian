// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpedit.cpp -- FP_Symbian's text editor ("Notepad" in the menu): a small application around CEikEdwin, in place of DEdit.
//
// Why (2026-11-30, docs/work-plan.md task 9, the user's request): DEdit is a third-party freeware package unpacked into
// the ROM; the user wanted our own editor, built here and also as a .sis, that:
//   1. opens .txt files (from the file browser, which starts it with the file's name, or with Options > Open)
//   2. edits with the phone's keypad (multi-tap: our FEP, fpfep, types into the CEikEdwin as into any editor)
//   3. saves, and saves as another name
//   4. finds text in the document (Find, Find next: from the cursor on, then from the start again)
//   5. reads and writes UTF-8 (with or without a byte order mark); UTF-16 files (with their mark) and other 8-bit
//      files (taken as Latin-1) are read too, and written back as they came. A Latin-1 file that gains a character
//      beyond Latin-1 is written as UTF-8. The line ends are kept as the file had them (CR LF or LF)
//   6. looks like the Nokia phones' editors: the title band (the file's name, '*' when changed), the editing area,
//      and the soft keys: Options (left; the selection key too) and Clear / Back (right: our FEP deletes with it
//      while the editor has text; on an empty editor it is Back)
// The modes: editing, the Options menu (a list above the soft keys: Find, Find next, Save, Save as, Open, New, Exit;
// 1..7 pick an item), a prompt (one line, for Find and Save as), the file picker (folders and text files; Back goes
// up, then to the drives) and a question (Yes / No: save the changes? replace the file?). While a list or a question
// is up, neither editor has the focus, so that the digits are not typed into the text.
// End (fphome closes the application in front) closes it without asking: there would be no time to answer.
// Loops that GCC would turn into memcpy/memset/strlen calls are avoided (no DLL here exports those: a link stub).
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
#include "fpui.h"

namespace
{
const TUid KUidFpEdit = { 0xE0FB0035 };
const TInt KMaxFileBytes = 1024 * 1024;		// a larger file is not opened (the phone has 16 MB of RAM)
const TInt KMessageUs = 3000000;			// a message in the title band, this long
const TText KParagraph = 0x2029;			// CEditableText::EParagraphDelimiter
const TText KLineBreak = 0x2028;			// CEditableText::ELineBreak
_LIT(KUntitled, "Untitled.txt");

enum TEncoding { EUtf8, EUtf8Bom, EUtf16Le, EUtf16Be, ELatin1 };
enum TMode { EEdit, EMenu, EPrompt, EPicker, EQuestion };
enum TPromptFor { EPromptFind, EPromptSaveAs };
enum TAfter { EAfterNothing, EAfterExit, EAfterOpen, EAfterNew };
enum TQuestion { EQuestionSaveChanges, EQuestionReplace };
enum TMenuItem { EMenuFind, EMenuFindNext, EMenuSave, EMenuSaveAs, EMenuOpen, EMenuNew, EMenuExit, EMenuCount };
const TText* const KMenu[EMenuCount] =
	{
	(const TText*)L"Find", (const TText*)L"Find next", (const TText*)L"Save", (const TText*)L"Save as",
	(const TText*)L"Open", (const TText*)L"New", (const TText*)L"Exit"
	};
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
		delete iInput;
		delete iMessageTimer;
		iPick.ResetAndDestroy();
		}

	void SetEditorFontL(CEikEdwin& aEditor)
		{
		const CFont* normal = iCoeEnv->NormalFont();
		TCharFormat format;
		TCharFormatMask mask;
		format.iFontSpec = normal->FontSpecInTwips();
		mask.SetAttrib(EAttFontTypeface);
		mask.SetAttrib(EAttFontHeight);
		CCharFormatLayer* layer = CCharFormatLayer::NewL(format, mask);
		aEditor.SetCharFormatLayer(layer);		// takes it
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		iEditor = new (ELeave) CEikEdwin;
		iEditor->SetContainerWindowL(*this);
		iEditor->ConstructL(CEikEdwin::ENoAutoSelection | CEikEdwin::EAllowUndo, 0, 0, 0);
		iEditor->SetEdwinObserver(this);
		iInput = new (ELeave) CEikEdwin;
		iInput->SetContainerWindowL(*this);
		iInput->ConstructL(CEikEdwin::ENoAutoSelection | CEikEdwin::ENoLineOrParaBreaks, 0, 255, 1);
		iInput->SetEdwinObserver(this);
		iInput->MakeVisible(EFalse);
		// the text in the system font at its normal size: the editors' default format (a size in twips) came out at
		// about 8 pixels here, too small to read Hebrew (DejaVu Sans Condensed, 2026-12-03)
		SetEditorFontL(*iEditor);
		SetEditorFontL(*iInput);
		iMessageTimer = CPeriodic::NewL(CActive::EPriorityStandard);
		iEnc = EUtf8;
		iCrLf = ETrue;
		SetRect(aRect);
		ActivateL();
		SetMode(EEdit);
		}

	// a file given on the command line (the file browser's), or by Options > Open
	void OpenL(const TDesC& aFile)
		{
		RFs& fs = iCoeEnv->FsSession();
		RFile f;
		TInt r = f.Open(fs, aFile, EFileRead | EFileShareReadersOnly);
		if (r != KErrNone)
			{
			Message(_L("Cannot open the file"));
			RDebug::Print(_L("fpedit: open %S -> %d"), &aFile, r);
			return;
			}
		CleanupClosePushL(f);
		TInt size = 0;
		User::LeaveIfError(f.Size(size));
		if (size > KMaxFileBytes)
			{
			CleanupStack::PopAndDestroy(&f);
			Message(_L("The file is too big"));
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
		RDebug::Print(_L("fpedit: opened %S, %d bytes, %s, %s"), &aFile, size, EncodingName(iEnc),
			iCrLf ? (const TText*)L"CR LF" : (const TText*)L"LF");
		TBuf<64> m;
		m.Format(_L("%s, %d bytes"), EncodingName(iEnc), size);
		Message(m);
		}

	const TDesC& File() const { return iFile; }

	// End, Exit: no question when nothing changed
	void ExitL()
		{
		AskSaveThenL(EAfterExit);
		}

private:
	// ---- CCoeControl ----
	TInt CountComponentControls() const { return 2; }
	CCoeControl* ComponentControl(TInt aIndex) const { return aIndex == 0 ? iEditor : iInput; }

	void SizeChanged()
		{
		Layout();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey)
			{
			if (iMode == EEdit)
				return iEditor->OfferKeyEventL(aKey, aType);
			if (iMode == EPrompt)
				return iInput->OfferKeyEventL(aKey, aType);
			return EKeyWasNotConsumed;
			}
		const TUint code = aKey.iCode;
		switch (iMode)
			{
		case EEdit:
			if (code == EKeyDevice0 || code == EKeyDevice3 || code == EKeyOK)
				{
				iMenuSel = 0;
				SetMode(EMenu);
				return EKeyWasConsumed;
				}
			if (code == EKeyDevice1)		// it reaches here only with no text (fpfep makes it Clear otherwise)
				{
				ExitL();
				return EKeyWasConsumed;
				}
			return iEditor->OfferKeyEventL(aKey, aType);
		case EMenu:
			if (code == EKeyUpArrow || code == EKeyDownArrow)
				{
				iMenuSel = (iMenuSel + (code == EKeyUpArrow ? EMenuCount - 1 : 1)) % EMenuCount;
				DrawDeferred();
				}
			else if (code >= '1' && code < TUint('1' + EMenuCount))
				MenuItemL(TInt(code - '1'));
			else if (code == EKeyDevice0 || FpUi::IsSelect(code))
				MenuItemL(iMenuSel);
			else if (code == EKeyDevice1)
				SetMode(EEdit);
			return EKeyWasConsumed;
		case EPrompt:
			if (code == EKeyDevice0 || FpUi::IsSelect(code))
				{
				PromptDoneL();
				return EKeyWasConsumed;
				}
			if (code == EKeyDevice1)		// an empty prompt: cancel
				{
				iAfter = EAfterNothing;
				SetMode(EEdit);
				return EKeyWasConsumed;
				}
			return iInput->OfferKeyEventL(aKey, aType);
		case EPicker:
			PickerKeyL(code);
			return EKeyWasConsumed;
		case EQuestion:
			if (code == EKeyDevice0 || FpUi::IsSelect(code))
				AnswerL(ETrue);
			else if (code == EKeyDevice1)
				AnswerL(EFalse);
			return EKeyWasConsumed;
			}
		return EKeyWasNotConsumed;
		}

	void Draw(const TRect& /*aRect*/) const
		{
		CWindowGc& gc = SystemGc();
		const CFont& font = *iCoeEnv->NormalFont();
		TBuf<80> title;
		if (iMessage.Length())
			title = iMessage;
		else
			{
			title = (iFile.Length() ? TParsePtrC(iFile).NameAndExt() : TPtrC(KUntitled)).Left(title.MaxLength() - 1);
			if (iModified)
				title.Append('*');
			}
		TPtrC left(_L("Options")), right(iEditor->TextLength() ? _L("Clear") : _L("Exit"));	// Exit on the main screen, as every application (2026-12-03)
		switch (iMode)
			{
		case EMenu:
		case EPicker:
			left.Set(_L("Select"));
			right.Set(iMode == EMenu ? _L("Cancel") : _L("Back"));
			break;
		case EPrompt:
			left.Set(_L("OK"));
			right.Set(iInput->TextLength() ? _L("Clear") : _L("Cancel"));
			break;
		case EQuestion:
			left.Set(_L("Yes"));
			right.Set(_L("No"));
			break;
		default:
			break;
			}
		const TRect body = FpUi::Frame(gc, Rect(), font, title, left, right);
		const TInt line = FpUi::LineHeight(font);
		if (iMode == EMenu)
			{
			const TRect box(TPoint(body.iTl.iX, body.iBr.iY - EMenuCount * line), body.iBr);
			FpUi::Fill(gc, box, FpUi::SoftBand());
			for (TInt i = 0; i < EMenuCount; ++i)
				{
				const TRect row(TPoint(box.iTl.iX, box.iTl.iY + i * line), TSize(box.Width(), line));
				if (i == iMenuSel)
					FpUi::Highlight(gc, row);
				TBuf<24> item;
				item.AppendNum(i + 1);
				item.Append(_L("  "));
				item.Append(TPtrC(KMenu[i]));
				FpUi::Text(gc, font, row, item, -1, i == iMenuSel ? FpUi::SelectedText() : FpUi::Text());
				}
			}
		else if (iMode == EPrompt || iMode == EQuestion)
			{
			const TRect band = PromptBand(body, line);
			FpUi::Fill(gc, band, FpUi::SoftBand());
			FpUi::Text(gc, font, TRect(band.iTl, TSize(band.Width(), line)), iPromptText, -1, FpUi::Accent());
			}
		else if (iMode == EPicker)
			DrawPicker(gc, font, body, line);
		}

	// ---- MEikEdwinObserver ----
	void HandleEdwinEventL(CEikEdwin* aEdwin, TEdwinEvent aEvent)
		{
		if (aEdwin == iEditor && aEvent == EEventTextUpdate && !iModified)
			{
			iModified = ETrue;
			Window().Invalidate(TitleRect());
			}
		if (aEdwin == iInput && aEvent == EEventTextUpdate)
			Window().Invalidate(SoftRect());		// Clear / Cancel
		if (aEdwin == iEditor && aEvent == EEventTextUpdate)
			Window().Invalidate(SoftRect());		// Clear / Back
		}

	// ---- the modes ----
	void SetMode(TMode aMode)
		{
		iMode = aMode;
		iEditor->MakeVisible(aMode != EPicker);
		iInput->MakeVisible(aMode == EPrompt);
		iEditor->SetFocus(aMode == EEdit);
		iInput->SetFocus(aMode == EPrompt);
		Layout();
		DrawDeferred();
		}

	void Layout()
		{
		if (!iEditor)
			return;
		const CFont& font = *iCoeEnv->NormalFont();
		const TInt line = FpUi::LineHeight(font);
		const TRect body(TPoint(Rect().iTl.iX, Rect().iTl.iY + line), TPoint(Rect().iBr.iX, Rect().iBr.iY - line));
		TRect edit(body);
		if (iMode == EMenu)
			edit.iBr.iY -= EMenuCount * line;
		else if (iMode == EPrompt || iMode == EQuestion)
			edit.iBr.iY = PromptBand(body, line).iTl.iY;
		if (edit.Height() < line)
			edit.iBr.iY = edit.iTl.iY + line;
		iEditor->SetRect(edit);
		const TRect band = PromptBand(body, line);
		iInput->SetRect(TRect(TPoint(band.iTl.iX + 4, band.iTl.iY + line), TPoint(band.iBr.iX - 4, band.iBr.iY - 4)));
		}

	TRect PromptBand(const TRect& aBody, TInt aLine) const
		{
		return TRect(TPoint(aBody.iTl.iX, aBody.iBr.iY - 2 * aLine - 4), aBody.iBr);
		}

	TRect TitleRect() const
		{
		return TRect(Rect().iTl, TSize(Rect().Width(), FpUi::LineHeight(*iCoeEnv->NormalFont())));
		}

	TRect SoftRect() const
		{
		return TRect(TPoint(Rect().iTl.iX, Rect().iBr.iY - FpUi::LineHeight(*iCoeEnv->NormalFont())), Rect().iBr);
		}

	void Message(const TDesC& aText)
		{
		iMessage = aText.Left(iMessage.MaxLength());
		iMessageTimer->Cancel();
		iMessageTimer->Start(KMessageUs, KMessageUs, TCallBack(MessageGone, this));
		Window().Invalidate(TitleRect());
		}

	static TInt MessageGone(TAny* aSelf)
		{
		CEditView* self = static_cast<CEditView*>(aSelf);
		self->iMessageTimer->Cancel();
		self->iMessage.Zero();
		self->Window().Invalidate(self->TitleRect());
		return 0;
		}

	// ---- the menu ----
	void MenuItemL(TInt aItem)
		{
		SetMode(EEdit);
		switch (aItem)
			{
		case EMenuFind:
			PromptL(EPromptFind, _L("Find:"), iFind);
			break;
		case EMenuFindNext:
			if (iFind.Length())
				FindL();
			else
				PromptL(EPromptFind, _L("Find:"), iFind);
			break;
		case EMenuSave:
			SaveOrAskNameL();
			break;
		case EMenuSaveAs:
			PromptL(EPromptSaveAs, _L("Save as:"), iFile.Length() ? TParsePtrC(iFile).NameAndExt() : TPtrC(KUntitled));
			break;
		case EMenuOpen:
			AskSaveThenL(EAfterOpen);
			break;
		case EMenuNew:
			AskSaveThenL(EAfterNew);
			break;
		case EMenuExit:
			ExitL();
			break;
			}
		}

	// ---- find ----
	void FindL()
		{
		const TInt from = iEditor->CursorPos();
		TInt at = iEditor->FindTextL(&iFind, from, CEikEdwin::ENoBusyMessage);
		if (at == KErrNotFound && from > 0)
			at = iEditor->FindTextL(&iFind, 0, CEikEdwin::ENoBusyMessage);		// from the start again
		if (at == KErrNotFound)
			{
			Message(_L("Not found"));
			return;
			}
		iEditor->SetSelectionL(at + iFind.Length(), at);
		}

	// ---- the prompt (Find, Save as) ----
	void PromptL(TPromptFor aFor, const TDesC& aLabel, const TDesC& aText)
		{
		iPromptFor = aFor;
		iPromptText = aLabel;
		iInput->SetTextL(&aText);
		iInput->SetSelectionL(aText.Length(), 0);
		SetMode(EPrompt);
		}

	void PromptDoneL()
		{
		HBufC* text = iInput->GetTextInHBufL();
		if (!text || !text->Length())
			{
			delete text;
			return;
			}
		CleanupStack::PushL(text);
		SetMode(EEdit);
		if (iPromptFor == EPromptFind)
			{
			iFind = text->Left(iFind.MaxLength());
			FindL();
			}
		else
			{
			// a name in the current file's folder (or the default one); ".txt" when it has no extension
			TFileName name(Folder());
			name.Append(text->Left(name.MaxLength() - name.Length() - 4));
			if (!TParsePtrC(name).ExtPresent())
				name.Append(_L(".txt"));
			TEntry e;
			if (name.CompareF(iFile) != 0 && iCoeEnv->FsSession().Entry(name, e) == KErrNone)
				{
				iPendingName = name;
				TBuf<80> q(_L("Replace "));
				q.Append(TParsePtrC(name).NameAndExt().Left(60));
				q.Append('?');
				AskL(EQuestionReplace, q);
				}
			else
				SaveToL(name);
			}
		CleanupStack::PopAndDestroy(text);
		}

	// ---- saving ----
	void SaveOrAskNameL()
		{
		if (iFile.Length())
			SaveToL(iFile);
		else
			PromptL(EPromptSaveAs, _L("Save as:"), KUntitled);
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
			TBuf<40> m;
			m.Format(_L("Not saved (error %d)"), r);
			Message(m);
			iAfter = EAfterNothing;
			return;
			}
		iFile = aName;
		iEnc = enc;
		iModified = EFalse;
		Message(_L("Saved"));
		ContinueL();
		}

	// ---- questions, and what comes after them ----
	void AskSaveThenL(TAfter aAfter)
		{
		iAfter = aAfter;
		if (iModified)
			AskL(EQuestionSaveChanges, _L("Save changes?"));
		else
			ContinueL();
		}

	void AskL(TQuestion aQuestion, const TDesC& aText)
		{
		iQuestion = aQuestion;
		iPromptText = aText.Left(iPromptText.MaxLength());
		SetMode(EQuestion);
		}

	void AnswerL(TBool aYes)
		{
		SetMode(EEdit);
		if (iQuestion == EQuestionReplace)
			{
			if (aYes)
				SaveToL(iPendingName);
			else
				iAfter = EAfterNothing;
			return;
			}
		if (aYes)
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
			}
			iFile.Zero();
			iEnc = EUtf8;
			iCrLf = ETrue;
			iModified = EFalse;
			DrawDeferred();
			break;
		default:
			break;
			}
		}

	// ---- the file picker ----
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
		iPickSel = 0;
		iPickTop = 0;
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
		SetMode(EPicker);
		}

	void PickerKeyL(TUint aCode)
		{
		const TInt n = iPick.Count();
		if ((aCode == EKeyUpArrow || aCode == EKeyDownArrow) && n)
			{
			iPickSel = (iPickSel + (aCode == EKeyUpArrow ? n - 1 : 1)) % n;
			DrawDeferred();
			}
		else if ((aCode == EKeyDevice0 || FpUi::IsSelect(aCode)) && n)
			{
			const TPickEntry& e = *iPick[iPickSel];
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
		else if (aCode == EKeyDevice1)
			{
			if (!iPickFolder.Length())
				SetMode(EEdit);				// the drives: back to the text
			else
				{
				// the folder above; from a drive's root, the drives
				TFileName up(iPickFolder);
				up.SetLength(up.Length() - 1);
				const TInt slash = up.LocateReverse('\\');
				up.SetLength(slash >= 0 ? slash + 1 : 0);
				OpenPickerL(up.Length() > 3 || (up.Length() == 3 && up[2] == '\\') ? up : TFileName());
				}
			}
		}

	void DrawPicker(CWindowGc& aGc, const CFont& aFont, const TRect& aBody, TInt aLine) const
		{
		FpUi::Text(aGc, aFont, TRect(aBody.iTl, TSize(aBody.Width(), aLine)),
				iPickFolder.Length() ? TPtrC(iPickFolder) : TPtrC(_L("Drives")), -1, FpUi::Accent());
		const TInt rows = aBody.Height() / aLine - 1;
		if (!iPick.Count())
			{
			FpUi::Text(aGc, aFont, TRect(TPoint(aBody.iTl.iX, aBody.iTl.iY + aLine), TSize(aBody.Width(), aLine)),
					_L("No text files"), 0, FpUi::Dim());
			return;
			}
		CEditView* self = const_cast<CEditView*>(this);
		if (iPickSel < iPickTop)
			self->iPickTop = iPickSel;
		else if (iPickSel >= iPickTop + rows)
			self->iPickTop = iPickSel - rows + 1;
		for (TInt i = iPickTop; i < iPick.Count() && i < iPickTop + rows; ++i)
			{
			const TRect row(TPoint(aBody.iTl.iX, aBody.iTl.iY + (i - iPickTop + 1) * aLine), TSize(aBody.Width(), aLine));
			if (i == iPickSel)
				FpUi::Highlight(aGc, row);
			TFileName name(iPick[i]->iName);
			if (iPick[i]->iFolder && iPickFolder.Length())
				name.Insert(0, _L("[ ] "));
			TPtrC shown(name);
			while (shown.Length() > 1 && aFont.TextWidthInPixels(shown) > row.Width() - 12)
				shown.Set(shown.Left(shown.Length() - 1));
			FpUi::Text(aGc, aFont, row, shown, -1, i == iPickSel ? FpUi::SelectedText() : FpUi::Text());
			}
		}

	CEikEdwin* iEditor;
	CEikEdwin* iInput;
	CPeriodic* iMessageTimer;
	TMode iMode;
	TInt iMenuSel;
	TPromptFor iPromptFor;
	TBuf<80> iPromptText;
	TBuf<64> iMessage;
	TBuf<128> iFind;
	TFileName iFile;
	TFileName iPendingName;
	TEncoding iEnc;
	TBool iCrLf;
	TBool iModified;
	TAfter iAfter;
	TQuestion iQuestion;
	RPointerArray<TPickEntry> iPick;
	TFileName iPickFolder;
	TInt iPickSel;
	TInt iPickTop;
	};

class CEditAppUi : public CAknAppUi
	{
public:
	void ConstructL()
		{
		BaseConstructL(ENoAppResourceFile | ENoScreenFurniture);
		iView = new (ELeave) CEditView;
		iView->SetMopParent(this);
		iView->ConstructL(ApplicationRect());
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
	void HandleCommandL(TInt /*aCommand*/)
		{
		Exit();		// the exit commands (End, Exit, a system shutdown): see the header about End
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
