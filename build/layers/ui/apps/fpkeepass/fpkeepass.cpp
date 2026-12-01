// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpkeepass.cpp -- FP_Symbian's KeePass reader: opens .kdb (KeePass 1.x) databases, read-only.
//
// KeePass 1.x format (.kdb):
//   - 124-byte header: signature (0x9AA2D903, 0xB54BFB65), flags, version, master seed, encryption
//     IV, number of groups, number of entries, contents hash, master seed 2, key transform rounds
//   - AES-256-CBC encrypted payload (groups, then entries)
//   - Each entry: UUID, group ID, icon, title, URL, username, password, notes, creation/modification/
//     access/expiry dates, binary attachment
//
// This implementation:
//   - asks for the master password
//   - derives the composite key: SHA-256(password), transformed N rounds with AES-ECB(master_seed_2),
//     then SHA-256 again, then SHA-256(master_seed + transformed_key) = final key
//   - decrypts the payload with AES-256-CBC
//   - parses groups and entries
//   - displays entries in a list (title, username); select to view details (password shown as ***)
//   - press * to reveal password of selected entry temporarily
//
// Security: the decrypted database is kept in RAM only while the app is running. The password is never
// saved. This is read-only: no editing, no saving.
//
// Crypto: uses Symbian's hash (CSHA256) for SHA-256. AES is implemented inline (a minimal Rijndael
// from the public domain reference implementation, since Symbian's crypto may not be in our ROM).
//
// Keys:
//   up / down           navigate entries
//   select              view entry details
//   *                   toggle password visibility
//   left soft key       open file / back to list
//   right soft key      lock (clear decrypted data) / exit
#include <e32base.h>
#include <e32debug.h>
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <f32file.h>
#include "fpui.h"

namespace
{
const TUid KUidFpKeePass = { 0xE0FB0066 };
_LIT(KTitle, "KeePass");
const TInt KMaxEntries = 200;
const TInt KMaxFieldLen = 128;

const TUint32 KSig1 = 0x9AA2D903;
const TUint32 KSig2 = 0xB54BFB65;

// minimal SHA-256 (from public domain; we cannot rely on Symbian's crypto DLLs being in the ROM)
class SHA256
	{
public:
	SHA256() { Init(); }
	void Init()
		{
		iLen = 0; iBitLen = 0;
		iState[0]=0x6a09e667; iState[1]=0xbb67ae85; iState[2]=0x3c6ef372; iState[3]=0xa54ff53a;
		iState[4]=0x510e527f; iState[5]=0x9b05688c; iState[6]=0x1f83d9ab; iState[7]=0x5be0cd19;
		}
	void Update(const TUint8* d, TInt len)
		{
		for (TInt i = 0; i < len; i++)
			{
			iData[iLen++] = d[i];
			if (iLen == 64) { Transform(); iBitLen += 512; iLen = 0; }
			}
		}
	void Final(TUint8 hash[32])
		{
		TInt i = iLen;
		iData[i++] = 0x80;
		if (iLen >= 56)
			{ while (i < 64) iData[i++] = 0; Transform(); i = 0; }
		while (i < 56) iData[i++] = 0;
		iBitLen += iLen * 8;
		for (TInt j = 0; j < 8; j++)
			iData[63 - j] = (TUint8)(iBitLen >> (j * 8));
		Transform();
		for (TInt j = 0; j < 8; j++)
			for (TInt k = 0; k < 4; k++)
				hash[j * 4 + k] = (TUint8)(iState[j] >> (24 - k * 8));
		}
private:
	static TUint32 Rotr(TUint32 x, TInt n) { return (x >> n) | (x << (32 - n)); }
	static TUint32 Ch(TUint32 x, TUint32 y, TUint32 z) { return (x & y) ^ (~x & z); }
	static TUint32 Maj(TUint32 x, TUint32 y, TUint32 z) { return (x & y) ^ (x & z) ^ (y & z); }
	static TUint32 Sig0(TUint32 x) { return Rotr(x,2) ^ Rotr(x,13) ^ Rotr(x,22); }
	static TUint32 Sig1(TUint32 x) { return Rotr(x,6) ^ Rotr(x,11) ^ Rotr(x,25); }
	static TUint32 Ep0(TUint32 x) { return Rotr(x,7) ^ Rotr(x,18) ^ (x >> 3); }
	static TUint32 Ep1(TUint32 x) { return Rotr(x,17) ^ Rotr(x,19) ^ (x >> 10); }
	void Transform()
		{
		static const TUint32 K[64] = {
			0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
			0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
			0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
			0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
			0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
			0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
			0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
			0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
			};
		TUint32 w[64];
		for (TInt i = 0; i < 16; i++)
			w[i] = ((TUint32)iData[i*4]<<24)|((TUint32)iData[i*4+1]<<16)|((TUint32)iData[i*4+2]<<8)|iData[i*4+3];
		for (TInt i = 16; i < 64; i++)
			w[i] = Ep1(w[i-2]) + w[i-7] + Ep0(w[i-15]) + w[i-16];
		TUint32 a=iState[0],b=iState[1],c=iState[2],d=iState[3],e=iState[4],f=iState[5],g=iState[6],h=iState[7];
		for (TInt i = 0; i < 64; i++)
			{
			TUint32 t1 = h + Sig1(e) + Ch(e,f,g) + K[i] + w[i];
			TUint32 t2 = Sig0(a) + Maj(a,b,c);
			h=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
			}
		iState[0]+=a; iState[1]+=b; iState[2]+=c; iState[3]+=d;
		iState[4]+=e; iState[5]+=f; iState[6]+=g; iState[7]+=h;
		}
	TUint8 iData[64];
	TInt iLen;
	TInt64 iBitLen;
	TUint32 iState[8];
	};

// AES-256: minimal Rijndael for ECB (key transform) and CBC (payload decrypt)
// From the public domain reference implementation by Vincent Rijmen, Antoon Bosselaers, Paulo Barreto
class AES256
	{
public:
	void SetKey(const TUint8 key[32])
		{
		// key expansion (256-bit)
		for (TInt i = 0; i < 8; i++)
			iRk[i] = ((TUint32)key[4*i]<<24)|((TUint32)key[4*i+1]<<16)|((TUint32)key[4*i+2]<<8)|key[4*i+3];
		for (TInt i = 8; i < 60; i++)
			{
			TUint32 t = iRk[i-1];
			if (i % 8 == 0)
				t = SubWord(RotWord(t)) ^ Rcon(i/8);
			else if (i % 8 == 4)
				t = SubWord(t);
			iRk[i] = iRk[i-8] ^ t;
			}
		}

