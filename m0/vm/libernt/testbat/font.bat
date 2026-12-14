@echo off
rem Droid Sans Fallback + the FontLink entries Chinese rendering needs.
rem   FONT.BAT       install the font, then show the FontLink state
rem   FONT.BAT fix   also (re)write the three SystemLink values
rem Rationale: installing the TTF alone still renders CJK as boxes, because
rem the default families never fall back to a CJK face. SystemLink is what
rem makes Tahoma/Lucida Console reach Droid Sans Fallback.
set T=C:\TEST
set P=%T%\PKG
set TTF=D:\DROID.TTF
if exist "%TTF%" goto run
set TTF=%P%\DROID.TTF
:run
if not exist "%TTF%" goto nottf
echo [font] source %TTF%
"%P%\INST.EXE" /fontinstall "%TTF%"
dir C:\Windows\Fonts\DROID.TTF
reg query "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Fonts" /v "Droid Sans Fallback (TrueType)"
if /i "%1"=="fix" goto fixlink
goto show
:fixlink
echo [font] writing SystemLink Tahoma / Microsoft Sans Serif / Lucida Console
reg add "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\FontLink\SystemLink" /v Tahoma /t REG_MULTI_SZ /d "DROID.TTF,Droid Sans Fallback" /f
reg add "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\FontLink\SystemLink" /v "Microsoft Sans Serif" /t REG_MULTI_SZ /d "DROID.TTF,Droid Sans Fallback" /f
reg add "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\FontLink\SystemLink" /v "Lucida Console" /t REG_MULTI_SZ /d "DROID.TTF,Droid Sans Fallback" /f
:show
reg query "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\FontLink\SystemLink" /v Tahoma
echo [font] done. Reboot, then check Chinese in Notepad with the font set to Tahoma.
goto end
:nottf
echo [font] no DROID.TTF on D:\ or in %P% -- run PKG.BAT first.
:end
