@echo off
rem Build and run node-fw-v2's host tests with MSVC 2017 Build Tools (on this PC). Output exe in %TEMP%.
call "C:\Program Files (x86)\Microsoft Visual Studio\2017\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0"
cl /nologo /EHsc /W3 /O2 /D_CRT_SECURE_NO_WARNINGS host_tests.cpp /Fe:"%TEMP%\node_fw_v2_host_tests.exe" /Fo:"%TEMP%\\" >"%TEMP%\node_fw_v2_host_tests_build.txt"
if errorlevel 1 (type "%TEMP%\node_fw_v2_host_tests_build.txt" & exit /b 2)
"%TEMP%\node_fw_v2_host_tests.exe"
