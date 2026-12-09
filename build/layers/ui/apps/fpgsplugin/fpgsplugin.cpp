// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpgsplugin.cpp -- FP_Symbian's own plug-ins for S60's Settings application (GS, mw.gsprofilesrv).
//
// Why our own (2026-12-06, docs/s60-ui/stage4-scan.md): the open release has no date and time plug-in, and S60's
// display, keypad lock and security plug-ins sit on power saving, DRM, telephony and the security UI, none of which
// this phone has. These do only what FP_Symbian does, with the keypad alone:
//   Device > Date and time (KFpGsDateTimeUid, a folder like GS's own, CGSParentPlugin)
//     Time, Date        a row with the value; the select key opens a time or date query (the digits, the arrows)
//     Time format       24-hour or 12-hour, from a list
//   Device > Security (KFpGsSecurityUid)
//     Automatic keypad lock   off, 30 s, 1, 2 or 5 minutes without a key press (the home screen acts on it)
//     Lock code               on: the home screen asks a code to unlock (set twice when turned on; the current one to
//                             turn it off)
//     Change lock code        the current code, then the new one twice
//   Device > Display (KFpGsDisplayUid)
//     Dark mode               on: the dark skin (skin/fpskin.py --dark, KFpDarkSkinUid) for S60's applications and
//                             the dark colours of ours (apps/common/fpui.h); off: the default skin
//     Brightness              the phone's backlight: 20 .. 100 % (lcd.cpp, KFpDisplayHalBrightness; the home screen
//                             sets it again at start-up). "As started" until chosen: the loader's level
//   Their values are in C:\System\Data\fpsettings.ini (apps/common/fpsettings.h); the code only as a hash.
// Each row is a GS "setting dialog" item (EGSItemTypeSettingDialog): GS shows its caption and GetValue's text, and
// calls HandleSelection on the select key; the row then asks its folder to draw again (UpdateView).
// The texts and queries are in fpgsplugin.rss (z:\resource\apps\fpgsplugin.rsc).
#include <e32base.h>
#include <e32debug.h>
#include <e32svr.h>
#include <u32hal.h>
#include <implementationproxy.h>
#include <aknViewAppUi.h>
#include <ConeResLoader.h>
#include <StringLoader.h>
#include <AknQueryDialog.h>
#include <aknlistquerydialog.h>
#include <eiklbx.h>
#include <eiklbm.h>
#include <gsplugininterface.h>
#include <gsparentplugin.h>
#include <gsfwviewuids.h>
#include <gsprivatepluginproviderids.h>
#include <aknnotewrappers.h>
#include <eikenv.h>
#include <centralrepository.h>
#include <AknsSrvClient.h>
#include <AknsPkgID.h>
#include "fpsettings.h"
#include <fpgsplugin.rsg>
#include "fpgsplugin.hrh"

_LIT(KFpGsResourceFile, "z:\\resource\\apps\\fpgsplugin.rsc");

// the plug-ins' common part: our resource file, loaded once per plug-in (each is a view of its own)
static void LoadResourcesL(RConeResourceLoader& aLoader)
	{
	TFileName name(KFpGsResourceFile);
	aLoader.OpenL(name);
	}

