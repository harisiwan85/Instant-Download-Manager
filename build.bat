@echo off
setlocal
set ZIG=E:\zig-windows-x86_64-0.13.0\zig.exe
if not exist "%ZIG%" (
  echo Zig compiler not found at %ZIG%
  exit /b 1
)
if not exist build mkdir build
if not exist resources.rc (
  python tools\gen_resources.py || exit /b 1
)
"%ZIG%" rc resources.rc resources.res || exit /b 1
"%ZIG%" c++ -target x86_64-windows-gnu -std=c++17 -O2 -DUNICODE -D_UNICODE -DNDEBUG -municode -Wl,--subsystem,windows ^
  -Isrc ^
  src\main.cpp src\app.cpp src\dialogs.cpp src\engine.cpp src\theme.cpp src\gdi.cpp src\native_ui.cpp src\native_dialogs.cpp src\native_windows.cpp src\store.cpp src\model.cpp src\util.cpp src\i18n.cpp src\i18n_data.cpp src\torrent.cpp src\torrent_task.cpp ^
  resources.res -o build\InstantDownloadManager.exe ^
  -lgdiplus -lcomctl32 -ldwmapi -lwinhttp -luser32 -lgdi32 -lshell32 -lole32 -loleaut32 -luuid -ladvapi32 -lshlwapi -lcomdlg32 -lwinmm -lws2_32 -lbcrypt -lcrypt32 -lversion
if errorlevel 1 exit /b 1
echo Built build\InstantDownloadManager.exe
"%ZIG%" c++ -target x86_64-windows-gnu -std=c++17 -O2 -DUNICODE -D_UNICODE -DNDEBUG -municode -Wl,--subsystem,console ^
  -Isrc src\nmhost.cpp -o build\InstantDownloadManagerHost.exe ^
  -luser32 -lshell32 -lole32 -ladvapi32
if errorlevel 1 exit /b 1
echo Built build\InstantDownloadManagerHost.exe
endlocal
