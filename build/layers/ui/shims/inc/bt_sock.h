// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// bt_sock.h -- a stand-in for os.bt's header (the Bluetooth stack is not in this build), with what P.I.P.S.'
// backend (usocket.cpp: sockaddr_bt <-> TBTSockAddr) uses of it, inline, so that backend imports nothing from
// bluetooth.dll. The layout follows the release's TBTSockAddr (a TSockAddr whose user data holds the device address
// and the security settings), but only usocket.cpp reads it back, through TSockAddr's user data. No Bluetooth socket
// can be opened in this build (no BT protocol module), so these paths only run on a bad sockaddr (2026-12-02).
#ifndef FPSYM_BT_SOCK_H
#define FPSYM_BT_SOCK_H

#include <es_sock.h>

const TUint KBTAddrFamily = 0x101;

class TBTDevAddr
	{
public:
	TBTDevAddr() { Mem::FillZ(iAddr, sizeof(iAddr)); }
	TUint8& operator[](TInt aIndex) { return iAddr[aIndex]; }
	const TUint8& operator[](TInt aIndex) const { return iAddr[aIndex]; }
private:
	TUint8 iAddr[6];
	};

class TBTServiceSecurity
	{
public:
	TBTServiceSecurity() : iUid(TUid::Null()), iFlags(0) {}
	void SetUid(TUid aUid) { iUid = aUid; }
	void SetAuthentication(TBool aOn) { Set(0x01, aOn); }
	void SetEncryption(TBool aOn) { Set(0x02, aOn); }
	void SetAuthorisation(TBool aOn) { Set(0x04, aOn); }
	void SetDenied(TBool aOn) { Set(0x08, aOn); }
private:
	void Set(TUint aBit, TBool aOn) { iFlags = aOn ? (iFlags | aBit) : (iFlags & ~aBit); }
	TUid iUid;
	TUint iFlags;
	};

class TBTSockAddr : public TSockAddr
	{
public:
	TBTSockAddr() { SetFamily(KBTAddrFamily); SetUserLen(sizeof(TBTDevAddr) + sizeof(TBTServiceSecurity)); }
	void SetBTAddr(const TBTDevAddr& aAddr) { Mem::Copy(UserPtr(), &aAddr, sizeof(TBTDevAddr)); }
	void SetSecurity(const TBTServiceSecurity& aSec)
		{ Mem::Copy(UserPtr() + sizeof(TBTDevAddr), &aSec, sizeof(TBTServiceSecurity)); }
	};

#endif
