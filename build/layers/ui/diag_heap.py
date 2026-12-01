#!/usr/bin/env python3
# FP_Symbian (2026). EPL-1.0 (this script). TEMPORARY diagnostic (2026-11-30): euser's heap prints every cell one
# process allocates, frees and reallocates, with the code addresses on the stack at that moment (its callers):
#   [hA] <heap> <cell> <size> : <code addresses>      allocated
#   [hF] <heap> <cell> 0 : ...                          freed
#   [hR] <heap> <new cell> <size> <old cell> : ...      reallocated
# Why: Quickoffice dies inside the heap (dlmalloc's tree of free chunks: a child pointer of a free chunk is 9) after
# the welcome screen's Next. Something wrote to a cell after it was freed, or past its end; this says whose cell it was
# and who freed it. Only the process whose secure ID is FPSYM_HEAP_SID (Quickoffice's, 0x200002c0) is logged.
# On the volume's heap_hybrid.cpp (after neopatch), like diag_sessions.py; remove when Quickoffice is understood.
import sys

p = sys.argv[1]
sid = sys.argv[2] if len(sys.argv) > 2 else "0x200002c0"
t = open(p, encoding="latin-1").read()
if "FpHeapLog" in t:
    print("diag_heap: already applied")
    sys.exit(0)

helper = """
#ifndef __KERNEL_MODE__
// FP_Symbian TEMPORARY diagnostic (diag_heap.py)
#include <e32debug.h>
static void FpHeapLog(char aOp, const TAny* aHeap, const TAny* aCell, TInt aSize, const TAny* aOld)
	{
	if (RProcess().SecureId() != %s)
		return;
	TThreadStackInfo si;
	if (RThread().StackInfo(si) != KErrNone)
		return;
	const TUint32* s = (const TUint32*)(((TUint32)&si) & ~3u);
	const TUint32* top = (const TUint32*)si.iBase;
	TUint32 c[8] = {0, 0, 0, 0, 0, 0, 0, 0};
	TInt n = 0;
	for (; s < top && n < 8; ++s)
		if (*s >= 0x70000000u && *s < 0x90000000u)
			c[n++] = *s;
	RDebug::Printf("[h%%c] %%08x %%08x %%d %%08x : %%08x %%08x %%08x %%08x %%08x %%08x %%08x %%08x", aOp, aHeap, aCell,
		aSize, aOld, c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7]);
	}
#endif
""" % sid

anchor = '#include "heap_hybrid.h"\n'
assert t.count(anchor) == 1, "diag_heap: include anchor"
t = t.replace(anchor, anchor + helper, 1)

# Alloc (the user-side one: the second definition, after #else), at its single return
i = t.index("TAny* RHybridHeap::Alloc(TInt aSize)", t.index("#ifdef __KERNEL_MODE__\nTAny* RHybridHeap::Alloc"))
i = t.index("TAny* RHybridHeap::Alloc(TInt aSize)", i + 10)
j = t.index("\treturn addr;\n}", i)
t = t[:j] + "\tFpHeapLog('A', this, addr, aSize, 0);\n" + t[j:]

# Free, before the cell is given back
old = """void RHybridHeap::Free(TAny* aPtr)
{
	__CHECK_THREAD_STATE;
	if ( !aPtr )
		return;
"""
assert t.count(old) == 1, "diag_heap: Free anchor"
t = t.replace(old, old + "#ifndef __KERNEL_MODE__\n\tFpHeapLog('F', this, aPtr, 0, 0);\n#endif\n")

# ReAlloc, at its end
i = t.index("TAny* RHybridHeap::ReAlloc(TAny* aPtr, TInt aSize, TInt aMode )")
j = t.index("\treturn retval;\n}", i)
t = t[:j] + "#ifndef __KERNEL_MODE__\n\tFpHeapLog('R', this, retval, aSize, aPtr);\n#endif\n" + t[j:]

open(p, "w", encoding="latin-1").write(t)
print("diag_heap: applied (sid %s)" % sid)
