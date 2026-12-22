@echo off
rem 배포본: 서명한 릴리스 APK + 설치 안내를 <출력 폴더>\<ft1|ft2>\ 에 만든다 (실제 배포는 하지 않음).
rem 쓰는 법: scripts\build-dist.cmd [ft1|ft2|all] [출력 폴더] [글꼴 폴더]
rem   생략하면 all = FT1과 FT2 둘 다, 출력 폴더 dist, 글꼴 폴더 fonts (출력·글꼴 폴더는 work\ 아래)
rem 예: scripts\build-dist.cmd all dist2 fonts-pub   (공개 배포 작업판: Noto Sans KR 글꼴, 기존 dist와 따로 둔다)
rem     fonts-pub는 python tools\make_fonts_noto.py로 만든다
rem 공개판: scripts\build-dist.cmd pub [출력 폴더]  → <출력 폴더>\pub\ (FT1Port·FT2Port APK, ftimport.exe, 안내, 고지)
rem   필요: fonts-pub (tools\make_fonts_noto.py), 데스크톱 릴리스 빌드(ftimport.exe), private\android\keystore-pub.properties + pub.jks
rem 필요: private\android\keystore.properties + release.jks (git 제외). 준비는 docs\BUILD.md
setlocal
set ROOT=%~dp0..
set GAME=%~1
if "%GAME%"=="" set GAME=all
set DIST=%~2
if "%DIST%"=="" set DIST=dist
set FONTS=%~3
if "%FONTS%"=="" set FONTS=fonts
if /i "%GAME%"=="pub" goto pub
if /i "%GAME%"=="all" (
  call "%~f0" ft1 "%DIST%" "%FONTS%" || exit /b 1
  call "%~f0" ft2 "%DIST%" "%FONTS%" || exit /b 1
  exit /b 0
)
if /i "%GAME%"=="ft1" (
  set FLAVOR=Ft1
  set NAME=FT1
) else if /i "%GAME%"=="ft2" (
  set FLAVOR=Ft2
  set NAME=FT2
) else (
  echo 쓰는 법: build-dist.cmd [ft1^|ft2^|all] [출력 폴더] [글꼴 폴더]
  exit /b 1
)
set VER=1.0.0
if not exist "%ROOT%\work\%FONTS%\%GAME%" (
  echo 글꼴 폴더 work\%FONTS%\%GAME%가 없습니다. docs\BUILD.md의 "글꼴"을 보세요.
  exit /b 1
)
if not exist "%ROOT%\private\android\keystore.properties" (
  echo private\android\keystore.properties가 없습니다. docs\BUILD.md의 "서명 키"를 보고 만드세요.
  exit /b 1
)
call :java || exit /b 1
pushd "%ROOT%\platform\android"
echo %NAME% 릴리스 APK 빌드 중 (몇 분 걸림)...
call "%ROOT%\platform\android\gradlew.bat" assemble%FLAVOR%Release -PftFonts=%FONTS% -q || (popd & exit /b 1)
popd
set OUT=%ROOT%\work\%DIST%\%GAME%
if not exist "%OUT%" mkdir "%OUT%"
copy /y "%ROOT%\platform\android\app\build\outputs\apk\%GAME%\release\app-%GAME%-release.apk" "%OUT%\FarlandTactics-%NAME%-%VER%.apk" >nul || exit /b 1
copy /y "%ROOT%\scripts\dist\README-%GAME%.txt" "%OUT%\README.txt" >nul
copy /y "%ROOT%\scripts\dist\install-%GAME%.cmd" "%OUT%\install-%GAME%.cmd" >nul
certutil -hashfile "%OUT%\FarlandTactics-%NAME%-%VER%.apk" SHA256 > "%OUT%\SHA256.txt"
echo 완료: %OUT%
dir /b "%OUT%"
exit /b 0

:pub
rem 공개판 (docs\PUBLIC_DIST_PLAN.md 6절): 게임 데이터 없는 APK 두 개 + PC 도구
set VER=1.0.0
for %%G in (ft1 ft2) do if not exist "%ROOT%\work\fonts-pub\%%G" (
  echo work\fonts-pub\%%G가 없습니다. python tools\make_fonts_noto.py 로 만드세요. docs\BUILD.md 참고
  exit /b 1
)
if not exist "%ROOT%\private\android\keystore-pub.properties" (
  echo private\android\keystore-pub.properties가 없습니다. docs\BUILD.md의 "서명 키"를 보고 만드세요.
  exit /b 1
)
set IMPORTER=%ROOT%\work\build\desktop\platform\importer\ftimport.exe
if not exist "%IMPORTER%" (
  echo ftimport.exe가 없습니다. scripts\build-desktop.cmd Release 로 먼저 빌드하세요.
  exit /b 1
)
call :java || exit /b 1
pushd "%ROOT%\platform\android"
echo 공개판 릴리스 APK 빌드 중 (몇 분 걸림)...
call "%ROOT%\platform\android\gradlew.bat" assembleFt1pubRelease assembleFt2pubRelease -q || (popd & exit /b 1)
popd
set OUT=%ROOT%\work\%DIST%\pub
if exist "%OUT%" rmdir /s /q "%OUT%"
mkdir "%OUT%"
copy /y "%ROOT%\platform\android\app\build\outputs\apk\ft1pub\release\app-ft1pub-release.apk" "%OUT%\FT1Port-%VER%.apk" >nul || exit /b 1
copy /y "%ROOT%\platform\android\app\build\outputs\apk\ft2pub\release\app-ft2pub-release.apk" "%OUT%\FT2Port-%VER%.apk" >nul || exit /b 1
copy /y "%IMPORTER%" "%OUT%\ftimport.exe" >nul || exit /b 1
copy /y "%ROOT%\scripts\dist\README-pub.txt" "%OUT%\README.txt" >nul
copy /y "%ROOT%\LICENSE" "%OUT%\LICENSE.txt" >nul || exit /b 1
python "%ROOT%\tools\make_notice.py" "%OUT%\NOTICE.txt" || exit /b 1
pushd "%OUT%"
(for %%F in (FT1Port-%VER%.apk FT2Port-%VER%.apk ftimport.exe) do @(echo %%F& certutil -hashfile %%F SHA256 | findstr /v ":")) > SHA256.txt
popd
echo 완료: %OUT%
dir /b "%OUT%"
exit /b 0

rem JDK: JAVA_HOME, 없으면 Android Studio 기본 설치 위치의 jbr
:java
if not "%JAVA_HOME%"=="" exit /b 0
if exist "%ProgramFiles%\Android\Android Studio\jbr\bin\java.exe" set "JAVA_HOME=%ProgramFiles%\Android\Android Studio\jbr"
if not "%JAVA_HOME%"=="" exit /b 0
echo JDK를 찾지 못했습니다. JAVA_HOME을 Android Studio의 jbr 폴더로 정하세요 (docs\BUILD.md).
exit /b 1
