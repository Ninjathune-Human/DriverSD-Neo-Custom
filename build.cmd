@echo off
rem build.cmd - compile et lance les tests, puis DriverSD-Neo-Custom.exe (MSVC).
rem Code retour non nul a la premiere erreur.
setlocal enabledelayedexpansion
cd /d "%~dp0"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
rem Sur un poste ou VS est deja initialise, cl est peut-etre deja dans le PATH.
if not exist "%VSWHERE%" (
    where cl >nul 2>nul && goto :compile
    echo vswhere.exe introuvable : Visual Studio n'est pas installe.
    exit /b 1
)
set "VSDIR="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR (
    echo Aucune installation de Visual Studio trouvee.
    exit /b 1
)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1

:compile
set "WV2=packages\Microsoft.Web.WebView2.1.0.3650.58\build\native"
set "CFLAGS=/nologo /W4 /WX /utf-8 /I. /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /D_CRT_NONSTDC_NO_DEPRECATE"
if not exist tests\bin mkdir tests\bin

rem Tests purs : meme liste que tests/run.sh
for /f "usebackq tokens=1*" %%a in ("tests\pure.list") do (
    cl %CFLAGS% tests\%%a.c %%b /Fe:tests\bin\%%a.exe /Fo:tests\bin\
    if errorlevel 1 exit /b 1
    tests\bin\%%a.exe
    if errorlevel 1 exit /b 1
)

rem Tests des modules Windows
set "WIN_SRC=config.c render.c actions.c plugins.c pluginmf.c model.c json.c obs.c obsproto.c updater.c update.c usage.c claude.c"
set "WIN_LIBS=user32.lib gdi32.lib shell32.lib ole32.lib oleaut32.lib advapi32.lib crypt32.lib windowscodecs.lib winhttp.lib ws2_32.lib bcrypt.lib"
cl %CFLAGS% tests\test_win.c %WIN_SRC% /Fe:tests\bin\test_win.exe /Fo:tests\bin\ /link %WIN_LIBS%
if errorlevel 1 exit /b 1
tests\bin\test_win.exe
if errorlevel 1 exit /b 1

rem Modules sans test automatique (materiel, reseau) : compilation seule
for %%f in (neo.c obs.c ui.c) do (
    if exist %%f (
        cl %CFLAGS% /I"%WV2%\include" /c %%f /Fo:tests\bin\
        if errorlevel 1 exit /b 1
    )
)

rem Application : runtime statique (/MT), WebView2 lie en statique, numero de version (1.0.N en CI, 0.0.0 en local)
if not defined APP_VERSION set "APP_VERSION=0.0.0"
if not exist obj mkdir obj
rc /nologo /fo obj\DriverSD-Neo-Custom.res DriverSD-Neo-Custom.rc
if errorlevel 1 exit /b 1
set "APP_SRC=DriverSD-Neo-Custom.c config.c render.c actions.c plugins.c pluginmf.c model.c json.c uimsg.c neo.c obs.c obsproto.c ui.c updater.c update.c usage.c claude.c"
set "APP_LIBS=user32.lib gdi32.lib shell32.lib ole32.lib oleaut32.lib uuid.lib advapi32.lib crypt32.lib windowscodecs.lib hid.lib setupapi.lib winhttp.lib bcrypt.lib shlwapi.lib dwmapi.lib version.lib"
cl %CFLAGS% /O1 /MT /DAPP_VERSION=\"%APP_VERSION%\" /I"%WV2%\include" %APP_SRC% obj\DriverSD-Neo-Custom.res /Fe:DriverSD-Neo-Custom.exe /Fo:obj\ /link /MANIFEST:NO /SUBSYSTEM:WINDOWS %APP_LIBS% "%WV2%\x64\WebView2LoaderStatic.lib"
if errorlevel 1 exit /b 1
for %%f in (DriverSD-Neo-Custom.exe) do echo DriverSD-Neo-Custom.exe : %%~zf octets

:fin
if not defined CI pause
exit /b 0
