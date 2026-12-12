@echo off
setlocal
chcp 65001 >nul
cd /d "%~dp0"

if not exist "C:\msys64\ucrt64\bin" (
  echo HATA: MSYS2 UCRT64 bulunamadi: C:\msys64\ucrt64\bin
  echo Kurulum icin docs\KURULUM_WINDOWS.md dosyasina bakin.
  pause
  exit /b 1
)
set "PATH=C:\msys64\ucrt64\bin;C:\msys64\usr\bin;%PATH%"

set "EXE="
for %%D in (build-final build build-freebuff build-ucrt) do (
  if not defined EXE if exist "%%D\rotaist-gui.exe" set "EXE=%%D\rotaist-gui.exe"
)
if not defined EXE (
  echo HATA: rotaist-gui.exe bulunamadi.
  echo Once projeyi derleyin:
  echo   cmake -S . -B build-final -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/msys64/ucrt64 -DROTAIST_BUILD_GUI=ON
  echo   cmake --build build-final -j 4
  pause
  exit /b 1
)

echo RotaIST - Tum Istanbul profili aciliyor: %EXE%
"%EXE%" --full
if errorlevel 1 (
  echo.
  echo Uygulama hata koduyla kapandi. Veri ve DLL yolunu kontrol edin.
  pause
)
endlocal
