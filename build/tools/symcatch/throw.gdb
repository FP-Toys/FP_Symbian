# throw.gdb -- TEMPORARY diagnostic (2026-11-30): where SymbiMaze's uncaught C++ exception comes from. Breakpoints in
# drtaeabi.dll (the addresses of the emulator ROM of 2026-11-30 03:15, minigui.rom.map: drtaeabi 0x802F4650, link
# 0x8000): __cxa_throw (every leave), std::terminate, __cxa_call_terminate, __cxa_call_unexpected, and drtaeabi's
# own link stub. Run with run.sh CATCH=1 CATCH_GDB=tools/symcatch/throw.gdb.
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
  printf "=== throw lr=%08x r0=%08x sp=%08x s: %08x %08x %08x %08x %08x %08x %08x %08x\n", $lr, $r0, $sp, *(unsigned*)($sp), *(unsigned*)($sp+4), *(unsigned*)($sp+8), *(unsigned*)($sp+12), *(unsigned*)($sp+16), *(unsigned*)($sp+20), *(unsigned*)($sp+24), *(unsigned*)($sp+28)
  continue
end
break *0x802F6A28
commands
  silent
  echo \n=== terminate ===\n
  info registers
  x/256wx $sp
  echo === end ===\n
  continue
end
break *0x802F5CD4
commands
  silent
  echo \n=== __cxa_call_terminate ===\n
  info registers
  x/128wx $sp
  continue
end
break *0x802F5CFC
commands
  silent
  echo \n=== __cxa_call_unexpected ===\n
  info registers
  x/128wx $sp
  continue
end
continue