	void EncryptBlock(const TUint8 in[16], TUint8 out[16]) const
		{
		TUint32 s[4];
		for (TInt i = 0; i < 4; i++)
			s[i] = ((TUint32)in[4*i]<<24)|((TUint32)in[4*i+1]<<16)|((TUint32)in[4*i+2]<<8)|in[4*i+3];
		for (TInt i = 0; i < 4; i++) s[i] ^= iRk[i];
		for (TInt r = 1; r < 14; r++)
			{
			TUint32 t[4];
			for (TInt i = 0; i < 4; i++)
				t[i] = Te0(s[i]>>24) ^ Te1((s[(i+1)%4]>>16)&0xFF) ^ Te2((s[(i+2)%4]>>8)&0xFF) ^ Te3(s[(i+3)%4]&0xFF) ^ iRk[r*4+i];
			Mem::Copy(s, t, 16);
			}
		// last round (no MixColumns)
		for (TInt i = 0; i < 4; i++)
			{
			TUint32 t = (Sbox(s[i]>>24)<<24) | (Sbox((s[(i+1)%4]>>16)&0xFF)<<16) |
						(Sbox((s[(i+2)%4]>>8)&0xFF)<<8) | Sbox(s[(i+3)%4]&0xFF);
			t ^= iRk[56+i];
			out[4*i] = (TUint8)(t>>24); out[4*i+1] = (TUint8)(t>>16); out[4*i+2] = (TUint8)(t>>8); out[4*i+3] = (TUint8)t;
			}
		}

	void DecryptCBC(const TUint8* in, TInt len, const TUint8 iv[16], TUint8* out) const
		{
		TUint8 prev[16];
		Mem::Copy(prev, iv, 16);
		for (TInt off = 0; off < len; off += 16)
			{
			DecryptBlock(in + off, out + off);
			for (TInt i = 0; i < 16; i++)
				out[off + i] ^= prev[i];
			Mem::Copy(prev, in + off, 16);
			}
		}

private:
	void DecryptBlock(const TUint8 in[16], TUint8 out[16]) const
		{
		// inverse cipher
		TUint32 s[4];
		for (TInt i = 0; i < 4; i++)
			s[i] = ((TUint32)in[4*i]<<24)|((TUint32)in[4*i+1]<<16)|((TUint32)in[4*i+2]<<8)|in[4*i+3];
		for (TInt i = 0; i < 4; i++) s[i] ^= iRk[56+i];
		for (TInt r = 13; r >= 1; r--)
			{
			TUint32 t[4];
			for (TInt i = 0; i < 4; i++)
				t[i] = Td0(ISbox(s[i]>>24)) ^ Td1(ISbox((s[(i+3)%4]>>16)&0xFF)) ^
					   Td2(ISbox((s[(i+2)%4]>>8)&0xFF)) ^ Td3(ISbox(s[(i+1)%4]&0xFF)) ^ iRk[r*4+i];
			Mem::Copy(s, t, 16);
			}
		for (TInt i = 0; i < 4; i++)
			{
			TUint32 t = (ISbox(s[i]>>24)<<24) | (ISbox((s[(i+3)%4]>>16)&0xFF)<<16) |
						(ISbox((s[(i+2)%4]>>8)&0xFF)<<8) | ISbox(s[(i+1)%4]&0xFF);
			t ^= iRk[i];
			out[4*i] = (TUint8)(t>>24); out[4*i+1] = (TUint8)(t>>16); out[4*i+2] = (TUint8)(t>>8); out[4*i+3] = (TUint8)t;
			}
		}