// --- a folder of rows ("Date and time", "Security"): a view like GS's own folders, in Device
class CFpGsFolder : public CGSParentPlugin
	{
public:
	static CFpGsFolder* NewL(TInt aId, TInt aCaption, TInt aTitle)
		{
		CFpGsFolder* self = new (ELeave) CFpGsFolder(aId, aCaption);
		CleanupStack::PushL(self);
		self->ConstructL(aTitle);
		CleanupStack::Pop(self);
		return self;
		}
	static CFpGsFolder* NewDateTimeL(TAny* /*aInitParams*/)
		{
		return NewL(KFpGsDateTimeUid, R_FPGS_DATETIME_CAPTION, R_FPGS_DATETIME_TITLE);
		}
	static CFpGsFolder* NewSecurityL(TAny* /*aInitParams*/)
		{
		return NewL(KFpGsSecurityUid, R_FPGS_SECURITY_CAPTION, R_FPGS_SECURITY_TITLE);
		}
	static CFpGsFolder* NewDisplayL(TAny* /*aInitParams*/)
		{
		return NewL(KFpGsDisplayUid, R_FPGS_DISPLAY_CAPTION, R_FPGS_DISPLAY_TITLE);
		}
	~CFpGsFolder() { iResources.Close(); }
	TUid Id() const { return iId; }
	void GetCaptionL(TDes& aCaption) const
		{
		HBufC* text = StringLoader::LoadL(iCaption);
		aCaption.Copy(*text);
		delete text;
		}
	TUid UpperLevelViewUid() { return KGSGenPluginUid; }
	// each row with its value under its caption
	TGSListboxTypes ListBoxType() { return EGSListBoxTypeSettings; }
	TInt PluginProviderCategory() const { return KGSPluginProviderInternal; }
	// the view made again, as when it is opened (a new container): after a skin change GS's container kept white
	// bands where its list does not draw (2026-12-06, the phone and the emulator); opened again it was whole
	void RebuildL()
		{
		if (!iContainerShown)
			return;
		const TVwsViewId prev = iPrevViewId;
		DoDeactivate();
		DoActivateL(prev, KNullUid, KNullDesC8);
		}
private:
	void DoActivateL(const TVwsViewId& aPrevViewId, TUid aCustomMessageId, const TDesC8& aCustomMessage)
		{
		CGSParentPlugin::DoActivateL(aPrevViewId, aCustomMessageId, aCustomMessage);
		iContainerShown = ETrue;
		}
	void DoDeactivate()
		{
		CGSParentPlugin::DoDeactivate();
		iContainerShown = EFalse;
		}
	TBool iContainerShown;
	CFpGsFolder(TInt aId, TInt aCaption) : iId(TUid::Uid(aId)), iCaption(aCaption), iResources(*iCoeEnv) {}
	void ConstructL(TInt aTitle)
		{
		LoadResourcesL(iResources);
		BaseConstructL(R_FPGS_FOLDER_VIEW, aTitle);
		}
	TUid iId;
	TInt iCaption;
	RConeResourceLoader iResources;
	};

// --- a row: a caption, a value, and a query on the select key
class CFpGsRow : public CGSPluginInterface
	{
public:
	~CFpGsRow() { iResources.Close(); }
	TUid Id() const { return iId; }
	void GetCaptionL(TDes& aCaption) const
		{
		HBufC* text = StringLoader::LoadL(iCaption);
		aCaption.Copy(*text);
		delete text;
		}
	TGSListboxItemTypes ItemType() { return EGSItemTypeSettingDialog; }
	TGSMenuActivationItems MenuActivationItem() { return EGSMenuActivationItemChange; }
	TInt PluginProviderCategory() const { return KGSPluginProviderInternal; }
	void GetValue(const TGSPluginValueKeys aKey, TDes& aValue)
		{
		if (aKey != EGSPluginKeySettingsItemValueString)
			{
			CGSPluginInterface::GetValue(aKey, aValue);
			return;
			}
		TRAPD(err, ValueL(aValue));
		if (err != KErrNone)
			aValue.Zero();
		}
	void HandleSelection(const TGSSelectionTypes /*aSelectionType*/)
		{
		TRAPD(err, EditL());
		if (err != KErrNone)
			RDebug::Printf("fpgsplugin: row %08x: edit left %d", iId.iUid, err);
		TRAP_IGNORE(UpdateFolderL());
		}
protected:
	CFpGsRow(TInt aId, TInt aCaption, TUid aFolder)
		: iId(TUid::Uid(aId)), iCaption(aCaption), iFolder(aFolder), iResources(*iCoeEnv) {}
	void ConstructL()
		{
		LoadResourcesL(iResources);
		BaseConstructL();
		}
	virtual void ValueL(TDes& aValue) = 0;
	virtual void EditL() = 0;
private:
	// a row has no view of its own: GS calls HandleSelection, never activates it
	void DoActivateL(const TVwsViewId& /*aPrevViewId*/, TUid /*aCustomMessageId*/, const TDesC8& /*aCustomMessage*/) {}
	void DoDeactivate() {}
	// the folder shows the new value (the GS way, GSPDataHSDPAPlugin.cpp)
	void UpdateFolderL()
		{
		CGSParentPlugin* folder = static_cast<CGSParentPlugin*>(AppUi()->View(iFolder));
		if (!folder)
			return;
		TGSCustomOperationType op = EGSCustomOperationViewActive;
		TBool* active = static_cast<TBool*>(folder->CustomOperationL(&op, NULL));
		if (active && *active)
			folder->UpdateView();
		}
	TUid iId;
	TInt iCaption;
	TUid iFolder;
	RConeResourceLoader iResources;
	};

