// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// fpmem.cpp -- FP_Symbian's "Memory", in the background: C: on the memory card, made once, without a screen.
//
// Why (2026-11-30, the user: installing to C: as the packages say, as on a Nokia, so that programs like Quickoffice,
// which look for their data on C:, work): on the Nokia 215, C: is a 4 MB RAM drive that every start empties. With
// \FPSYM\C.IMG on the memory card, the kernel makes that file C: at start (boards/ums9117 specific/sdcard.cpp), and
// what is put on C: stays. The file: 64 MB, a FAT16 image whose head (the boot sector, the FATs, the root and the
// bitmap font that must be on C:) is in the ROM, \resource\fpsym\cimage64.head (kernel/mkcdrive.py); the rest of the
// file is free space. It is hidden and a system file, so that a file browser does not show or delete it by accident.
//
// Since 2026-12-01 (the user: "not in the menu, in the background") it has no screen and no registration file:
// fphome starts it at every start, and it makes the file when C: is still the RAM drive, a card is there, and the
// card has neither C.IMG nor C.OFF (C: moved back to RAM, by the earlier screen: left alone). C: is on the card from
// the next start. The emulator's C: is a disk image already and it has no card: there it does nothing.
#include <e32base.h>
#include <e32debug.h>
#include <f32file.h>

namespace
{
_LIT(KImage, "E:\\FPSYM\\C.IMG");
_LIT(KImageOff, "E:\\FPSYM\\C.OFF");
_LIT(KFolder, "E:\\FPSYM\\");
_LIT(KHead, "Z:\\resource\\fpsym\\cimage64.head");
const TInt KImageBytes = 64 << 20;

// E:\FPSYM\C.IMG: 64 MB, the head written at its start; hidden and a system file
TInt MakeImage(RFs& aFs)
	{
	TVolumeInfo v;
	if (aFs.Volume(v, EDriveE) != KErrNone || v.iFree < TInt64(KImageBytes) + (4 << 20))
		return KErrDiskFull;
	RFile head;
	TInt r = head.Open(aFs, KHead, EFileRead | EFileShareReadersOnly);
	if (r != KErrNone)
		return r;
	TInt headSize = 0;
	head.Size(headSize);
	HBufC8* buf = HBufC8::New(headSize);
	if (!buf)
		{
		head.Close();
		return KErrNoMemory;
		}
	TPtr8 p = buf->Des();
	r = head.Read(p);
	head.Close();
	const TInt md = aFs.MkDirAll(KFolder);
	if (r == KErrNone && md != KErrNone && md != KErrAlreadyExists)
		r = md;
	RFile img;
	if (r == KErrNone)
		r = img.Create(aFs, KImage, EFileWrite);
	if (r == KErrNone)
		{
		r = img.SetSize(KImageBytes);
		if (r == KErrNone)
			r = img.Write(0, p);
		if (r == KErrNone)
			r = img.Flush();
		img.Close();
		if (r == KErrNone)
			r = aFs.SetAtt(KImage, KEntryAttHidden | KEntryAttSystem, 0);
		else
			aFs.Delete(KImage);
		}
	delete buf;
	return r;
	}

void RunL(RFs& aFs)
	{
	TDriveInfo c;
	const TBool cOnCard = aFs.Drive(c, EDriveC) == KErrNone && c.iType != EMediaRam;
	TDriveInfo e;
	const TBool card = aFs.Drive(e, EDriveE) == KErrNone && e.iType != EMediaNotPresent && e.iType != EMediaUnknown;
	TEntry entry;
	const TBool image = card && aFs.Entry(KImage, entry) == KErrNone;
	const TBool off = card && aFs.Entry(KImageOff, entry) == KErrNone;
	const TBool headThere = aFs.Entry(KHead, entry) == KErrNone;
	RDebug::Printf("fpmem: C: on card %d, card %d, image %d, off %d, head %d", cOnCard, card, image, off, headThere);
	if (cOnCard || !card || image || off || !headThere)
		return;
	RDebug::Printf("fpmem: made the card's C: image -> %d (C: on the card from the next start)", MakeImage(aFs));
	}
}

GLDEF_C TInt E32Main()
	{
	RFs fs;
	if (fs.Connect() == KErrNone)
		{
		RunL(fs);
		fs.Close();
		}
	return KErrNone;
	}