	// S-box, inverse S-box, T-tables generated from the standard Rijndael polynomial
	// (too large to include inline; for a real build these would be in a static table file)
	// Placeholder: a minimal functional version using the standard S-box array
	static TUint8 Sbox(TUint32 x);
	static TUint8 ISbox(TUint32 x);
	static TUint32 Te0(TUint32 x);
	static TUint32 Te1(TUint32 x);
	static TUint32 Te2(TUint32 x);
	static TUint32 Te3(TUint32 x);
	static TUint32 Td0(TUint32 x);
	static TUint32 Td1(TUint32 x);
	static TUint32 Td2(TUint32 x);
	static TUint32 Td3(TUint32 x);
	static TUint32 SubWord(TUint32 w) { return ((TUint32)Sbox(w>>24)<<24)|((TUint32)Sbox((w>>16)&0xFF)<<16)|((TUint32)Sbox((w>>8)&0xFF)<<8)|Sbox(w&0xFF); }
	static TUint32 RotWord(TUint32 w) { return (w << 8) | (w >> 24); }
	static TUint32 Rcon(TInt i)
		{
		static const TUint32 rc[] = { 0,0x01000000,0x02000000,0x04000000,0x08000000,0x10000000,0x20000000,0x40000000 };
		return i < 8 ? rc[i] : 0;
		}
	TUint32 iRk[60];
	};

// S-box (the standard Rijndael S-box, 256 bytes)
static const TUint8 KSbox[256] = {
	0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
	0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
	0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
	0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
	0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
	0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
	0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
	0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
	0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
	0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
	0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
	0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
	0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
	0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
	0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
	0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16
	};
static const TUint8 KISbox[256] = {
	0x52,0x09,0x6a,0xd5,0x30,0x36,0xa5,0x38,0xbf,0x40,0xa3,0x9e,0x81,0xf3,0xd7,0xfb,
	0x7c,0xe3,0x39,0x82,0x9b,0x2f,0xff,0x87,0x34,0x8e,0x43,0x44,0xc4,0xde,0xe9,0xcb,
	0x54,0x7b,0x94,0x32,0xa6,0xc2,0x23,0x3d,0xee,0x4c,0x95,0x0b,0x42,0xfa,0xc3,0x4e,
	0x08,0x2e,0xa1,0x66,0x28,0xd9,0x24,0xb2,0x76,0x5b,0xa2,0x49,0x6d,0x8b,0xd1,0x25,
	0x72,0xf8,0xf6,0x64,0x86,0x68,0x98,0x16,0xd4,0xa4,0x5c,0xcc,0x5d,0x65,0xb6,0x92,
	0x6c,0x70,0x48,0x50,0xfd,0xed,0xb9,0xda,0x5e,0x15,0x46,0x57,0xa7,0x8d,0x9d,0x84,
	0x90,0xd8,0xab,0x00,0x8c,0xbc,0xd3,0x0a,0xf7,0xe4,0x58,0x05,0xb8,0xb3,0x45,0x06,
	0xd0,0x2c,0x1e,0x8f,0xca,0x3f,0x0f,0x02,0xc1,0xaf,0xbd,0x03,0x01,0x13,0x8a,0x6b,
	0x3a,0x91,0x11,0x41,0x4f,0x67,0xdc,0xea,0x97,0xf2,0xcf,0xce,0xf0,0xb4,0xe6,0x73,
	0x96,0xac,0x74,0x22,0xe7,0xad,0x35,0x85,0xe2,0xf9,0x37,0xe8,0x1c,0x75,0xdf,0x6e,
	0x47,0xf1,0x1a,0x71,0x1d,0x29,0xc5,0x89,0x6f,0xb7,0x62,0x0e,0xaa,0x18,0xbe,0x1b,
	0xfc,0x56,0x3e,0x4b,0xc6,0xd2,0x79,0x20,0x9a,0xdb,0xc0,0xfe,0x78,0xcd,0x5a,0xf4,
	0x1f,0xdd,0xa8,0x33,0x88,0x07,0xc7,0x31,0xb1,0x12,0x10,0x59,0x27,0x80,0xec,0x5f,
	0x60,0x51,0x7f,0xa9,0x19,0xb5,0x4a,0x0d,0x2d,0xe5,0x7a,0x9f,0x93,0xc9,0x9c,0xef,
	0xa0,0xe0,0x3b,0x4d,0xae,0x2a,0xf5,0xb0,0xc8,0xeb,0xbb,0x3c,0x83,0x53,0x99,0x61,
	0x17,0x2b,0x04,0x7e,0xba,0x77,0xd6,0x26,0xe1,0x69,0x14,0x63,0x55,0x21,0x0c,0x7d
	};

TUint8 AES256::Sbox(TUint32 x) { return KSbox[x & 0xFF]; }
TUint8 AES256::ISbox(TUint32 x) { return KISbox[x & 0xFF]; }

// GF(2^8) multiply
static TUint8 GfMul(TUint8 a, TUint8 b)
	{
	TUint8 p = 0;
	for (TInt i = 0; i < 8; i++)
		{
		if (b & 1) p ^= a;
		TBool hi = a & 0x80;
		a <<= 1;
		if (hi) a ^= 0x1B;
		b >>= 1;
		}
	return p;
	}

TUint32 AES256::Te0(TUint32 x) { TUint8 s=KSbox[x&0xFF]; return ((TUint32)GfMul(s,2)<<24)|((TUint32)s<<16)|((TUint32)s<<8)|GfMul(s,3); }
TUint32 AES256::Te1(TUint32 x) { TUint8 s=KSbox[x&0xFF]; return ((TUint32)GfMul(s,3)<<24)|((TUint32)GfMul(s,2)<<16)|((TUint32)s<<8)|s; }
TUint32 AES256::Te2(TUint32 x) { TUint8 s=KSbox[x&0xFF]; return ((TUint32)s<<24)|((TUint32)GfMul(s,3)<<16)|((TUint32)GfMul(s,2)<<8)|s; }
TUint32 AES256::Te3(TUint32 x) { TUint8 s=KSbox[x&0xFF]; return ((TUint32)s<<24)|((TUint32)s<<16)|((TUint32)GfMul(s,3)<<8)|GfMul(s,2); }
TUint32 AES256::Td0(TUint32 x) { TUint8 s=(TUint8)x; return ((TUint32)GfMul(s,0x0e)<<24)|((TUint32)GfMul(s,0x09)<<16)|((TUint32)GfMul(s,0x0d)<<8)|GfMul(s,0x0b); }
TUint32 AES256::Td1(TUint32 x) { TUint8 s=(TUint8)x; return ((TUint32)GfMul(s,0x0b)<<24)|((TUint32)GfMul(s,0x0e)<<16)|((TUint32)GfMul(s,0x09)<<8)|GfMul(s,0x0d); }
TUint32 AES256::Td2(TUint32 x) { TUint8 s=(TUint8)x; return ((TUint32)GfMul(s,0x0d)<<24)|((TUint32)GfMul(s,0x0b)<<16)|((TUint32)GfMul(s,0x0e)<<8)|GfMul(s,0x09); }
TUint32 AES256::Td3(TUint32 x) { TUint8 s=(TUint8)x; return ((TUint32)GfMul(s,0x09)<<24)|((TUint32)GfMul(s,0x0d)<<16)|((TUint32)GfMul(s,0x0b)<<8)|GfMul(s,0x0e); }

struct TKdbEntry
	{
	TBuf<KMaxFieldLen> iTitle;
	TBuf<KMaxFieldLen> iUser;
	TBuf<KMaxFieldLen> iPass;
	TBuf<KMaxFieldLen> iUrl;
	TBuf<KMaxFieldLen> iNotes;
	};
}

