@echo off
rem LiberNT TIP (64-bit TSF text service).
rem   TIP.BAT       install, keep the user's default layout
rem   TIP.BAT def   install and make Chinese (Simplified) the default layout
set T=C:\TEST
set Q=%T%\PKG64
set E=%Q%\INST.EXE
if not exist "%E%" goto nopkg
if not exist "%Q%\PKG.OK" goto nopkg
set MODE=/tsf
if /i "%1"=="def" set MODE=/tsfdefault
echo [tip] %E% %MODE%
"%E%" /status
"%E%" %MODE%
if errorlevel 1 goto fail
echo [tip] --- after ---
"%E%" /status
echo [tip] OK
goto end
:nopkg
echo [tip] payload missing: run PKG.BAT first.
goto end
:fail
echo [tip] FAILED. IMM32 and TIP are mutually exclusive: run UNIN.BAT first.
:end
