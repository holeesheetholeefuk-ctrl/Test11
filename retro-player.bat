@echo off
rem cool-retro-term + local-album player. Pass a music folder as argument, default = your Music folder.
set MUSIC=%~1
if "%MUSIC%"=="" set MUSIC=%USERPROFILE%\Music
"%~dp0cool-retro-term.exe" -e "%~dp0retroplay.exe" "%MUSIC%"
