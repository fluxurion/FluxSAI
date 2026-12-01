@echo off
setlocal
echo === FluxSAI C++20 / RmlUi Build ===

cmake -B build -S . -G "Visual Studio 17 2022" -A x64
if errorlevel 1 (
    echo CMake configure failed!
    pause
    exit /b 1
)

cmake --build build --config Release --parallel
if errorlevel 1 (
    echo Build failed!
    pause
    exit /b 1
)

echo.
echo Build succeeded! Executable: build\Release\FluxSAI.exe
if exist "%USERPROFILE%\Desktop" (
    copy /Y "build\Release\FluxSAI.exe" "%USERPROFILE%\Desktop\FluxSAI.exe" >nul
    copy /Y "build\Release\libmysql.dll" "%USERPROFILE%\Desktop\libmysql.dll" >nul 2>&1
    xcopy /E /I /Y "build\Release\ui" "%USERPROFILE%\Desktop\ui" >nul
    echo Copied FluxSAI.exe + ui\ to Desktop.
)
pause
