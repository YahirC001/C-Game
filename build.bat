@echo off
setlocal
set "RAYLIB_PATH=C:\raylib\raylib"
set "COMPILER_PATH=C:\raylib\w64devkit\bin"

if exist "%COMPILER_PATH%\gcc.exe" (
    set "PATH=%COMPILER_PATH%;%PATH%"
)

echo Building ClaireAndAlex.exe with raylib (C99)...
gcc -o ClaireAndAlex.exe src\main.c "%RAYLIB_PATH%\src\raylib.rc.data" ^
    -s -static -O3 -std=c99 -Wall -Wshadow -Wunused-parameter ^
    -I"%RAYLIB_PATH%\src" -DPLATFORM_DESKTOP -L"%RAYLIB_PATH%\src" ^
    -lraylib -lopengl32 -lgdi32 -lwinmm -lshcore -mwindows

if errorlevel 1 (
    echo Build failed!
    exit /b 1
)

echo Build succeeded: ClaireAndAlex.exe
endlocal
