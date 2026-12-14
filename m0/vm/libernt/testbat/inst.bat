@echo off
rem IMM32 package (emulated on LiberNT, native on ReactOS).
rem   INST.BAT          install everything (/i)
rem   INST.BAT step 1   ReactOS: one step at a time, reboot between steps
set T=C:\TEST
set P=%T%\PKG
set E=%P%\INST.EXE
if not exist "%E%" goto nopkg
if not exist "%P%\PKG.OK" goto nopkg
if /i "%1"=="step" goto step
echo [inst] %E% /i
"%E%" /status
"%E%" /i
if errorlevel 1 goto fail
echo [inst] --- after ---
"%E%" /status
echo [inst] OK
goto end
:step
set N=%2
if "%N%"=="" set N=1
echo [inst] single step: %E% /step%N%
"%E%" /step%N%
echo [inst] step %N% done. ReactOS: reboot, then INST.BAT step <next>
goto end
:nopkg
echo [inst] payload missing: run PKG.BAT first.
goto end
:fail
echo [inst] FAILED. If a file was in use, reboot and run again.
:end
