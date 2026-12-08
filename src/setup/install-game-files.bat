@echo off
rem Install Game Files: part of Big Red Launcher by ctrl-alt-rees (ctrl-alt-rees.com).
rem Copyright (C) 2026 ctrl-alt-rees. This is free software under the GNU General Public
rem License, version 3 or (at your option) any later version: see LICENSE.txt. It comes with
rem NO WARRANTY. Big Red Racing itself is not included, and not covered by this licence.
rem
rem Makes the Game and Music folders next to Big Red Racing.exe from your own copy of the
rem two Big Red Racing zips from myabandonware.com (the disc image and the v2.25 patch),
rem which it offers to download first if they aren't here.
rem The work is done by Install Game Files.ps1, beside this file, with Windows PowerShell
rem (part of Windows): nothing else needs installing.
rem
rem Windows 95, 98 and ME run this with COMMAND.COM, which has no PowerShell, nor cmd.exe's
rem setlocal or exit /b; only Windows NT and its successors set OS to Windows_NT. So they
rem are told why first, as is a newer Windows without PowerShell (XP). COMMAND.COM can't
rem read the quoted "if exist", hence the order. Labels: 8 letters at most, for COMMAND.COM.
if not "%OS%"=="Windows_NT" goto no_ps
if exist "%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" goto has_ps
:no_ps
echo.
echo This script requires Windows PowerShell and therefore only runs on modern
echo Windows. To set up the game files, either re-run this script under modern
echo Windows and copy the files over, or follow the instructions in the README.
echo.
pause
if "%OS%"=="Windows_NT" exit /b 1
rem COMMAND.COM may read on past an exit (DOSBox-X's does): the label is the file's last line
goto brr_end
:has_ps
setlocal
cd /d "%~dp0"
if exist "%~dp0Install Game Files.ps1" goto run_ps
echo.
echo Install Game Files.ps1 is missing. It belongs in the same folder as this file:
echo unzip Big Red Launcher's zip again to get it back.
echo.
pause
exit /b 1
:run_ps
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "%~dp0Install Game Files.ps1"
set "BRR_RESULT=%ERRORLEVEL%"
echo.
pause
exit /b %BRR_RESULT%
:brr_end
