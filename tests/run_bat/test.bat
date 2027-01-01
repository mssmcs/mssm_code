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

rem Changing a file and changing it back, like switching versions, doesn't need the compiler again.
rem It's skipped for MSVC, which doesn't use ccache.
set "CCACHE_EXE="
for /f "tokens=1,* delims==" %%a in ('findstr /b /c:"CCACHE:" apps\build\cmd\CMakeCache.txt') do set "CCACHE_EXE=%%b"
findstr /r /i /c:"^CMAKE_CXX_COMPILER:.*[/\\]cl.exe$" apps\build\cmd\CMakeCache.txt >nul && goto :after_ccache
set "CCACHE_DIR=%CD%\.ccache\files"
copy apps\run_bat_test\main.cpp "%TEMP%\run_bat_main.cpp" >nul
echo // changed>> apps\run_bat_test\main.cpp
echo hello| call run.bat run_bat_test > "%OUT%" 2>&1
copy "%TEMP%\run_bat_main.cpp" apps\run_bat_test\main.cpp >nul
copy /b apps\run_bat_test\main.cpp+,, apps\run_bat_test\main.cpp >nul
"%CCACHE_EXE%" --zero-stats >nul
echo hello| call run.bat run_bat_test > "%OUT%" 2>&1
if not %ERRORLEVEL%==3 echo Wrong exit code: %ERRORLEVEL%& set FAILED=1
"%CCACHE_EXE%" --print-stats > "%OUT%" 2>&1
type "%OUT%"
findstr /r /c:"^cache_miss.0$" "%OUT%" >nul || (echo The file was compiled again& set FAILED=1)
findstr /r /c:"^direct_cache_hit.[1-9]" /c:"^preprocessed_cache_hit.[1-9]" "%OUT%" >nul || (echo ccache wasn't used& set FAILED=1)
set "CCACHE_DIR="

rem A build folder from before ccache and the shared downloads changes to them
cmake -U "CPM_*" -DCPM_SOURCE_CACHE=OFF -DCCACHE=CCACHE-NOTFOUND apps\build\cmd > "%OUT%" 2>&1 || (type "%OUT%"& set FAILED=1)
echo hello| call run.bat run_bat_test > "%OUT%" 2>&1
if not %ERRORLEVEL%==3 echo Wrong exit code: %ERRORLEVEL%& set FAILED=1
type "%OUT%"
call :expect "Adding new settings"
findstr /b /c:"CPM_SOURCE_CACHE:" apps\build\cmd\CMakeCache.txt | findstr /c:".library_downloads" >nul || (echo The old build folder kept its own downloads& set FAILED=1)
:after_ccache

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
