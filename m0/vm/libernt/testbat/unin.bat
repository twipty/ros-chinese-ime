@echo off
rem Remove both packages. Each half is a no-op when that package is absent.
set T=C:\TEST
set P=%T%\PKG
set Q=%T%\PKG64
echo [unin] TIP
if exist "%Q%\INST.EXE" "%Q%\INST.EXE" /tsfu
echo [unin] IMM32
if exist "%P%\INST.EXE" "%P%\INST.EXE" /u
echo [unin] ---- leftovers ----
dir C:\Windows\System32\rospinyin*.*
reg query "HKCU\Keyboard Layout\Preload"
echo [unin] done. Reboot to release an in-use dll, then run STAT.BAT.
