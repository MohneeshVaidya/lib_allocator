```bat
@echo off
setlocal

if not exist build mkdir build

clang++ -std=c++20 -Wall -Wextra -Wpedantic -g ^
    -I include ^
    source/alloc.cpp ^
    test/alloc.cpp ^
    -o build/alloc_tests.exe

if errorlevel 1 (
    echo.
    echo Build failed!
    exit /b 1
)

echo.
echo Build successful!
echo Running tests...
echo.

build\alloc_tests.exe

exit /b %errorlevel%
```
