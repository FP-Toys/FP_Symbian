// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE. TConnPref's functions
// are the 2010 esock's (datacommsserver/esockserver/csock/ConnPref.cpp, Symbian Foundation, EPL-1.0), as they are,
// and so are TSockAddr's (csock/CS_NET.CPP, Nokia, EPL-1.0), added 2026-12-03: estlib builds a TSockAddr in every
// process that uses it, and fbserv with the FreeType rasterizer ended in EUSRNIMP at boot on its constructor.
// esock_fpsym.cpp -- a stand-in esock.dll for old .sis apps: a phone with no network to connect to.
//
// Why (2026-11-30, docs/work-plan.md task 14): this build has no comms framework (no socket server, C32, CommsDat).
// Quickoffice's registration (CES_HTTP.dll) makes a connection preference, then a session to the socket server and a
// connection on it; with a stub DLL it was killed at the first call. Here, as on a phone with no network to connect
// to: the session connects (to fpnonet.exe, our socket server stand-in, started the first time), the connection
// opens, and starting it fails (KErrCouldNotConnect), so the program says it cannot connect and goes on. A first
// version failed the session instead; Quickoffice does that outside its error handling and gave up silently
// (fpnonet.cpp). The connection preference base class works as it does in esock.
// The rest of the 2010 library's exports (ESOCKU.DEF beside this file) are left to the emitter's
// unimplemented-export stubs: they panic if called.
#include <e32base.h>
#include <e32debug.h>
#include "fpsym_net.h"

// TSockAddr: as esock's (CS_NET.CPP)
EXPORT_C TSockAddr::TSockAddr()
	: TBuf8<KMaxSockAddrSize>()
	{
	SetLength(KMaxSockAddrSize);
	SetFamily(KAFUnspec);
	}

EXPORT_C TSockAddr::TSockAddr(TUint aFamily)
	: TBuf8<KMaxSockAddrSize>()
	{
	SetLength(KMaxSockAddrSize);
	SetFamily(aFamily);
	}

EXPORT_C TUint TSockAddr::Family() const
	{
	return BasePtr()->iFamily;
	}

EXPORT_C void TSockAddr::SetFamily(TUint aFamily)
	{
	BasePtr()->iFamily = aFamily;
	}

EXPORT_C void TSockAddr::SetPort(TUint aPort)
	{
	BasePtr()->iPort = aPort;
	}

EXPORT_C TUint TSockAddr::Port() const
	{
	return BasePtr()->iPort;
	}

EXPORT_C TBool TSockAddr::CmpPort(const TSockAddr& anAddr) const
	{
	return (BasePtr()->iFamily == anAddr.BasePtr()->iFamily) && (BasePtr()->iPort == anAddr.BasePtr()->iPort);
	}

EXPORT_C void TSockAddr::SetUserLen(TInt aLen)
	{
	SetLength(aLen + Align4(sizeof(SSockAddr)));
	}

EXPORT_C TInt TSockAddr::GetUserLen()
	{
	return Length() - Align4(sizeof(SSockAddr));
	}

// TConnPref: as esock's
EXPORT_C TConnPref::TConnPref()
	: TBuf8<KMaxConnPrefSize>()
	{
	SetLength(KMaxConnPrefSize);
	SetExtensionId(TConnPref::EConnPrefUnknown);
	}

EXPORT_C TConnPref::TConnPref(TInt aExtensionId)
	: TBuf8<KMaxConnPrefSize>()
	{
	SetLength(KMaxConnPrefSize);
	SetExtensionId(aExtensionId);
	}

EXPORT_C void TConnPref::SetExtensionId(TInt aExtensionId)
	{
	BasePtr()->iExtensionId = aExtensionId;
	}

EXPORT_C TInt TConnPref::ExtensionId() const
	{
	return BasePtr()->iExtensionId;
	}

EXPORT_C void TConnPref::SetUserLen(TInt aLen)
	{
	SetLength(aLen + Align4(sizeof(SConnPref)));
	}

EXPORT_C TInt TConnPref::GetUserLen()
	{
	return Length() - Align4(sizeof(SConnPref));
	}

