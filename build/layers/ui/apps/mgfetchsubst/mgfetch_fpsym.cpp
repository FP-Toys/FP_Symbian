// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// mgfetch_fpsym.cpp -- a stand-in MGFetch.dll: a file chosen with the common file dialog.
//
// Why (2026-12-08, the user: "why does it not give an attachment? it should"): S60's Media Gallery fetch (MGFetch,
// metadatasrv) lists the phone's media through the Media Gallery and its content listing engine, which this build has
// not. Calendar adds an attachment with MGFetch::RunL (calenattachmentutils.cpp). Here the user picks the memory and
// then the file, any type, with the common file dialog (commondialogs, as File manager's "Copy to"); one file, also
// when several may be chosen. The caller's verifier is asked, as MGFetch did. The selection soft key, the heading and
// the MIME types are not used; the canceler is never given (no fetch runs in the background).
#include <e32base.h>
#include <badesca.h>
#include <MGFetch.h>
#include <MMGFetchVerifier.h>
#include <AknCommonDialogsDynMem.h>

static TBool FetchL(CDesCArray& aSelectedFiles, MMGFetchVerifier* aVerifier)
	{
	TFileName name;
	const TInt medias = AknCommonDialogsDynMem::EMemoryTypePhone |
		AknCommonDialogsDynMem::EMemoryTypeInternalMassStorage | AknCommonDialogsDynMem::EMemoryTypeMMCExternal;
	if (!AknCommonDialogsDynMem::RunSelectDlgLD(medias, name, 0))
		{
		return EFalse;
		}
	CDesCArrayFlat* one = new (ELeave) CDesCArrayFlat(1);
	CleanupStack::PushL(one);
	one->AppendL(name);
	const TBool ok = !aVerifier || aVerifier->VerifySelectionL(one);
	CleanupStack::PopAndDestroy(one);
	if (ok)
		{
		aSelectedFiles.AppendL(name);
		}
	return ok;
	}

EXPORT_C TBool MGFetch::RunL(CDesCArray& aSelectedFiles, TMediaFileType /*aMediaType*/, TBool /*aMultiSelect*/,
	MMGFetchVerifier* aVerifier)
	{
	return FetchL(aSelectedFiles, aVerifier);
	}

EXPORT_C TBool MGFetch::RunL(CDesCArray& aSelectedFiles, TMediaFileType /*aMediaType*/, TBool /*aMultiSelect*/,
	const TDesC& /*aSelectionSoftkey*/, const TDesC& /*aHeading*/, MMGFetchVerifier* aVerifier)
	{
	return FetchL(aSelectedFiles, aVerifier);
	}

EXPORT_C TBool MGFetch::RunL(CDesCArray& aSelectedFiles, TMediaFileType /*aMediaType*/, TBool /*aMultiSelect*/,
	const TDesC& /*aSelectionSoftkey*/, const TDesC& /*aHeading*/, MDesCArray* /*aMimeTypes*/,
	MMGFetchVerifier* aVerifier)
	{
	return FetchL(aSelectedFiles, aVerifier);
	}

EXPORT_C TBool MGFetch::RunL(CDesCArray& aSelectedFiles, TMediaFileType /*aMediaType*/, TBool /*aMultiSelect*/,
	const TDesC& /*aSelectionSoftkey*/, const TDesC& /*aHeading*/, MDesCArray* /*aMimeTypes*/,
	MMGFetchCanceler*& aCanceler, MMGFetchVerifier* aVerifier)
	{
	aCanceler = NULL;
	return FetchL(aSelectedFiles, aVerifier);
	}
