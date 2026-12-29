@echo off
rem Check that the installed library can be used outside of bazel,
rem by compiling and running examples\example.cpp with the static and the shared library.
rem
rem The headers of GMP must be available on the machine.
rem
rem Usage: scripts\check_install.bat <install_dir> [<gmp_include_dir>]
setlocal

set "INSTALL_DIR=%~f1"
set "ROOT_DIR=%~dp0.."
set "OUT_DIR=%TEMP%\lightrat_check_%RANDOM%%RANDOM%"

where cl >nul 2>nul
if errorlevel 1 for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do call "%%i\VC\Auxiliary\Build\vcvars64.bat" >nul

if not "%~2"=="" set "INCLUDE=%~f2;%INCLUDE%"

mkdir "%OUT_DIR%" || exit /b 1
call :check
set "RESULT=%ERRORLEVEL%"
rmdir /s /q "%OUT_DIR%"
exit /b %RESULT%

:check
echo === Static library
cl /nologo /EHsc /MD /std:c++20 "/I%INSTALL_DIR%\include" "%ROOT_DIR%\examples\example.cpp" "/Fo%OUT_DIR%\static.obj" "/Fe%OUT_DIR%\static.exe" /link "%INSTALL_DIR%\lib\lightrat.lib" || exit /b 1
"%OUT_DIR%\static.exe" || exit /b 1

echo === Shared library
cl /nologo /EHsc /MD /std:c++20 /DLIGHTRAT_SHARED "/I%INSTALL_DIR%\include" "%ROOT_DIR%\examples\example.cpp" "/Fo%OUT_DIR%\shared.obj" "/Fe%OUT_DIR%\shared.exe" /link "%INSTALL_DIR%\lib\lightrat.dll.lib" || exit /b 1
copy /y "%INSTALL_DIR%\lib\lightrat.dll" "%OUT_DIR%" >nul || exit /b 1
"%OUT_DIR%\shared.exe" || exit /b 1
exit /b 0
