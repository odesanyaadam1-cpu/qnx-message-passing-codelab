@echo off
rem Builds all three steps for an x86_64 QNX 8.0 target.
rem First run qnxsdp-env.bat from your SDP 8.0 folder in this same window,
rem for example: %USERPROFILE%\qnx800\qnxsdp-env.bat
rem For a Raspberry Pi 4 or other 64-bit Arm target, set ARCH=aarch64le first.
setlocal
where qcc >nul 2>&1 || (echo qcc not found. Run qnxsdp-env.bat first. & exit /b 1)
if "%ARCH%"=="" set ARCH=x86_64
cd /d "%~dp0"
for %%s in (step1 step2 step3) do (
    if not exist build\%%s mkdir build\%%s
    qcc -Vgcc_nto%ARCH% -Wall -Wextra -o build\%%s\monitor %%s\monitor.c || exit /b 1
    qcc -Vgcc_nto%ARCH% -Wall -Wextra -o build\%%s\sensor %%s\sensor.c || exit /b 1
)
echo BUILD OK: programs are in build\step1, build\step2 and build\step3
