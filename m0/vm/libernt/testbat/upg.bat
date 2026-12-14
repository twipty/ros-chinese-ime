@echo off
rem Upgrade: refresh every payload, then reinstall the same package in place.
rem   UPG.BAT       TIP (LiberNT)
rem   UPG.BAT imm   IMM32
set T=C:\TEST
set MODE=tip
if /i "%1"=="imm" set MODE=imm
echo [upg] mode=%MODE%
call "%T%\PKG.BAT"
if /i "%MODE%"=="imm" goto imm
call "%T%\TIP.BAT"
goto end
:imm
call "%T%\INST.BAT"
:end
echo [upg] done. Reboot if the installer reported a file in use.