// a choice from a list query, opened on the current one (aIndex: in, the current; out, the chosen). CAknListQueryDialog
// alone opens on the first row whatever aIndex is (2026-12-06, the emulator)
static TBool ChooseL(TInt aResource, TInt& aIndex)
	{
	const TInt current = aIndex;
	CAknListQueryDialog* query = new (ELeave) CAknListQueryDialog(&aIndex);
	query->PrepareLC(aResource);
	if (current > 0 && current < query->ListBox()->Model()->NumberOfItems())
		query->ListBox()->SetCurrentItemIndex(current);
	return query->RunLD() != 0;
	}

// the home time in the locale's format (aFormat: a TTime::FormatL string from avkon.rsg)
static void FormatHomeTimeL(TDes& aValue, TInt aFormat)
	{
	TTime now;
	now.HomeTime();
	HBufC* format = CCoeEnv::Static()->AllocReadResourceLC(aFormat);
	now.FormatL(aValue, *format);
	CleanupStack::PopAndDestroy(format);
	}

// the home time set, keeping the part the other query did not change (WriteDeviceData: GS has it)
static void SetHomeTimeL(const TTime& aTime)
	{
	const TInt err = User::SetHomeTime(aTime);
	RDebug::Printf("fpgsplugin: home time set (%d)", err);
	User::LeaveIfError(err);
	}

class CFpGsTimeRow : public CFpGsRow
	{
public:
	static CFpGsTimeRow* NewL(TAny* /*aInitParams*/)
		{
		CFpGsTimeRow* self = new (ELeave) CFpGsTimeRow;
		CleanupStack::PushL(self);
		self->ConstructL();
		CleanupStack::Pop(self);
		return self;
		}
private:
	CFpGsTimeRow() : CFpGsRow(KFpGsTimeUid, R_FPGS_TIME_CAPTION, TUid::Uid(KFpGsDateTimeUid)) {}
	void ValueL(TDes& aValue) { FormatHomeTimeL(aValue, R_QTN_TIME_USUAL_WITH_ZERO); }
	void EditL()
		{
		TTime now;
		now.HomeTime();
		TTime time = now;
		CAknTimeQueryDialog* query = CAknTimeQueryDialog::NewL(time);
		if (!query->ExecuteLD(R_FPGS_TIME_QUERY))
			return;
		// the hour and minute from the query, the date and the seconds as they are
		TDateTime d = now.DateTime(), t = time.DateTime();
		d.SetHour(t.Hour());
		d.SetMinute(t.Minute());
		d.SetSecond(0);
		d.SetMicroSecond(0);
		SetHomeTimeL(TTime(d));
		}
	};

class CFpGsDateRow : public CFpGsRow
	{
public:
	static CFpGsDateRow* NewL(TAny* /*aInitParams*/)
		{
		CFpGsDateRow* self = new (ELeave) CFpGsDateRow;
		CleanupStack::PushL(self);
		self->ConstructL();
		CleanupStack::Pop(self);
		return self;
		}
private:
	CFpGsDateRow() : CFpGsRow(KFpGsDateUid, R_FPGS_DATE_CAPTION, TUid::Uid(KFpGsDateTimeUid)) {}
	void ValueL(TDes& aValue) { FormatHomeTimeL(aValue, R_QTN_DATE_USUAL_WITH_ZERO); }
	void EditL()
		{
		TTime now;
		now.HomeTime();
		TTime date = now;
		CAknTimeQueryDialog* query = CAknTimeQueryDialog::NewL(date);
		if (!query->ExecuteLD(R_FPGS_DATE_QUERY))
			return;
		// the day from the query, the time of day as it is
		TDateTime d = date.DateTime(), t = now.DateTime();
		d.SetHour(t.Hour());
		d.SetMinute(t.Minute());
		d.SetSecond(t.Second());
		d.SetMicroSecond(0);
		SetHomeTimeL(TTime(d));
		}
	};

