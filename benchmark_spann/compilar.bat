@echo off
set VCPKG=D:\UCSP\Octavo Semestre\Estructura de Datos Avanzadas\Proyecto\vcpkg\installed\x64-windows

for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do call "%%i\VC\Auxiliary\Build\vcvars64.bat"

if not exist build mkdir build

cl /nologo /std:c++17 /O2 /Ob2 /EHsc /MD /DNDEBUG /DH5_BUILT_AS_DYNAMIC_LIB /D_CRT_SECURE_NO_WARNINGS /I"..\include" /I"%VCPKG%\include" src\benchmark.cpp /Fo:build\ /Fe:benchmark_spann.exe /link /LIBPATH:"%VCPKG%\lib" hdf5.lib
if errorlevel 1 exit /b 1

copy /Y "%VCPKG%\bin\*.dll" . >nul
echo Compilacion terminada
