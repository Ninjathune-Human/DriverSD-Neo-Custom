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
set "WIN_SRC=config.c render.c actions.c plugins.c pluginmf.c model.c json.c"
set "WIN_LIBS=user32.lib gdi32.lib shell32.lib ole32.lib oleaut32.lib advapi32.lib crypt32.lib windowscodecs.lib"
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

if not exist DriverSD-Neo-Custom.c goto :fin

:fin
if not defined CI pause
exit /b 0