class CFpGsTimeFormatRow : public CFpGsRow
	{
public:
	static CFpGsTimeFormatRow* NewL(TAny* /*aInitParams*/)
		{
		CFpGsTimeFormatRow* self = new (ELeave) CFpGsTimeFormatRow;
		CleanupStack::PushL(self);
		self->ConstructL();
		CleanupStack::Pop(self);
		return self;
		}
private:
	CFpGsTimeFormatRow() : CFpGsRow(KFpGsTimeFormatUid, R_FPGS_TIMEFORMAT_CAPTION, TUid::Uid(KFpGsDateTimeUid)) {}
	void ValueL(TDes& aValue)
		{
		HBufC* text = StringLoader::LoadL(TLocale().TimeFormat() == ETime24 ? R_FPGS_TIMEFORMAT_24 : R_FPGS_TIMEFORMAT_12);
		aValue.Copy(*text);
		delete text;
		}
	void EditL()
		{
		TInt index = TLocale().TimeFormat() == ETime24 ? 0 : 1;
		if (!ChooseL(R_FPGS_TIMEFORMAT_QUERY, index))
			return;
		TLocale locale;
		locale.SetTimeFormat(index == 0 ? ETime24 : ETime12);
		const TInt err = locale.Set();
		RDebug::Printf("fpgsplugin: time format %d set (%d)", index, err);
		}
	};

// --- Security: the settings file, notes, and the lock code queries
static TFpSettings LoadSettings()
	{
	TFpSettings s;
	s.Load(CCoeEnv::Static()->FsSession());
	return s;
	}

static void SaveSettingsL(const TFpSettings& aSettings)
	{
	const TInt err = aSettings.Save(CCoeEnv::Static()->FsSession());
	RDebug::Printf("fpgsplugin: settings saved (%d): autolock %d lockcode %d", err, aSettings.iAutoLock,
		aSettings.iLockCode);
	User::LeaveIfError(err);
	}

static void NoteL(TInt aText, TBool aError)
	{
	HBufC* text = StringLoader::LoadLC(aText);
	if (aError)
		(new (ELeave) CAknErrorNote(ETrue))->ExecuteLD(*text);
	else
		(new (ELeave) CAknConfirmationNote(ETrue))->ExecuteLD(*text);
	CleanupStack::PopAndDestroy(text);
	}

// a code from the keypad (digits as stars, aLabel: new, again, current); EFalse when cancelled
static TBool AskCodeL(TInt aLabel, TDes& aCode)
	{
	aCode.Zero();
	CAknTextQueryDialog* query = CAknTextQueryDialog::NewL(aCode);
	CleanupStack::PushL(query);
	HBufC* label = StringLoader::LoadLC(aLabel);
	query->SetPromptL(*label);
	CleanupStack::PopAndDestroy(label);
	CleanupStack::Pop(query);
	return query->ExecuteLD(R_FPGS_CODE_QUERY) != 0;
	}

// a new code, typed twice and at least 4 digits; its hash in aHash; EFalse when cancelled or not the same twice
static TBool AskNewCodeL(TUint32& aHash)
	{
	TBuf<8> first, second;
	if (!AskCodeL(R_FPGS_CODE_NEW, first))
		return EFalse;
	if (first.Length() < 4)
		{
		NoteL(R_FPGS_CODE_SHORT, ETrue);
		return EFalse;
		}
	if (!AskCodeL(R_FPGS_CODE_AGAIN, second))
		return EFalse;
	if (first != second)
		{
		NoteL(R_FPGS_CODE_MISMATCH, ETrue);
		return EFalse;
		}
	aHash = TFpSettings::Hash(first);
	return ETrue;
	}