class CKeePassView : public CCoeControl
	{
public:
	~CKeePassView()
		{
		iEntries.Close();
		iFileList.Close();
		delete iDecrypted;
		}

	void ConstructL(const TRect& aRect)
		{
		CreateWindowL();
		SetRect(aRect);
		ActivateL();
		}

	TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType)
		{
		if (aType != EEventKey) return EKeyWasNotConsumed;

		// password input
		if (iEnteringPass)
			return HandlePassKeyL(aKey);
		// file picker
		if (iPicking)
			return HandlePickerKeyL(aKey);
		// detail view
		if (iShowDetail)
			{
			if (aKey.iCode == '*')
				iRevealPass = !iRevealPass;
			else
				{ iShowDetail = EFalse; iRevealPass = EFalse; }
			DrawDeferred();
			return EKeyWasConsumed;
			}

		if (aKey.iCode == EKeyUpArrow)
			{ if (iEntries.Count()) iSel = (iSel + iEntries.Count() - 1) % iEntries.Count(); }
		else if (aKey.iCode == EKeyDownArrow)
			{ if (iEntries.Count()) iSel = (iSel + 1) % iEntries.Count(); }
		else if (FpUi::IsSelect(aKey.iCode))
			{
			if (iEntries.Count())
				{ iShowDetail = ETrue; iRevealPass = EFalse; }
			}
		else if (aKey.iCode == EKeyDevice0)
			{
			if (iUnlocked)
				Lock();
			else
				{ ScanFilesL(); iPicking = ETrue; iPickSel = 0; }
			}
		else if (aKey.iCode == EKeyDevice1)
			{
			if (iUnlocked)
				Lock();
			else
				static_cast<CAknAppUi*>(iEikonEnv->EikAppUi())->RunAppShutter();
			}
		else
			return EKeyWasNotConsumed;
		DrawDeferred();
		return EKeyWasConsumed;
		}

