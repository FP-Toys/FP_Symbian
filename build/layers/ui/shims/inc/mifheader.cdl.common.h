// mifheader.cdl.common.h -- FP_Symbian ui layer: the CDL compiler's output for
// uiresources_plat/mif_header_cdl_api/inc/MifHeader.cdl (Name MifHeader, Version 1.0, UID 0x102827ce,
// one API: TCdlArray<TMifBitmapOffsetElement> indicies), written by hand in the form of the generated
// layoutpack.cdl.common.h (layouts/aknlayout2/generated_inc). EPL-1.0.

#ifndef MIFHEADER_CDL_COMMON_H
#define MIFHEADER_CDL_COMMON_H

namespace MifHeader
{
#include "mifheader.cdl.common.hrh"

// MifHeader.cdl, %% C++ section (from AknIconLoader.h):
// In MIF file version 2+, bitmap icons are identified in the bitmap offset array
// with iOffset being <=0. In that case, -iOffset means the corresponding MBM ID,
// which can be used for CFbsBitmap::Load.
struct TMifBitmapOffsetElement
    {
    TInt32 iOffset; // pointer to icon. icon = header + data.
    TInt32 iLength; // combined length of TMifIconHeader and its data.
    };

// These constants are defined by the CDL interface: MifHeader
_LIT(KCdlName, "MifHeader");
const TInt KCdlInterfaceUidValue = _CDL_MifHeader_KCdlInterfaceUidValue;
const TUid KCdlInterfaceUid = { KCdlInterfaceUidValue };
const TInt KCdlInterfaceMajorVersion = 1;
const TInt KCdlInterfaceMinorVersion = 0;
const TUint KCdlInterfaceFlags = 0;

// These are the API ids used in this interface.
enum TApiId
	{
	EApiId_indicies,
	E_TApiId_TableSize
	};

// This is the CDL interface definition for this interface
const SCdlInterface KCdlInterface =
	{
	KCdlCompilerMajorVersion,
	KCdlCompilerMinorVersion,
	LIT_AS_DESC_PTR(KCdlName),
	{ KCdlInterfaceUidValue },
	KCdlInterfaceMajorVersion,
	KCdlInterfaceMinorVersion,
	KCdlInterfaceFlags,
	E_TApiId_TableSize
	};

// These typedefs define the types for function APIs
// TCdlArray<TMifBitmapOffsetElement> indicies 	does not need a typedef

} // end of namespace MifHeader

#endif // MIFHEADER_CDL_COMMON_H