// the current code, when there is one; ETrue when right (or when no code was ever set)
static TBool CheckCurrentCodeL(const TFpSettings& aSettings)
	{
	if (!aSettings.iCodeHash)
		return ETrue;
	TBuf<8> code;
	if (!AskCodeL(R_FPGS_CODE_CURRENT, code))
		return EFalse;
	if (TFpSettings::Hash(code) != aSettings.iCodeHash)
		{
		NoteL(R_FPGS_CODE_WRONG, ETrue);
		return EFalse;
		}
	return ETrue;
	}

static const TInt KAutoLockSeconds[] = { 0, 30, 60, 120, 300 };
static const TInt KAutoLockChoices = sizeof(KAutoLockSeconds) / sizeof(KAutoLockSeconds[0]);

class CFpGsAutoLockRow : public CFpGsRow
	{
public:
	static CFpGsAutoLockRow* NewL(TAny* /*aInitParams*/)
		{
		CFpGsAutoLockRow* self = new (ELeave) CFpGsAutoLockRow;
		CleanupStack::PushL(self);
		self->ConstructL();
		CleanupStack::Pop(self);
		return self;
		}
private:
	CFpGsAutoLockRow() : CFpGsRow(KFpGsAutoLockUid, R_FPGS_AUTOLOCK_CAPTION, TUid::Uid(KFpGsSecurityUid)) {}
	void ValueL(TDes& aValue)
		{
		const TInt seconds = LoadSettings().iAutoLock;
		HBufC* text = seconds <= 0 ? StringLoader::LoadL(R_FPGS_OFF)
			: seconds < 60 ? StringLoader::LoadL(R_FPGS_SECONDS, seconds)
			: StringLoader::LoadL(R_FPGS_MINUTES, seconds / 60);
		aValue.Copy(*text);
		delete text;
		}
	void EditL()
		{
		TFpSettings s = LoadSettings();
		TInt index = 0;
		for (TInt i = 0; i < KAutoLockChoices; ++i)
			if (KAutoLockSeconds[i] == s.iAutoLock)
				index = i;
		if (!ChooseL(R_FPGS_AUTOLOCK_QUERY, index))
			return;
		s.iAutoLock = KAutoLockSeconds[index];
		SaveSettingsL(s);
		}
	};

class CFpGsLockCodeRow : public CFpGsRow
	{
public:
	static CFpGsLockCodeRow* NewL(TAny* /*aInitParams*/)
		{
		CFpGsLockCodeRow* self = new (ELeave) CFpGsLockCodeRow;
		CleanupStack::PushL(self);
		self->ConstructL();
		CleanupStack::Pop(self);
		return self;
		}
private:
	CFpGsLockCodeRow() : CFpGsRow(KFpGsLockCodeUid, R_FPGS_LOCKCODE_CAPTION, TUid::Uid(KFpGsSecurityUid)) {}
	void ValueL(TDes& aValue)
		{
		HBufC* text = StringLoader::LoadL(LoadSettings().iLockCode ? R_FPGS_ON : R_FPGS_OFF);
		aValue.Copy(*text);
		delete text;
		}
	void EditL()
		{
		TFpSettings s = LoadSettings();
		TInt index = s.iLockCode ? 1 : 0;
		if (!ChooseL(R_FPGS_ONOFF_QUERY, index) || (index == 1) == s.iLockCode)
			return;
		if (index == 1)
			{
			// turned on: a new code, twice
			TUint32 hash = 0;
			if (!AskNewCodeL(hash))
				return;
			s.iCodeHash = hash;
			s.iLockCode = ETrue;
			}
		else
			{
			// turned off: the current code first
			if (!CheckCurrentCodeL(s))
				return;
			s.iLockCode = EFalse;
			}
		SaveSettingsL(s);
		}
	};

class CFpGsChangeCodeRow : public CFpGsRow
	{
public:
	static CFpGsChangeCodeRow* NewL(TAny* /*aInitParams*/)
		{
		CFpGsChangeCodeRow* self = new (ELeave) CFpGsChangeCodeRow;
		CleanupStack::PushL(self);
		self->ConstructL();
		CleanupStack::Pop(self);
		return self;
		}
private:
	CFpGsChangeCodeRow() : CFpGsRow(KFpGsChangeCodeUid, R_FPGS_CHANGECODE_CAPTION, TUid::Uid(KFpGsSecurityUid)) {}
	void ValueL(TDes& aValue) { aValue.Zero(); }
	void EditL()
		{
		TFpSettings s = LoadSettings();
		if (!CheckCurrentCodeL(s))
			return;
		TUint32 hash = 0;
		if (!AskNewCodeL(hash))
			return;
		s.iCodeHash = hash;
		SaveSettingsL(s);
		NoteL(R_FPGS_CODE_CHANGED, EFalse);
		}
	};

