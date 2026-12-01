# sessions.gdb -- TEMPORARY diagnostic (2026-11-30): every server a program connects to (RSessionBase::CreateSession,
# euser exports 211 and 1992: the name in r1) and every process it starts (RProcess::Create, 1324 and 1325), to find
# what Quickoffice's file manager waits for while its document is made. The emulator ROM of 2026-11-30 11:58.
# Run with run.sh CATCH=1 CATCH_GDB=tools/symcatch/sessions.gdb.
set pagination off
set confirm off
set height 0
set width 0
set architecture armv5te
target remote localhost:1234
echo symcatch: connected\n
# a TDesC16 at $arg0, printed (its type in the top 4 bits of the first word: TBufC, TPtrC, TPtr, HBufC, TBuf)
define pdes
  set $d = (unsigned)$arg0
  if $d < 0x00400000 || $d > 0xEFFFFFFF || ($d & 3) != 0
    printf "(?%08x)", $d
  else
    set $w = *(unsigned*)$d
    set $len = $w & 0x0fffffff
    set $typ = $w >> 28
    set $p = $d + 4
    if $typ == 1
      set $p = *(unsigned*)($d + 4)
    end
    if $typ == 2
      set $p = *(unsigned*)($d + 8)
    end
    if $typ == 4
      set $p = $d + 8
    end
    if $typ > 4 || $len > 200 || $p < 0x00400000 || $p > 0xEFFFFFFF
      printf "(?type %d len %d)", $typ, $len
    else
      set $i = 0
      while $i < $len && $i < 64
        printf "%c", *(unsigned short*)($p + 2 * $i) & 0xff
        set $i = $i + 1
      end
    end
  end
end
break *0x800CB4A4
commands
  silent
  if $lr != 0x80A6EB9C
    printf "=== session lr=%08x ", $lr
    pdes $r1
    printf "\n"
  end
  continue
end
break *0x800CB3B4
commands
  silent
  if $lr != 0x800CCF28 && $lr != 0x800CD044
    printf "=== session2 lr=%08x ", $lr
    pdes $r1
    printf "\n"
  end
  continue
end
break *0x800CCBC4
commands
  silent
  printf "=== process lr=%08x ", $lr
  pdes $r1
  printf "\n"
  continue
end
break *0x800CCFE8
commands
  silent
  printf "=== process2 lr=%08x ", $lr
  pdes $r1
  printf "\n"
  continue
end
continue
