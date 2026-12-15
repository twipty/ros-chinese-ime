@echo off
rem Fetch the current build payloads into C:\TEST\PKG (32-bit IMM32 set)
rem and C:\TEST\PKG64 (64-bit TIP set). Payload file names are NOT cosmetic:
rem the installer copies <name> from its own directory into System32.
if "%SRV%"=="" set SRV=http://10.0.2.2:8000/pkg
set T=C:\TEST
set P=%T%\PKG
set Q=%T%\PKG64
if not exist "%T%" md "%T%"
if not exist "%P%" md "%P%"
if not exist "%Q%" md "%Q%"
if exist "%P%\PKG.OK" del "%P%\PKG.OK"
if exist "%Q%\PKG.OK" del "%Q%\PKG.OK"
echo [pkg] IMM32 set -> %P%
wget %SRV%/INST32.EXE -O %P%\INST.EXE
wget %SRV%/rospinyin.ime -O %P%\rospinyin.ime
wget %SRV%/rospinyin.dat -O %P%\rospinyin.dat
wget %SRV%/rospinyin-lexicon.dat -O %P%\rospinyin-lexicon.dat
echo [pkg] TIP set -> %Q%
wget %SRV%/INST64.EXE -O %Q%\INST.EXE
wget %SRV%/rospinyin-tip.dll -O %Q%\rospinyin-tip.dll
wget %SRV%/rospinyin.dat -O %Q%\rospinyin.dat
wget %SRV%/rospinyin-lexicon.dat -O %Q%\rospinyin-lexicon.dat
echo [pkg] font -> %P%\DROID.TTF
wget %SRV%/DROID.TTF -O %P%\DROID.TTF
wget %SRV%/FTPPUT.EXE -O %T%\FTPPUT.EXE
wget %SRV%/MANIFEST.TXT -O %T%\MANIFEST.TXT
if not exist "%P%\INST.EXE" goto fail
if not exist "%P%\rospinyin.ime" goto fail
if not exist "%P%\rospinyin-lexicon.dat" goto fail
if not exist "%Q%\INST.EXE" goto fail
if not exist "%Q%\rospinyin-tip.dll" goto fail
echo ok> "%P%\PKG.OK"
echo ok> "%Q%\PKG.OK"
echo [pkg] ---- IMM32 ----
dir "%P%"
echo [pkg] ---- TIP ----
dir "%Q%"
echo [pkg] done.
goto end
:fail
echo [pkg] FAILED: a download is missing. Is the HTTP server up on the host?
:end
