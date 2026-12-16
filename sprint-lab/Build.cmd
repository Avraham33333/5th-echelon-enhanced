@echo off
setlocal
if /I not "%VSCMD_ARG_TGT_ARCH%"=="x86" (
    echo Run in an x86 Visual Studio 2022 Native Tools command prompt.
    exit /b 1
)
if "%~1"=="" (
    echo Supply the path to Blacklist_DX11_game.exe for the read-only checks.
    exit /b 1
)
set "GAME=%~f1"
cd /d "%~dp0" || exit /b 1
if not exist "build" mkdir "build"
cd /d "build" || exit /b 1
set "CFLAGS=/nologo /MT /std:c++latest /utf-8 /O2 /EHsc /DWIN32_LEAN_AND_MEAN /I..\lib /W4 /permissive- /fp:precise /Zc:__cplusplus /D_WIN32_WINNT=0x0A00"
cl.exe /nologo /c /O2 /MT /TC /I..\lib /w ..\lib\Zydis.c || exit /b 1
cl.exe %CFLAGS% /c ..\lib\safetyhook.cpp || exit /b 1
cl.exe %CFLAGS% /LD ..\Plugin.cpp safetyhook.obj Zydis.obj /link /OUT:BlacklistSprintLab.asi /INCREMENTAL:NO /OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT || exit /b 1
cl.exe %CFLAGS% ..\Tests.cpp safetyhook.obj Zydis.obj /Fe:NativeTests.exe || exit /b 1
NativeTests.exe "%GAME%" || exit /b 1
cl.exe %CFLAGS% ..\Replay.cpp /Fe:Replay.exe || exit /b 1
exit /b %errorlevel%
