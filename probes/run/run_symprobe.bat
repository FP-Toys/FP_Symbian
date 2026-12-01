@echo off
rem FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
chcp 65001 >nul
rem run_symprobe.bat : FP_Symbian stage S2. Read-only check of the GIC and the timers.
rem Loads ..\symprobe\symprobe.bin and writes the log to ..\symprobe\log.txt
cd /d "%~dp0"
echo ממתין לטלפון... הוצא והחזר סוללה, החזק * וחבר את הכבל
.\spd_dump --wait 300 t117_exec_dist 0x314d fdl t117_fdl1.bin 0x6200 fdl ..\symprobe\symprobe.bin 0x801M
if %ERRORLEVEL% neq 0 goto end
pushd workdir
..\libc_server -- --bright 50 --rotate 0 --spi_mode 1 --bl_extra rgbw=0x14 --lcd 0x8888b6 symprobe > ..\..\symprobe\log.txt 2>&1
popd
type ..\symprobe\log.txt
:end
pause
