# leave.gdb -- TEMPORARY diagnostic (2026-11-30): every User::Leave, its reason (r0) and its caller (lr), to find why
# Quickoffice's file manager ends while its document is made (CEikonEnv: iProcess->AddNewDocumentL). User::Leave is
# euser.dll's export 649 (eabi/euseru.def); in the emulator ROM of 2026-11-30 11:58 it is at 0x800D0F18 (the ROM's
# euser export directory, 0x800EDD08). Run with run.sh CATCH=1 CATCH_GDB=tools/symcatch/leave.gdb.
set pagination off
set confirm off
set height 0
set width 0
set architecture armv5te
target remote localhost:1234
echo symcatch: connected\n
break *0x800D0F18
commands
  silent
  printf "=== leave %d lr=%08x\n", $r0, $lr
  continue
end
# User::LeaveIfError (export 593, 0x800D10F0) with an error: its lr is the real caller
break *0x800D10F0 if (int)$r0 < 0
commands
  silent
  printf "=== leaveiferror %d lr=%08x\n", $r0, $lr
  continue
end
# User::Exit (export 641), User::Panic (650), RProcess::Kill (1320), RProcess::Terminate (1329): who ends a process
break *0x800A8A08
commands
  silent
  printf "=== exit %d lr=%08x\n", $r0, $lr
  continue
end
break *0x800A87B4
commands
  silent
  printf "=== panic %d lr=%08x\n", $r1, $lr
  continue
end
break *0x800CBC18
commands
  silent
  printf "=== kill %d lr=%08x\n", $r1, $lr
  continue
end
break *0x800CBC2C
commands
  silent
  printf "=== terminate %d lr=%08x\n", $r1, $lr
  continue
end
continue
