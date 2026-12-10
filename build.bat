@echo off
rem Rebuilds Rezidentura.exe from the source in this folder.
rem Works from a "Developer Command Prompt for Visual Studio" (cl) or with MinGW-w64 (g++) on the PATH.
cd /d "%~dp0"
set SRC=src\content.cpp src\sim_day.cpp src\sim_night.cpp src\sim_career.cpp src\sim_spy.cpp src\sim_tutorial.cpp src\sim_life.cpp src\sim_world.cpp src\sim_events.cpp src\sim_office.cpp src\sim_trade.cpp src\sim_text.cpp src\sim_deputy.cpp src\sim_ops.cpp src\sim_scene.cpp src\sim_realtime.cpp src\sim_world2.cpp src\sim_west.cpp src\sim_report.cpp src\sim_centre.cpp src\sim_family.cpp src\sim_rivals.cpp src\sim_ambition.cpp src\sim_service.cpp src\sim_more.cpp src\sim_life2.cpp src\sim_life3.cpp src\sim_station.cpp src\sim_internal.cpp src\sim_engage.cpp src\art.cpp src\pixel.cpp src\gfx.cpp src\skin.cpp src\i18n.cpp src\ui.cpp src\ui_tabs.cpp src\ui_extra.cpp src\ui_launch.cpp src\ui_realtime.cpp src\ui_online.cpp src\ui_coach.cpp src\ui_station.cpp src\ui_internal.cpp src\ui_cases.cpp src\casefiles.cpp src\audio.cpp src\net.cpp src\tls.cpp src\main_win32.cpp
set SIM=src\content.cpp src\sim_day.cpp src\sim_night.cpp src\sim_career.cpp src\sim_spy.cpp src\sim_tutorial.cpp src\sim_life.cpp src\sim_world.cpp src\sim_events.cpp src\sim_office.cpp src\sim_trade.cpp src\sim_text.cpp src\sim_deputy.cpp src\sim_ops.cpp src\sim_scene.cpp src\sim_realtime.cpp src\sim_world2.cpp src\sim_west.cpp src\sim_report.cpp src\sim_centre.cpp src\sim_family.cpp src\sim_rivals.cpp src\sim_ambition.cpp src\sim_service.cpp src\sim_more.cpp src\sim_life2.cpp src\sim_life3.cpp src\sim_station.cpp src\sim_internal.cpp src\sim_engage.cpp
set IMGUI=third_party\imgui\imgui.cpp third_party\imgui\imgui_draw.cpp third_party\imgui\imgui_tables.cpp third_party\imgui\imgui_widgets.cpp third_party\imgui\backends\imgui_impl_win32.cpp third_party\imgui\backends\imgui_impl_dx11.cpp
set INC=-Isrc -Ithird_party\imgui -Ithird_party\imgui\backends

where cl >nul 2>nul
if not errorlevel 1 goto msvc
where g++ >nul 2>nul
if not errorlevel 1 goto mingw
echo No C++ compiler found.
echo Either open the "Developer Command Prompt for Visual Studio" and run this file from there,
echo or install MinGW-w64 (for example from winlibs.com) and put its bin folder on the PATH.
pause
exit /b 1

:msvc
if not exist build mkdir build
rc /nologo /fo build\rezidentura.res src\rezidentura.rc
if errorlevel 1 goto failed
cl /nologo /std:c++17 /O2 /EHsc /utf-8 /DNDEBUG /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS %INC% %SRC% %IMGUI% build\rezidentura.res /Fobuild\ /Fe:Rezidentura.exe /link /SUBSYSTEM:WINDOWS d3d11.lib d3dcompiler.lib dxgi.lib dwmapi.lib ws2_32.lib user32.lib gdi32.lib imm32.lib shell32.lib ole32.lib winmm.lib secur32.lib crypt32.lib
if errorlevel 1 goto failed
rem the world server
cl /nologo /std:c++17 /O2 /EHsc /utf-8 /DNDEBUG /D_CRT_SECURE_NO_WARNINGS /Isrc src\server\rezserver.cpp src\net.cpp src\tls.cpp %SIM% /Fobuild\ /Fe:rezserver.exe /link ws2_32.lib secur32.lib crypt32.lib
if errorlevel 1 goto failed
goto ok

:mingw
if not exist build mkdir build
windres --include-dir src src\rezidentura.rc -O coff -o build\rezidentura.res.o
if errorlevel 1 goto failed
g++ -std=c++17 -O2 -DNDEBUG -DUNICODE -D_UNICODE %INC% %SRC% %IMGUI% build\rezidentura.res.o -o Rezidentura.exe -municode -mwindows -ld3d11 -ld3dcompiler -ldxgi -ldwmapi -lgdi32 -limm32 -lshell32 -lole32 -lws2_32 -lwinmm -lsecur32 -lcrypt32 -static
if errorlevel 1 goto failed
rem the world server
g++ -std=c++17 -O2 -Isrc src\server\rezserver.cpp src\net.cpp src\tls.cpp %SIM% -o rezserver.exe -lws2_32 -lsecur32 -lcrypt32 -static
if errorlevel 1 goto failed

:ok
echo.
echo Built Rezidentura.exe and rezserver.exe
where makensis >nul 2>nul
if errorlevel 1 goto done
if not exist dist mkdir dist
copy /y Rezidentura.exe dist\ >nul
makensis installer\rezidentura.nsi
if not errorlevel 1 echo Built dist\Rezidentura-Setup.exe
:done
pause
exit /b 0

:failed
echo.
echo BUILD FAILED - read the messages above.
pause
exit /b 1
