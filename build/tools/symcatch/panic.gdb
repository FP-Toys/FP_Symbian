# panic.gdb -- TEMPORARY diagnostic (2026-11-30): who panics (User::Panic: the reason in r1, the caller in lr), to
# tell which stub DLL Quickoffice calls (an EUSRNIMP panic's lr is in the stub's code; minigui.rom.map names it).
# User::Panic's address is that of the emulator ROM being run (euser export 650); run.sh CATCH=1
# CATCH_GDB=tools/symcatch/panic.gdb.
set pagination off
set confirm off
set height 0
set width 0
set architecture armv5te
target remote localhost:1234
echo symcatch: connected\n
break *0x800A87B4
commands
  silent
  printf "=== panic reason=%08x lr=%08x r4=%08x r5=%08x\n", $r1, $lr, $r4, $r5
  continue
end
continue
