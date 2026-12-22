@echo off
rem Farland Tactics 2 (FT2) - USB로 연결한 안드로이드 기기에 설치 (adb 필요, USB 디버깅 켜기)
cd /d "%~dp0"
where adb >nul 2>nul || (echo adb를 찾을 수 없습니다. Android SDK platform-tools를 설치하고 PATH에 넣으세요. & pause & exit /b 1)
adb install -r "FarlandTactics-FT2-1.0.0.apk"
pause
