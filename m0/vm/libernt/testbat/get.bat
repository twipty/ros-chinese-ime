@echo off
rem RosPinyin LiberNT test kit -- bootstrap / refresh the scripts in C:\TEST
rem Host injects one line only:
rem   md C:\TEST & wget http://10.0.2.2:8000/testbat/get.bat -O C:\TEST\GET.BAT & C:\TEST\GET.BAT
if "%SRV%"=="" set SRV=http://10.0.2.2:8000/testbat
set T=C:\TEST
if not exist "%T%" md "%T%"
echo [get] source %SRV%
echo [get] target %T%
wget %SRV%/get.bat -O %T%\GET.NEW
wget %SRV%/pkg.bat -O %T%\PKG.BAT
wget %SRV%/inst.bat -O %T%\INST.BAT
wget %SRV%/tip.bat -O %T%\TIP.BAT
wget %SRV%/upg.bat -O %T%\UPG.BAT
wget %SRV%/unin.bat -O %T%\UNIN.BAT
wget %SRV%/stat.bat -O %T%\STAT.BAT
wget %SRV%/font.bat -O %T%\FONT.BAT
wget %SRV%/evid.bat -O %T%\EVID.BAT
wget %SRV%/README.md -O %T%\README.MD
wget %SRV%/MANIFEST.TXT -O %T%\MANIFEST.TXT
echo [get] ---- %T% ----
dir /b "%T%"
echo [get] done: PKG.BAT, then INST.BAT (IMM32) or TIP.BAT (LiberNT TIP)
if not exist "%T%\GET.NEW" goto end
echo [get] refreshing GET.BAT itself (takes effect on the next run)
del "%T%\GET.BAT" >nul 2>&1
ren "%T%\GET.NEW" GET.BAT >nul 2>&1
if exist "%T%\GET.NEW" echo [get] self-update skipped: GET.BAT is locked.
:end
