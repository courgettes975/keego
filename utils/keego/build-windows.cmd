@echo off
rem Configure et compile KEEGO pour Windows (Visual Studio + Ninja + vcpkg + Qt d'aqtinstall).
rem Usage : utils\keego\build-windows.cmd   (journal conseille : > build.log 2>&1)
rem Voir docs\keego-installateur-windows.md, section "Reconstruire la chaine de build".
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
rem System32 en tete : vcpkg extrait son propre CMake avec le premier "tar" du PATH, et celui de Git ou de MSYS2 ne lit pas les zip.
rem vswhere.exe doit etre dans le PATH pour que vcpkg trouve Visual Studio.
set "PATH=C:\Windows\System32;C:\Program Files (x86)\Microsoft Visual Studio\Installer;C:\Users\richardlavallee\AppData\Local\Microsoft\WinGet\Packages\Kitware.CMake_Microsoft.Winget.Source_8wekyb3d8bbwe\cmake-4.4.4-windows-x86_64\bin;C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;C:\Program Files\Git\cmd;%PATH%"
set VCPKG_DISABLE_METRICS=1
echo == configure
cmake -S D:/Claude/KEEGO/keego -B D:/Claude/KEEGO/build-keego -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=D:/Claude/KEEGO/vcpkg/scripts/buildsystems/vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows -DCMAKE_PREFIX_PATH=D:/Claude/KEEGO/tools/Qt/6.8.3/msvc2022_64 -DWITH_TESTS=ON -DKPXC_FEATURE_DOCS=OFF
if errorlevel 1 ( echo CONFIGURE_FAILED & exit /b 1 )
echo == build
cmake --build D:/Claude/KEEGO/build-keego
echo BUILD_EXIT %errorlevel%
