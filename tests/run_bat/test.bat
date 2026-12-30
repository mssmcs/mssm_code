@echo off
rem Checks run.bat with a small program that it puts in the apps folder for a moment
setlocal
cd /d "%~dp0..\.."
set "OUT=%TEMP%\run_bat_test.txt"
set "MSSM_VSYNC="
set FAILED=0

mkdir apps\run_bat_test || exit /b 1
copy tests\run_bat\main.cpp apps\run_bat_test >nul
copy tests\run_bat\CMakeLists.txt.in apps\run_bat_test\CMakeLists.txt >nul

echo hello| call run.bat -novsync Run_Bat_Test "two words" 100%% "a&b" > "%OUT%" 2>&1
if not %ERRORLEVEL%==3 echo Wrong exit code: %ERRORLEVEL%& set FAILED=1
type "%OUT%"
call :expect "vsync=0"
call :expect "folder=run_bat_test_"
call :expect "argument 1=[two words]"
rem call reads the percent signs once more
call :expect "argument 2=[100%%%%]"
call :expect "argument 3=[a&b]"
call :expect "typed=[hello]"

echo hello| call run.bat apps\run_bat_test > "%OUT%" 2>&1
if not %ERRORLEVEL%==3 echo Wrong exit code: %ERRORLEVEL%& set FAILED=1
type "%OUT%"
call :expect "vsync=unset"

rem CMake would run over and over with this date
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -Command "(Get-Item apps\run_bat_test\CMakeLists.txt).LastWriteTime = (Get-Date).AddHours(3)"
echo hello| call run.bat run_bat_test > "%OUT%" 2>&1
if not %ERRORLEVEL%==3 echo Wrong exit code: %ERRORLEVEL%& set FAILED=1
type "%OUT%"
call :expect "dated in the future, which now get the current time: 1"

rem A shortcut like fate.bat, from another folder
echo @"%CD%\run.bat" -short run_bat_test %%*> "%TEMP%\run_bat_shortcut.bat"
pushd "%TEMP%"
echo hello| call run_bat_shortcut.bat -novsync here "two words" > "%OUT%" 2>&1
if not %ERRORLEVEL%==3 echo Wrong exit code: %ERRORLEVEL%& set FAILED=1
popd
type "%OUT%"
call :expect "vsync=0"
call :expect "argument 1=[two words]"
call :expect "(Release)"

echo this is not C++ >> apps\run_bat_test\main.cpp
echo hello| call run.bat run_bat_test > "%OUT%" 2>&1
if %ERRORLEVEL%==0 echo A failed build should be an error& set FAILED=1
if %ERRORLEVEL%==3 echo The old program ran after a failed build& set FAILED=1

call run.bat no_such_program > "%OUT%" 2>&1
if %ERRORLEVEL%==0 echo An unknown program should be an error& set FAILED=1

call run.bat > "%OUT%" 2>&1
if not %ERRORLEVEL%==0 echo The list of programs failed& set FAILED=1
call :expect "apps/run_bat_test"

rmdir /s /q apps\run_bat_test
if %FAILED%==0 echo run.bat works
exit /b %FAILED%

:expect
findstr /l /c:%1 "%OUT%" >nul
if errorlevel 1 echo Missing: %1& set FAILED=1
exit /b 0
