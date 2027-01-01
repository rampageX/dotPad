@echo off
setlocal
cd /d "%~dp0"
where cmake >nul 2>nul || (echo CMake is required. Install Visual Studio 2022 Build Tools with Desktop development with C++ and CMake. & exit /b 1)
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 || exit /b 1
cmake --build build --config Release --parallel || exit /b 1
ctest --test-dir build -C Release --output-on-failure || exit /b 1
echo.
echo Test executable: "%CD%\build\Release\dotPad.exe"
