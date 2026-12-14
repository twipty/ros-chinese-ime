@echo off
rem Collect a text report into C:\TEST and push it to the host FTP drop
rem (m0/vm/uploads/), so the host can read it instead of a screenshot.
set T=C:\TEST
set OUT=%T%\EVID.TXT
set F=%T%\FTPPUT.EXE
if not exist "%F%" set F=C:\TOOLS\FTPPUT.EXE
echo [evid] writing %OUT%
call "%T%\STAT.BAT" > "%OUT%" 2>&1
echo ==== kit files ==== >> "%OUT%"
dir "%T%" >> "%OUT%"
echo ==== PKG ==== >> "%OUT%"
dir "%T%\PKG" >> "%OUT%"
echo ==== PKG64 ==== >> "%OUT%"
dir "%T%\PKG64" >> "%OUT%"
echo ==== manifest ==== >> "%OUT%"
if exist "%T%\MANIFEST.TXT" type "%T%\MANIFEST.TXT" >> "%OUT%"
if not exist "%T%\MANIFEST.TXT" echo (manifest missing) >> "%OUT%"
if not exist "%F%" goto noftp
echo [evid] uploading via %F%
"%F%" "%OUT%"
goto end
:noftp
echo [evid] ftpput.exe missing; upload skipped, report is at %OUT%
:end
echo [evid] done.
