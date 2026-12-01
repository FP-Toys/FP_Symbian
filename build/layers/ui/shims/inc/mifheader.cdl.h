// mifheader.cdl.h -- FP_Symbian ui layer: the CDL compiler's client API for
// uiresources_plat/mif_header_cdl_api/inc/MifHeader.cdl, written by hand (the CDL compiler is not in the open
// release) in the form of the generated layoutpack.cdl.h (layouts/aknlayout2/generated_inc). EPL-1.0.

#ifndef MIFHEADER_CDL
#define MIFHEADER_CDL

#include <CdlEngine.h>
#include <mifheader.cdl.common.h>

namespace MifHeader
{

class CInstance;

// Standard interface functions
inline void LoadCustomisationL(const TCdlRef& aRef)                          { CdlEngine::LoadCustomisationL(aRef); }
inline void LoadCustomisationL(const TDesC& aLibName, TInt aInstId)          { TCdlRef ref = { aInstId, { KCdlInterfaceUidValue }, &aLibName }; LoadCustomisationL(ref); }
inline void RequireCustomisationL()                                          { CdlEngine::RequireCustomisationL(&KCdlInterface); }
inline TBool IsCustomisationStarted()                                        { return CdlEngine::IsCustomisationStarted(&KCdlInterface); }
inline const CInstance& CustomisationInstance()                              { return (const CInstance&)(CdlEngine::CustomisationInstance(KCdlInterfaceUid)); }
inline void SetCustomisationChangeObserverL(MCdlChangeObserver* aObserver)   { CdlEngine::SetCustomisationChangeObserverL(aObserver, KCdlInterfaceUid); }

inline const TCdlRef& LastAccessedRef()                                      { return CdlEngine::LastAccessedRef(KCdlInterfaceUid); }
inline void FileNameRelativeToLastAccessedInstance(TFileName& aFileName)     { CdlEngine::FileNameRelativeToLastAccessedInstance(KCdlInterfaceUid, aFileName); }

// CDL API functions, as defined in MifHeader.cdl
inline TCdlArray<TMifBitmapOffsetElement> const& indicies()		{ return *(TCdlArray<TMifBitmapOffsetElement> const*)(CdlEngine::GetData(KCdlInterfaceUid, EApiId_indicies)); }


class CInstance : public CCdlInstance
	{
public:
	enum { ETypeId = KCdlInterfaceUidValue };

	inline static const CInstance& CustomisationInstance()                                                    { return (const CInstance&)(CdlEngine::CustomisationInstance(KCdlInterfaceUid)); }
	inline static CInstance* NewL(const TCdlRef& aRef, const CCdlInstance* aSubLayer = NULL)                  { return (CInstance*) CCdlInstance::NewL(aRef, &KCdlInterface, aSubLayer); }
	inline static CInstance* NewLC(const TCdlRef& aRef, const CCdlInstance* aSubLayer = NULL)                 { return (CInstance*) CCdlInstance::NewLC(aRef, &KCdlInterface, aSubLayer); }
	inline static CInstance* NewL(const TDesC& aLibName, TInt aImplId, const CCdlInstance* aSubLayer = NULL)  { TCdlRef ref = { aImplId, { KCdlInterfaceUidValue }, &aLibName }; return NewL(ref, aSubLayer); }
	inline static CInstance* NewLC(const TDesC& aLibName, TInt aImplId, const CCdlInstance* aSubLayer = NULL) { TCdlRef ref = { aImplId, { KCdlInterfaceUidValue }, &aLibName }; return NewLC(ref, aSubLayer); }

	inline const CInstance* SubLayer()                                                                        { return static_cast<const CInstance*>(CCdlInstance::SubLayer()); }

// CDL API functions, as defined in MifHeader.cdl
	inline TCdlArray<TMifBitmapOffsetElement> const& indicies() const		{ return *(TCdlArray<TMifBitmapOffsetElement> const*)(GetData(EApiId_indicies)); }

private:
	CInstance();
	};

} // end of namespace MifHeader
#endif // MIFHEADER_CDL