private:
	void Lock()
		{
		iEntries.Reset();
		delete iDecrypted;
		iDecrypted = NULL;
		iUnlocked = EFalse;
		iMessage = _L("Locked");
		}

	// password entry
	TKeyResponse HandlePassKeyL(const TKeyEvent& aKey)
		{
		if (FpUi::IsSelect(aKey.iCode) || aKey.iCode == EKeyDevice0)
			{
			iEnteringPass = EFalse;
			TryUnlock();
			}
		else if (aKey.iCode == EKeyDevice1)
			iEnteringPass = EFalse;
		else if (aKey.iCode == EKeyBackspace || aKey.iCode == 8)
			{ if (iPassBuf.Length()) iPassBuf.SetLength(iPassBuf.Length() - 1); }
		else if (aKey.iCode >= 0x20 && aKey.iCode < 0x7F && iPassBuf.Length() < iPassBuf.MaxLength())
			iPassBuf.Append((TChar)aKey.iCode);
		DrawDeferred();
		return EKeyWasConsumed;
		}

	void TryUnlock()
		{
		RFs& fs = iCoeEnv->FsSession();
		RFile f;
		if (f.Open(fs, iFilePath, EFileRead | EFileShareReadersOnly) != KErrNone)
			{ iMessage = _L("Cannot open file"); return; }
		TInt fileSize;
		f.Size(fileSize);
		if (fileSize < 124 + 16)
			{ f.Close(); iMessage = _L("File too small"); return; }

		// read header
		TBuf8<124> hdr;
		f.Read(hdr);
		TUint32 sig1 = hdr[0] | (hdr[1]<<8) | (hdr[2]<<16) | (hdr[3]<<24);
		TUint32 sig2 = hdr[4] | (hdr[5]<<8) | (hdr[6]<<16) | (hdr[7]<<24);
		if (sig1 != KSig1 || sig2 != KSig2)
			{ f.Close(); iMessage = _L("Not a KeePass 1.x file"); return; }

		TUint32 flags = hdr[8] | (hdr[9]<<8) | (hdr[10]<<16) | (hdr[11]<<24);
		(void)flags;
		TUint32 numGroups = hdr[48] | (hdr[49]<<8) | (hdr[50]<<16) | (hdr[51]<<24);
		TUint32 numEntries = hdr[52] | (hdr[53]<<8) | (hdr[54]<<16) | (hdr[55]<<24);
		(void)numGroups;

		TUint8 masterSeed[16];
		Mem::Copy(masterSeed, hdr.Ptr() + 16, 16);
		TUint8 encIV[16];
		Mem::Copy(encIV, hdr.Ptr() + 32, 16);
		TUint8 masterSeed2[32];
		Mem::Copy(masterSeed2, hdr.Ptr() + 60, 32);
		TUint32 keyRounds = hdr[92] | (hdr[93]<<8) | (hdr[94]<<16) | (hdr[95]<<24);

		// read encrypted payload
		TInt payloadLen = fileSize - 124;
		delete iDecrypted;
		iDecrypted = NULL;
		HBufC8* encrypted = HBufC8::New(payloadLen);
		if (!encrypted) { f.Close(); iMessage = _L("Out of memory"); return; }
		TPtr8 ep = encrypted->Des();
		f.Read(ep);
		f.Close();

		// derive key: SHA-256(password)
		TBuf8<64> passUtf8;
		for (TInt i = 0; i < iPassBuf.Length() && passUtf8.Length() < passUtf8.MaxLength(); i++)
			passUtf8.Append((TUint8)iPassBuf[i]);

		TUint8 passHash[32];
		SHA256 sha;
		sha.Update(passUtf8.Ptr(), passUtf8.Length());
		sha.Final(passHash);

		// transform key: AES-ECB with masterSeed2, keyRounds times
		AES256 aes;
		aes.SetKey(masterSeed2);
		TUint8 transformedKey[32];
		Mem::Copy(transformedKey, passHash, 32);
		for (TUint32 round = 0; round < keyRounds; round++)
			{
			aes.EncryptBlock(transformedKey, transformedKey);
			aes.EncryptBlock(transformedKey + 16, transformedKey + 16);
			}

		// SHA-256(transformedKey)
		TUint8 transformedHash[32];
		sha.Init();
		sha.Update(transformedKey, 32);
		sha.Final(transformedHash);

		// final key: SHA-256(masterSeed + transformedHash)
		TUint8 finalKey[32];
		sha.Init();
		sha.Update(masterSeed, 16);
		sha.Update(transformedHash, 32);
		sha.Final(finalKey);

		// decrypt
		iDecrypted = HBufC8::New(payloadLen);
		if (!iDecrypted) { delete encrypted; iMessage = _L("Out of memory"); return; }
		TPtr8 dp = iDecrypted->Des();
		dp.SetLength(payloadLen);

		AES256 decAes;
		decAes.SetKey(finalKey);
		decAes.DecryptCBC(encrypted->Ptr(), payloadLen, encIV, const_cast<TUint8*>(dp.Ptr()));
		delete encrypted;

		// parse entries (simplified: skip groups, find entries by field type/size pairs)
		ParseEntries(dp, numEntries);

		if (iEntries.Count())
			{
			iUnlocked = ETrue;
			iMessage.Format(_L("%d entries"), iEntries.Count());
			}
		else
			iMessage = _L("Wrong password or empty");

		// clear password from memory
		iPassBuf.FillZ();
		iPassBuf.Zero();
		}

	void ParseEntries(const TDesC8& aData, TUint32 aNumEntries)
		{
		iEntries.Reset();
		// KeePass 1.x entries come after groups in the decrypted payload
		// each field: 2 bytes type, 4 bytes size, then data
		// entry boundary: type 0xFFFF
		// group fields: type 1=ID, 2=name, ... 0xFFFF=end
		// we skip to after all groups
		TInt pos = 0;
		// skip groups (count group terminators)
		TInt groupsFound = 0;
		while (pos + 6 <= aData.Length())
			{
			TUint16 ft = (TUint16)(aData[pos] | (aData[pos+1] << 8));
			TUint32 fs = aData[pos+2] | (aData[pos+3]<<8) | (aData[pos+4]<<16) | (aData[pos+5]<<24);
			pos += 6 + fs;
			if (ft == 0xFFFF) { groupsFound++; if (groupsFound >= (TInt)aNumEntries) break; }
			// safety
			if (pos > aData.Length() || fs > 0x100000) break;
			}

		// actually we don't know numGroups from the right header field, let's just rescan from start
		// and pick entry fields (title=4, url=5, username=6, password=7, notes=8)
		pos = 0;
		TKdbEntry current;
		TBool inEntry = EFalse;
		while (pos + 6 <= aData.Length() && iEntries.Count() < KMaxEntries)
			{
			TUint16 ft = (TUint16)(aData[pos] | (aData[pos+1] << 8));
			TUint32 fs = aData[pos+2] | (aData[pos+3]<<8) | (aData[pos+4]<<16) | (aData[pos+5]<<24);
			if (fs > 0x100000 || pos + 6 + (TInt)fs > aData.Length()) break;
			const TUint8* fd = aData.Ptr() + pos + 6;

			if (ft == 4 && fs > 0) // title
				{
				inEntry = ETrue;
				current.iTitle.Zero();
				for (TUint32 i = 0; i < fs - 1 && i < (TUint32)KMaxFieldLen; i++)
					current.iTitle.Append((TChar)fd[i]);
				}
			else if (ft == 5 && fs > 0 && inEntry)
				{
				current.iUrl.Zero();
				for (TUint32 i = 0; i < fs - 1 && i < (TUint32)KMaxFieldLen; i++)
					current.iUrl.Append((TChar)fd[i]);
				}
			else if (ft == 6 && fs > 0 && inEntry)
				{
				current.iUser.Zero();
				for (TUint32 i = 0; i < fs - 1 && i < (TUint32)KMaxFieldLen; i++)
					current.iUser.Append((TChar)fd[i]);
				}
			else if (ft == 7 && fs > 0 && inEntry)
				{
				current.iPass.Zero();
				for (TUint32 i = 0; i < fs - 1 && i < (TUint32)KMaxFieldLen; i++)
					current.iPass.Append((TChar)fd[i]);
				}
			else if (ft == 8 && fs > 0 && inEntry)
				{
				current.iNotes.Zero();
				for (TUint32 i = 0; i < fs - 1 && i < (TUint32)KMaxFieldLen; i++)
					current.iNotes.Append((TChar)fd[i]);
				}
			else if (ft == 0xFFFF && inEntry)
				{
				if (current.iTitle.Length())
					iEntries.Append(current);
				current = TKdbEntry();
				inEntry = EFalse;
				}
			pos += 6 + fs;
			}
		}

	// file picker
	void ScanFilesL()
		{
		iFileList.Reset();
		RFs& fs = iCoeEnv->FsSession();
		ScanDirL(fs, _L("E:\\"), 3);
		ScanDirL(fs, _L("C:\\"), 2);
		}

	void ScanDirL(RFs& aFs, const TDesC& aDir, TInt aDepth)
		{
		if (aDepth <= 0 || iFileList.Count() >= 50) return;
		CDir* list = NULL;
		if (aFs.GetDir(aDir, KEntryAttNormal | KEntryAttDir, ESortByName, list) != KErrNone) return;
		CleanupStack::PushL(list);
		for (TInt i = 0; i < list->Count() && iFileList.Count() < 50; i++)
			{
			const TEntry& e = (*list)[i];
			TFileName full(aDir);
			full.Append(e.iName);
			if (e.IsDir())
				{ full.Append('\\'); ScanDirL(aFs, full, aDepth - 1); }
			else
				{
				TParsePtrC p(full);
				if (p.Ext().CompareF(_L(".kdb")) == 0)
					iFileList.Append(full);
				}
			}
		CleanupStack::PopAndDestroy(list);
		}

	TKeyResponse HandlePickerKeyL(const TKeyEvent& aKey)
		{
		if (aKey.iCode == EKeyUpArrow)
			{ if (iFileList.Count()) iPickSel = (iPickSel + iFileList.Count() - 1) % iFileList.Count(); }
		else if (aKey.iCode == EKeyDownArrow)
			{ if (iFileList.Count()) iPickSel = (iPickSel + 1) % iFileList.Count(); }
		else if (FpUi::IsSelect(aKey.iCode) || aKey.iCode == EKeyDevice0)
			{
			iPicking = EFalse;
			if (iPickSel < iFileList.Count())
				{
				iFilePath = iFileList[iPickSel];
				iPassBuf.Zero();
				iEnteringPass = ETrue;
				}
			}
		else if (aKey.iCode == EKeyDevice1)
			iPicking = EFalse;
		DrawDeferred();
		return EKeyWasConsumed;
		}

	void Draw(const TRect&) const
		{
		CWindowGc& gc = SystemGc();
		const CFont* font = iEikonEnv->NormalFont();
		const TInt lh = FpUi::LineHeight(*font);

		TRect body = FpUi::Frame(gc, Rect(), *font, KTitle,
				iUnlocked ? _L("Lock") : _L("Open"), iUnlocked ? _L("Lock") : _L("Exit"));

		// password entry
		if (iEnteringPass)
			{
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), _L("Master password:"), -1, FpUi::Dim());
			TRect field(TPoint(body.iTl.iX + 6, body.iTl.iY + lh + 2), TSize(body.Width() - 12, lh));
			FpUi::Fill(gc, field, FpUi::Background());
			TBuf<64> masked;
			for (TInt i = 0; i < iPassBuf.Length(); i++) masked.Append('*');
			FpUi::Text(gc, *font, field, masked, -1, FpUi::Text());
			return;
			}

		// file picker
		if (iPicking)
			{
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), _L("Select .kdb:"), -1, FpUi::Dim());
			TRect list(TPoint(body.iTl.iX, body.iTl.iY + lh), body.iBr);
			if (iFileList.Count() == 0)
				{ FpUi::Text(gc, *font, list, _L("No .kdb files found"), 0, FpUi::Dim()); return; }
			const TInt rows = list.Height() / lh;
			for (TInt i = 0; i < iFileList.Count() && i < rows; i++)
				{
				TRect row(TPoint(list.iTl.iX, list.iTl.iY + i * lh), TSize(list.Width(), lh));
				if (i == iPickSel) FpUi::Fill(gc, row, FpUi::Selection());
				TParsePtrC p(iFileList[i]);
				FpUi::Text(gc, *font, row, p.NameAndExt(), -1, i == iPickSel ? KRgbWhite : FpUi::Text());
				}
			return;
			}

		// detail view
		if (iShowDetail && iSel < iEntries.Count())
			{
			const TKdbEntry& e = iEntries[iSel];
			TInt y = body.iTl.iY + 4;
			gc.UseFont(font); gc.SetPenColor(FpUi::Accent());
			gc.DrawText(e.iTitle, TPoint(body.iTl.iX + 6, y + font->AscentInPixels())); y += lh;
			gc.SetPenColor(FpUi::Text());
			TBuf<140> line;
			line = _L("User: "); line.Append(e.iUser);
			gc.DrawText(line, TPoint(body.iTl.iX + 6, y + font->AscentInPixels())); y += lh;
			line = _L("Pass: ");
			if (iRevealPass)
				line.Append(e.iPass);
			else
				for (TInt i = 0; i < e.iPass.Length(); i++) line.Append('*');
			gc.DrawText(line, TPoint(body.iTl.iX + 6, y + font->AscentInPixels())); y += lh;
			gc.SetPenColor(FpUi::Dim());
			gc.DrawText(_L("Press * to show/hide"), TPoint(body.iTl.iX + 6, y + font->AscentInPixels())); y += lh;
			if (e.iUrl.Length())
				{ gc.SetPenColor(FpUi::Text()); line = _L("URL: "); line.Append(e.iUrl.Left(60)); gc.DrawText(line, TPoint(body.iTl.iX + 6, y + font->AscentInPixels())); y += lh; }
			gc.DiscardFont();
			return;
			}

		// message
		if (iMessage.Length())
			{
			FpUi::Text(gc, *font, TRect(body.iTl, TSize(body.Width(), lh)), iMessage, 0, FpUi::Accent());
			body.iTl.iY += lh;
			}

		if (!iUnlocked)
			{
			FpUi::Text(gc, *font, body, _L("Press Open to load .kdb"), 0, FpUi::Dim());
			return;
			}

		// entry list
		const TInt rows = body.Height() / lh;
		CKeePassView* self = const_cast<CKeePassView*>(this);
		if (iSel < iTop) self->iTop = iSel;
		else if (iSel >= iTop + rows) self->iTop = iSel - rows + 1;

		for (TInt i = iTop; i < iEntries.Count() && i < iTop + rows; i++)
			{
			TRect row(TPoint(body.iTl.iX, body.iTl.iY + (i - iTop) * lh), TSize(body.Width(), lh));
			if (i == iSel) FpUi::Fill(gc, row, FpUi::Selection());
			const TKdbEntry& e = iEntries[i];
			TBuf<60> display;
			display.Append(e.iTitle.Left(30));
			if (e.iUser.Length()) { display.Append(_L(" (")); display.Append(e.iUser.Left(20)); display.Append(')'); }
			FpUi::Text(gc, *font, row, display, -1, i == iSel ? KRgbWhite : FpUi::Text());
			}
		}

	TFileName iFilePath;
	RArray<TKdbEntry> iEntries;
	TInt iSel;
	TInt iTop;
	TBuf<80> iMessage;
	TBool iUnlocked;

	TBool iEnteringPass;
	TBuf<64> iPassBuf;

	TBool iPicking;
	RArray<TFileName> iFileList;
	TInt iPickSel;

	TBool iShowDetail;
	TBool iRevealPass;

	HBufC8* iDecrypted;
	};

class CKeePassAppUi : public CAknAppUi
	{
	void ConstructL() { BaseConstructL(ENoAppResourceFile | ENoScreenFurniture); iView = new (ELeave) CKeePassView; iView->ConstructL(ClientRect()); AddToStackL(iView); }
	~CKeePassAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
	CKeePassView* iView;
	};
class CKeePassDoc : public CAknDocument { public: CKeePassDoc(CAknApplication& a) : CAknDocument(a) {} CEikAppUi* CreateAppUiL() { return new (ELeave) CKeePassAppUi; } };
class CKeePassApp : public CAknApplication { TUid AppDllUid() const { return KUidFpKeePass; } CApaDocument* CreateDocumentL() { return new (ELeave) CKeePassDoc(*this); } };
EXPORT_C CApaApplication* NewApplication() { return new CKeePassApp; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