// --- Display: the dark look
// the skin settings (KCRUidPersonalisation, AknSkinsInternalCRKeys.h): the active skin, which the skin server reads at
// start-up; it does not write it itself when a client changes the skin (CAknsSrvSession::SetAllItemDefSets), so we do
const TUid KFpCRUidPersonalisation = { 0x101F876F };
const TUint32 KFpPslnActiveSkinUid = 0x00000002;
const TUint32 KFpPslnActiveSkinLocation = 0x00000001;
const TInt KRebuildDelayUs = 600000;
const TInt KFpDefaultSkinUid = 0x101f84b9;  // series60skin, our light skin (skin/fpskin.py)

// the skin server merges the skin and every application draws again (WriteDeviceData for the repository: GS has it)
static void ApplySkinL(TBool aDark)
	{
	TAknsPkgID pid;
	pid.Set(TUid::Uid(aDark ? KFpDarkSkinUid : KFpDefaultSkinUid));
	RAknsSrvSession skins;
	User::LeaveIfError(skins.Connect());
	const TInt err = skins.SetAllDefinitionSets(pid);
	skins.Close();
	RDebug::Printf("fpgsplugin: skin %08x set (%d)", pid.iNumber, err);
	User::LeaveIfError(err);
	TAknsPkgIDBuf buf;
	pid.CopyToDes(buf);
	CRepository* repository = CRepository::NewLC(KFpCRUidPersonalisation);
	const TInt e1 = repository->Set(KFpPslnActiveSkinUid, buf);
	const TInt e2 = repository->Set(KFpPslnActiveSkinLocation, 0);
	RDebug::Printf("fpgsplugin: active skin kept (%d %d)", e1, e2);
	CleanupStack::PopAndDestroy(repository);
	// the fading behind menus and queries, darker in the dark look (the home screen sets it at start too)
	CCoeEnv::Static()->WsSession().SetDefaultFadingParameters(aDark ? 0 : 128, aDark ? 140 : 255);
	}

class CFpGsDarkRow : public CFpGsRow
	{
public:
	static CFpGsDarkRow* NewL(TAny* /*aInitParams*/)
		{
		CFpGsDarkRow* self = new (ELeave) CFpGsDarkRow;
		CleanupStack::PushL(self);
		self->ConstructL();
		CleanupStack::Pop(self);
		return self;
		}
private:
	CFpGsDarkRow() : CFpGsRow(KFpGsDarkUid, R_FPGS_DARK_CAPTION, TUid::Uid(KFpGsDisplayUid)) {}
	void ValueL(TDes& aValue)
		{
		HBufC* text = StringLoader::LoadL(LoadSettings().iDark ? R_FPGS_ON : R_FPGS_OFF);
		aValue.Copy(*text);
		delete text;
		}
	void EditL()
		{
		TFpSettings s = LoadSettings();
		TInt index = s.iDark ? 1 : 0;
		if (!ChooseL(R_FPGS_DARK_QUERY, index))
			return;
		if ((index == 1) == !!s.iDark)
			return;
		s.iDark = index == 1;
		SaveSettingsL(s);
		ApplySkinL(s.iDark);
		// the folder made again once the applications have the new skin (the skin server tells them in turn)
		if (!iRebuild)
			iRebuild = CPeriodic::NewL(CActive::EPriorityStandard);
		iRebuild->Cancel();
		iRebuild->Start(KRebuildDelayUs, KRebuildDelayUs, TCallBack(Rebuild, this));
		}
	static TInt Rebuild(TAny* aSelf)
		{
		CFpGsDarkRow* self = static_cast<CFpGsDarkRow*>(aSelf);
		self->iRebuild->Cancel();
		CFpGsFolder* folder = static_cast<CFpGsFolder*>(self->AppUi()->View(TUid::Uid(KFpGsDisplayUid)));
		if (folder)
			TRAP_IGNORE(folder->RebuildL());
		return EFalse;
		}
public:
	~CFpGsDarkRow() { delete iRebuild; }
private:
	CPeriodic* iRebuild;
	};

