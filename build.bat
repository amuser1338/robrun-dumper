@echo off
setlocal
set "ROOT=%~dp0"
set "VCVARS="

for %%V in (Community Professional Enterprise BuildTools Preview) do (
    if not defined VCVARS if exist "C:\Program Files\Microsoft Visual Studio\2022\%%V\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\%%V\VC\Auxiliary\Build\vcvars64.bat"
)
for %%V in (Community Professional Enterprise BuildTools) do (
    if not defined VCVARS if exist "C:\Program Files (x86)\Microsoft Visual Studio\2019\%%V\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\2019\%%V\VC\Auxiliary\Build\vcvars64.bat"
)

if not defined VCVARS (
    echo Visual Studio x64 build tools not found
    exit /b 1
)

call "%VCVARS%" >nul
if errorlevel 1 (
    echo Failed to initialize Visual Studio environment
    exit /b 1
)

pushd "%ROOT%"
cl /nologo /O2 /EHsc /std:c++17 /W3 /D_CRT_SECURE_NO_WARNINGS /I"src" src\main.cpp src\util.cpp src\il2cpp.cpp src\dump.cpp src\dummy.cpp /Fe:dumper.exe /link advapi32.lib
set "BUILD_STATUS=%ERRORLEVEL%"
popd

if "%BUILD_STATUS%"=="0" (
    del /q "*.obj" >nul 2>&1
    echo Build complete: dumper.exe
) else (
    echo Build failed
)
exit /b %BUILD_STATUS%
