@echo off
rem FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
chcp 65001 >nul
rem run_symboot.bat : FP_Symbian stage S3b. Loads workdir\ums9117.rom (the Symbian ROM with our bootstrap) to 0x83000000 and jumps to it.
rem The phone does not come back to FPDoom: afterwards take out the USB cable and the battery.
rem Loads ..\symboot\symboot.bin and writes the log to ..\symboot\log.txt
cd /d "%~dp0"
if not exist workdir\ums9117.rom (
  echo חסר workdir\ums9117.rom: מעתיקים את build\out\ums9117\minigui.rom לשם, בשם ums9117.rom
  goto end
)
echo ממתין לטלפון... הוצא והחזר סוללה, החזק * וחבר את הכבל
.\spd_dump --wait 300 t117_exec_dist 0x314d fdl t117_fdl1.bin 0x6200 fdl ..\symboot\symboot.bin 0x801M
if %ERRORLEVEL% neq 0 goto end
pushd workdir
..\libc_server -- --bright 50 --rotate 0 --spi_mode 1 --bl_extra rgbw=0x14 --lcd 0x8888b6 symboot > ..\..\symboot\log.txt 2>&1
popd
type ..\symboot\log.txt
:end
pause