// the socket server session: to fpnonet.exe, started the first time
_LIT(KServerName, "!SocketServer");
_LIT(KServerFile, "fpnonet.exe");

static TInt StartServer()
	{
	RProcess server;
	TInt r = server.Create(KServerFile, KNullDesC);
	if (r != KErrNone)
		return r;
	TRequestStatus status;
	server.Rendezvous(status);
	if (status != KRequestPending)
		server.Kill(KErrNone);
	else
		server.Resume();
	User::WaitForRequest(status);
	r = server.ExitType() == EExitPanic ? KErrGeneral : status.Int();
	server.Close();
	return r == KErrAlreadyExists ? KErrNone : r;
	}

EXPORT_C RSocketServ::RSocketServ()
	{
	}

EXPORT_C TInt RSocketServ::Connect(TUint aMessageSlots)
	{
	const TInt slots = aMessageSlots <= 255 ? TInt(aMessageSlots) : -1;
	TInt r = CreateSession(KServerName, TVersion(2, 0, 0), slots);
	if (r == KErrNotFound || r == KErrServerTerminated)
		{
		r = StartServer();
		if (r == KErrNone)
			r = CreateSession(KServerName, TVersion(2, 0, 0), slots);
		}
	return r;
	}

EXPORT_C TInt RSocketServ::Connect(const TSessionPref& /*aPref*/, TUint aMessageSlots)
	{
	return Connect(aMessageSlots);
	}

// a connection: opens on a session, and cannot be started (there is no network to connect to)
EXPORT_C RConnection::RConnection()
	{
	}

EXPORT_C RConnection::~RConnection()
	{
	}

EXPORT_C TInt RConnection::Open(RSocketServ& aSocketServer, TUint /*aConnectionType*/)
	{
	return aSocketServer.Handle() ? KErrNone : KErrNotReady;
	}

EXPORT_C void RConnection::Close()
	{
	}

EXPORT_C void RConnection::Start(TRequestStatus& aStatus)
	{
	RDebug::Printf("esock (FP_Symbian): no network to connect to");
	TRequestStatus* s = &aStatus;
	User::RequestComplete(s, KErrCouldNotConnect);
	}

EXPORT_C void RConnection::Start(TConnPref& /*aPref*/, TRequestStatus& aStatus)
	{
	Start(aStatus);
	}

EXPORT_C TInt RConnection::Start()
	{
	RDebug::Printf("esock (FP_Symbian): no network to connect to");
	return KErrCouldNotConnect;
	}

EXPORT_C TInt RConnection::Start(TConnPref& /*aPref*/)
	{
	return Start();
	}

EXPORT_C TInt RConnection::Stop()
	{
	return KErrNotReady;
	}

EXPORT_C TInt RConnection::Stop(TConnStopType /*aStopType*/)
	{
	return KErrNotReady;
	}

EXPORT_C TInt RConnection::Attach(const TDesC8& /*aConnectionInfo*/, TConnAttachType /*aAttachType*/)
	{
	return KErrNotReady;
	}

// no connections are up
EXPORT_C TInt RConnection::EnumerateConnections(TUint& aCount)
	{
	aCount = 0;
	return KErrNone;
	}

EXPORT_C TInt RConnection::GetConnectionInfo(TUint /*aIndex*/, TDes8& /*aConnectionInfo*/)
	{
	return KErrNotFound;
	}

// 2026-12-08 (the stub audit: libc's htons and htonl import them): byte order swapping, as the 2010 esock does
class ByteOrder
	{
public:
	IMPORT_C static TUint32 Swap32(TUint32 aVal);
	IMPORT_C static TUint16 Swap16(TUint16 aVal);
	};

EXPORT_C TUint32 ByteOrder::Swap32(TUint32 aVal)
	{
	return (aVal >> 24) | ((aVal >> 8) & 0xFF00) | ((aVal << 8) & 0xFF0000) | (aVal << 24);
	}

EXPORT_C TUint16 ByteOrder::Swap16(TUint16 aVal)
	{
	return (TUint16)((aVal >> 8) | (aVal << 8));
	}