static const TInt KBrightnessLevels[] = { 20, 40, 60, 80, 100 };
static const TInt KBrightnessChoices = sizeof(KBrightnessLevels) / sizeof(KBrightnessLevels[0]);

class CFpGsBrightnessRow : public CFpGsRow
	{
public:
	static CFpGsBrightnessRow* NewL(TAny* /*aInitParams*/)
		{
		CFpGsBrightnessRow* self = new (ELeave) CFpGsBrightnessRow;
		CleanupStack::PushL(self);
		self->ConstructL();
		CleanupStack::Pop(self);
		return self;
		}
private:
	CFpGsBrightnessRow() : CFpGsRow(KFpGsBrightnessUid, R_FPGS_BRIGHTNESS_CAPTION, TUid::Uid(KFpGsDisplayUid)) {}
	void ValueL(TDes& aValue)
		{
		const TInt percent = LoadSettings().iBrightness;
		HBufC* text = percent > 0 ? StringLoader::LoadL(R_FPGS_PERCENT, percent)
			: StringLoader::LoadL(R_FPGS_BRIGHTNESS_DEFAULT);
		aValue.Copy(*text);
		delete text;
		}
	void EditL()
		{
		TFpSettings s = LoadSettings();
		TInt index = KBrightnessChoices - 1;
		for (TInt i = 0; i < KBrightnessChoices; ++i)
			if (KBrightnessLevels[i] == s.iBrightness)
				index = i;
		if (!ChooseL(R_FPGS_BRIGHTNESS_QUERY, index))
			return;
		s.iBrightness = KBrightnessLevels[index];
		SaveSettingsL(s);
		// at once (the home screen sets it too, at its next look at the file)
		const TInt err = UserSvr::HalFunction(EHalGroupDisplay, KFpDisplayHalBrightness, (TAny*)s.iBrightness, NULL);
		RDebug::Printf("fpgsplugin: brightness %d%% (%d)", s.iBrightness, err);
		}
	};

const TImplementationProxy KFpGsImplementations[] =
	{
	IMPLEMENTATION_PROXY_ENTRY(KFpGsDateTimeUid, CFpGsFolder::NewDateTimeL),
	IMPLEMENTATION_PROXY_ENTRY(KFpGsTimeUid, CFpGsTimeRow::NewL),
	IMPLEMENTATION_PROXY_ENTRY(KFpGsDateUid, CFpGsDateRow::NewL),
	IMPLEMENTATION_PROXY_ENTRY(KFpGsTimeFormatUid, CFpGsTimeFormatRow::NewL),
	IMPLEMENTATION_PROXY_ENTRY(KFpGsSecurityUid, CFpGsFolder::NewSecurityL),
	IMPLEMENTATION_PROXY_ENTRY(KFpGsAutoLockUid, CFpGsAutoLockRow::NewL),
	IMPLEMENTATION_PROXY_ENTRY(KFpGsLockCodeUid, CFpGsLockCodeRow::NewL),
	IMPLEMENTATION_PROXY_ENTRY(KFpGsChangeCodeUid, CFpGsChangeCodeRow::NewL),
	IMPLEMENTATION_PROXY_ENTRY(KFpGsDisplayUid, CFpGsFolder::NewDisplayL),
	IMPLEMENTATION_PROXY_ENTRY(KFpGsDarkUid, CFpGsDarkRow::NewL),
	IMPLEMENTATION_PROXY_ENTRY(KFpGsBrightnessUid, CFpGsBrightnessRow::NewL)
	};

EXPORT_C const TImplementationProxy* ImplementationGroupProxy(TInt& aTableCount)
	{
	aTableCount = sizeof(KFpGsImplementations) / sizeof(TImplementationProxy);
	return KFpGsImplementations;
	}
