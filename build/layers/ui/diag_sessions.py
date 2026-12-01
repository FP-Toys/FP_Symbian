#!/usr/bin/env python3
# FP_Symbian (2026). EPL-1.0 (this script). TEMPORARY diagnostic (2026-11-30): euser prints every session a program
# opens to a server ("[sess] <server> <result> <thread>") and every process it starts ("[proc+] <file> <result>").
# Why: Quickoffice's file manager stops, with no panic, leave or exit, while its document is made: it waits for
# something. gdb on QEMU's stub cannot read the names from the user's memory (tools/symcatch/sessions.gdb), so euser
# says them itself. On a copy of us_ksvr.cpp (the volume's, after neopatch); remove when Quickoffice is understood.
import sys
p = sys.argv[1]
t = open(p, encoding="latin-1").read()
if "[sess]" in t:
    print("diag_sessions: already applied")
    sys.exit(0)
old = """	TBuf8<KMaxKernelName> name8;
	name8.Copy(aServer);
	r=SetReturnedHandle(Exec::SessionCreate(name8,aAsyncMessageSlots,aPolicy,aType));
	if(r==KErrNone)
		r=DoConnect(aVersion,aStatus);
	return r;"""
new = """	TBuf8<KMaxKernelName> name8;
	name8.Copy(aServer);
	r=SetReturnedHandle(Exec::SessionCreate(name8,aAsyncMessageSlots,aPolicy,aType));
	if(r==KErrNone)
		r=DoConnect(aVersion,aStatus);
	{	// FP_Symbian TEMPORARY diagnostic (diag_sessions.py)
	TBuf8<64> who;
	who.Copy(RThread().Name().Left(64));
	RDebug::Printf("[sess] %S %d %S", &name8, r, &who);
	}
	return r;"""
assert t.count(old) == 1, "diag_sessions: CreateSession anchor"
t = t.replace(old, new)
sig = "EXPORT_C TInt RProcess::Create(const TDesC &aFileName,const TDesC &aCommand,const TUidType &aUidType, TOwnerType aType)\n"
assert t.count(sig) == 1, "diag_sessions: RProcess::Create anchor"
body = t.index("\n\t{\n", t.index(sig)) + len("\n\t{\n")
t = t[:body] + """	{	// FP_Symbian TEMPORARY diagnostic (diag_sessions.py)
	TBuf8<128> f;
	f.Copy(aFileName.Left(128));
	RDebug::Printf("[proc+] %S", &f);
	}
""" + t[body:]
t = t.replace('#include "us_std.h"\n', '#include "us_std.h"\n#include <e32debug.h>\n', 1)
open(p, "w", encoding="latin-1").write(t)
print("diag_sessions: applied")
