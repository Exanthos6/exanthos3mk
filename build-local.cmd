@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 (
  echo vcvars64 failed
  exit /b 1
)
set "SDKINC=C:\Users\islam\AppData\Local\Temp\opencode\tools\x\sdk-cpp\c\Include\10.0.28000.0"
set "SDKLIB=C:\Users\islam\AppData\Local\Temp\opencode\tools\x\sdk-x64\c"
set "INCLUDE=%SDKINC%\ucrt;%SDKINC%\um;%SDKINC%\shared;%SDKINC%\winrt;%SDKINC%\cppwinrt;%INCLUDE%"
set "LIB=%SDKLIB%\ucrt\x64;%SDKLIB%\um\x64;%LIB%"
set "PATH=C:\Users\islam\AppData\Local\Temp\opencode\tools\x\sdk-buildtools\bin\10.0.28000.0\x64;C:\Users\islam\AppData\Local\Temp\opencode\tools\x\cmake\cmake-4.5.2-windows-x86_64\bin;%PATH%"
set "SRC=C:\Users\islam\Downloads\New folder (6)\warthunder-cheat"
set "BLD=%SRC%\build"
cmake -S "%SRC%" -B "%BLD%" -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 exit /b 1
cmake --build "%BLD%"
exit /b %ERRORLEVEL%
