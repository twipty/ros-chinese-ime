@echo off
rem Read-only snapshot: files, registry, and the installer's own view.
set T=C:\TEST
set P=%T%\PKG
set Q=%T%\PKG64
echo ===== system32 =====
dir C:\Windows\System32\rospinyin*.*
echo ===== preload =====
reg query "HKCU\Keyboard Layout\Preload"
echo ===== tip clsid =====
reg query "HKCR\CLSID\{A45DA680-5DA9-4F56-BAB7-9477DCDB62A6}\InprocServer32"
echo ===== tip state =====
reg query "HKCU\SOFTWARE\RosPinyin\Tip"
echo ===== installer view =====
if exist "%P%\INST.EXE" "%P%\INST.EXE" /status
if exist "%Q%\INST.EXE" "%Q%\INST.EXE" /status
echo ===== done =====
