@echo off
rem Builds a program and runs it: run maze
rem Type run by itself for the options. tools\run.cmake does the work.
setlocal
set "PATH=%PATH%;C:\Qt\Tools\CMake_64\bin;C:\Qt\Tools\Ninja"
set "MSSM_LAUNCHER=%TEMP%\mssm_run.bat"

rem This has to stay on one line, because -pull can change this file while it runs
cmake -P "%~dp0tools\run.cmake" -- %* && call "%MSSM_LAUNCHER%" & exit /b
