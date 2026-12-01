# unwind.gdb -- TEMPORARY diagnostic (2026-11-30): phase 1 of the C++ unwinder (drtaeabi's libgcc
# __gnu_Unwind_RaiseException, ROM 0x802F4650 link 0x8000) on a leave through an old GCCE application: after
# get_eit_entry (r0 = 0 found, else the reason), and after each personality routine (r0: 8 continue, 6 handler found,
# 9 failure), with the frame's pc (vrs r15, [sp+0x40]) and the personality's address (ucbp->pr, [r5+16]).
set pagination off
set confirm off
set height 0
set width 0
set architecture armv5te
target remote localhost:1234
echo symcatch: connected\n
break *0x802F6B9C
commands
  silent
  printf "=== throw lr=%08x\n", $lr
  continue
end
break *0x80303670
commands
  silent
  printf "eit: r0=%d pc=%08x pr=%08x\n", $r0, *(unsigned*)($sp+0x40), *(unsigned*)($r5+16)
  continue
end
break *0x80303658
commands
  silent
  printf "pers: r0=%d pc=%08x pr=%08x\n", $r0, *(unsigned*)($sp+0x40), *(unsigned*)($r5+16)
  continue
end
break *0x802F6A28
commands
  silent
  echo === terminate ===\n
  continue
end
break *0x802F4FC0
commands
  silent
  printf "  find_exidx pc=%08x\n", $r0
  continue
end
break *0x802F4FCC
commands
  silent
  printf "  kernel descriptor=%08x\n", $r0
  continue
end
break *0x803032B8
commands
  silent
  printf "  search_EIT=%08x\n", $r0
  continue
end
continue
