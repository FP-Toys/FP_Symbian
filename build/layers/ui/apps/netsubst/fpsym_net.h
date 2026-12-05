// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpsym_net.h -- the parts of the 2010 networking headers (esock's ES_SOCK.H and ConnPref.h, commdb's COMMDB.H,
// CommDbConnPref.h and CDBCOLS.H) that our stand-in esock.dll and commdb.dll implement: the same class names,
// function signatures (so the same exported names) and, where a program's own object is written, the same layout.
// Why a copy of these declarations and not the headers: those include the comms framework's (comms-infras,
// CommsDat, DBMS), which this build has not; a program built against them only needs the exported names and layouts.
#ifndef FPSYM_NET_H
#define FPSYM_NET_H
#include <e32base.h>

// esock exports TConnPref's functions; commdb has its own (local) copy of them (FPSYM_TCONNPREF_LOCAL)
#ifdef FPSYM_TCONNPREF_LOCAL
#define FPSYM_CONNPREF_API
#else
#define FPSYM_CONNPREF_API IMPORT_C
#endif

const TInt KMaxConnPrefSize = 0x40;

struct SConnPref
	{
	TInt16 iExtensionId;
	TInt16 iSpare;
	};

class TConnPref : public TBuf8<KMaxConnPrefSize>
	{
public:
	enum
		{
		EConnPrefUnknown = 0x00,
		EConnPrefCommDb = 0x01
		};
	FPSYM_CONNPREF_API TConnPref();
	FPSYM_CONNPREF_API TConnPref(TInt aExtensionId);
	FPSYM_CONNPREF_API TInt ExtensionId() const;
	FPSYM_CONNPREF_API TInt GetUserLen();
protected:
	FPSYM_CONNPREF_API void SetExtensionId(TInt aExtensionId);
	FPSYM_CONNPREF_API void SetUserLen(TInt aLen);
	inline TUint8* UserPtr() const { return (TUint8*)(iBuf + Align4(sizeof(SConnPref))); }
private:
	inline SConnPref* BasePtr() const { return (SConnPref*)iBuf; }
	};

// esock: a socket address, as ES_SOCK.H has it (estlib makes one in every process that uses it, in
// CProcessSystemInterface: fbserv with FreeType, 2026-12-03)
struct SSockAddr
	{
	TUint iFamily;
	TUint iPort;
	};

const TUint KMaxSockAddrSize = 0x20;
const TUint KAFUnspec = 0;

class TSockAddr : public TBuf8<KMaxSockAddrSize>
	{
public:
	IMPORT_C TSockAddr();
	IMPORT_C TSockAddr(TUint aFamily);
	IMPORT_C TUint Family() const;
	IMPORT_C void SetFamily(TUint aFamily);
	IMPORT_C TUint Port() const;
	IMPORT_C void SetPort(TUint aPort);
	IMPORT_C TBool CmpPort(const TSockAddr& anAddr) const;
	IMPORT_C TInt GetUserLen();
protected:
	IMPORT_C void SetUserLen(TInt aLen);
	inline TUint8* UserPtr() const { return (TUint8*)(iBuf + Align4(sizeof(SSockAddr))); }
private:
	inline SSockAddr* BasePtr() const { return (SSockAddr*)iBuf; }
	};

// esock: the socket server session and a connection on it
class TSessionPref;
class RSocketServ : public RSessionBase
	{
public:
	IMPORT_C RSocketServ();
	IMPORT_C TInt Connect(TUint aMessageSlots);
	IMPORT_C TInt Connect(const TSessionPref& aPref, TUint aMessageSlots);
	};

class RConnection : public RSubSessionBase
	{
public:
	enum TConnAttachType
		{
		EAttachTypeMonitor,
		EAttachTypeNormal
		};
	enum TConnStopType
		{
		EStopNormal,
		EStopAuthoritative
		};
	IMPORT_C RConnection();
	IMPORT_C virtual ~RConnection();
	IMPORT_C TInt Open(RSocketServ& aSocketServer, TUint aConnectionType);
	IMPORT_C void Close();
	IMPORT_C void Start(TRequestStatus& aStatus);
	IMPORT_C void Start(TConnPref& aPref, TRequestStatus& aStatus);
	IMPORT_C TInt Start();
	IMPORT_C TInt Start(TConnPref& aPref);
	IMPORT_C TInt Stop();
	IMPORT_C TInt Stop(TConnStopType aStopType);
	IMPORT_C TInt Attach(const TDesC8& aConnectionInfo, TConnAttachType aAttachType);
	IMPORT_C TInt EnumerateConnections(TUint& aCount);
	IMPORT_C TInt GetConnectionInfo(TUint aIndex, TDes8& aConnectionInfo);
	};

// commdb (CDBCOLS.H's enums: their names make the exported names)
enum TCommDbConnectionDirection
	{
	ECommDbConnectionDirectionUnknown,
	ECommDbConnectionDirectionOutgoing,
	ECommDbConnectionDirectionIncoming
	};

enum TCommDbDialogPref
	{
	ECommDbDialogPrefUnknown,
	ECommDbDialogPrefPrompt,
	ECommDbDialogPrefWarn,
	ECommDbDialogPrefDoNotPrompt,
	ECommDbDialogPrefPromptIfWrongMode
	};

enum TCommDbOpeningMethod
	{
	ECommDbCreated = 0,
	ECommDbCopiedDefault,
	ECommDbOpened
	};

enum TCommDbDatabaseType
	{
	EDatabaseTypeUnspecified = 0,
	EDatabaseTypeIAP,
	EDatabaseTypeISP
	};

class TCommDbConnPref : public TConnPref
	{
public:
	IMPORT_C TCommDbConnPref();
	IMPORT_C static TVersion Version();
	IMPORT_C void SetIapId(TUint32 aIapId);
	IMPORT_C TUint32 IapId() const;
	IMPORT_C void SetNetId(TUint32 aNetId);
	IMPORT_C TUint32 NetId() const;
	IMPORT_C void SetDialogPreference(TCommDbDialogPref aDialogPref);
	IMPORT_C TCommDbDialogPref DialogPreference() const;
	IMPORT_C void SetDirection(TCommDbConnectionDirection aDirection);
	IMPORT_C TCommDbConnectionDirection Direction() const;
	IMPORT_C void SetBearerSet(TUint32 aBearerSet);
	IMPORT_C TUint32 BearerSet() const;
	IMPORT_C virtual TInt Compare(const TCommDbConnPref& aPref) const;
public:
	struct SCommDbConnPref
		{
		TUint32 iIapId;
		TUint32 iNetId;
		TCommDbDialogPref iDialogPref;
		TCommDbConnectionDirection iDirection;
		TUint32 iBearerSet;
		};
	inline SCommDbConnPref* PrefPtr() const { return reinterpret_cast<SCommDbConnPref*>(UserPtr()); }
	};

class CCommsDatabase : public CBase
	{
public:
	IMPORT_C static CCommsDatabase* NewL();
	IMPORT_C static CCommsDatabase* NewL(TBool aUseDefaultDb);
	IMPORT_C static CCommsDatabase* NewL(TCommDbOpeningMethod& aOpeningMethod);
	IMPORT_C static CCommsDatabase* NewL(TCommDbDatabaseType aDbType);
	IMPORT_C static CCommsDatabase* NewL(TCommDbDatabaseType aDbType, TCommDbOpeningMethod& aOpeningMethod);
	};

#endif
