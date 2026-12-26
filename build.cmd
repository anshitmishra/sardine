@echo off
rem Builds Sardine on Windows: build\brine.exe, build\Sardine.exe and build\Sardine-Setup.exe
rem Needs the Visual Studio 2019 or newer Build Tools with C++. Nothing is downloaded.
setlocal
cd /d "%~dp0"
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set VS=%%i
if not defined VS echo The Visual Studio Build Tools were not found. & exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
if not exist build\obj mkdir build\obj
for %%f in (brine.exe Sardine.exe Sardine-Setup.exe) do if exist build\%%f del build\%%f

echo [1/4] Brine, the engine and command line
rc /nologo /i . /fo build\obj\data.res engine\src\data.rc || exit /b 1
cl /nologo /O2 /Oi /GL /arch:AVX2 /fp:precise /std:c++latest /EHsc /utf-8 /MT /bigobj /W0 /Fobuild\obj\ /Febuild\brine.exe engine\src\main.cpp build\obj\data.res user32.lib /link /LTCG /STACK:8388608 || exit /b 1

set NET=%SystemRoot%\Microsoft.NET\Framework64\v4.0.30319
set CSC="%VS%\MSBuild\Current\Bin\Roslyn\csc.exe" /nologo /optimize+ /platform:x64 /langversion:latest "/lib:%NET%,%NET%\WPF" /r:PresentationCore.dll /r:PresentationFramework.dll /r:WindowsBase.dll /r:System.Xaml.dll /r:UIAutomationTypes.dll /r:UIAutomationProvider.dll
set LOOK=/target:winexe /win32icon:brand\sardine.ico /win32manifest:app\assets\app.manifest /res:app\assets\style.xaml,style.xaml /res:app\assets\terms.txt,terms.txt /res:app\assets\github.txt,github.txt
set SHARED=app\src\Art.cs app\src\Common.cs app\src\Theme.cs app\src\Ui.cs app\src\Tin.cs app\src\Engine.cs app\src\Names.cs app\src\Icons.cs app\src\History.cs app\src\ExplorerMenu.cs app\src\Pick.cs

echo [2/4] Icons
%CSC% /target:exe /out:build\obj\makeart.exe app\src\Art.cs app\tools\MakeArt.cs || exit /b 1
build\obj\makeart.exe brand build\obj\sheet.png || exit /b 1

echo [3/4] Sardine, the app
%CSC% %LOOK% /out:build\Sardine.exe /res:app\assets\main.xaml,main.xaml %SHARED% app\src\Sheet.cs app\src\JobView.cs app\src\MainWindow.cs app\src\VideoTools.cs app\src\VideoShrinker.cs app\src\VideoPage.cs app\src\CompareWindow.cs /r:Microsoft.VisualBasic.dll app\src\JobWindow.cs app\src\Program.cs || exit /b 1

echo [4/4] Installer
%CSC% %LOOK% /out:build\obj\Uninstall.exe %SHARED% app\setup\*.cs || exit /b 1
%CSC% %LOOK% /out:build\Sardine-Setup.exe %SHARED% app\setup\*.cs /res:build\Sardine.exe,Sardine.exe /res:build\brine.exe,brine.exe /res:brand\ansh-file.ico,archive.ico /res:docs\guide.md,README.md /res:app\assets\terms.txt,Terms.txt /res:THIRD-PARTY-NOTICES.md,THIRD-PARTY-NOTICES.md /res:build\obj\Uninstall.exe,Uninstall.exe || exit /b 1
echo Done: build\Sardine-Setup.exe
