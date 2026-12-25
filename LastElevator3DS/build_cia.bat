@echo off
setlocal
cd /d "%~dp0"
echo ================================================
echo   The Last Elevator - crear el instalador .cia
echo ================================================
echo.
if not exist LastElevator3DS.elf (
  echo Falta el archivo LastElevator3DS.elf.
  echo Primero compila el juego con make en MSys2 y vuelve a abrir este archivo.
  goto fail
)
if not exist tools mkdir tools

if not exist tools\makerom.exe (
  echo Descargando makerom...
  curl -L -s -o tools\makerom.zip https://github.com/3DSGuy/Project_CTR/releases/download/makerom-v0.18.4/makerom-v0.18.4-win_x86_64.zip
  powershell -NoProfile -Command "Expand-Archive -Force -Path 'tools\makerom.zip' -DestinationPath 'tools'"
)
if not exist tools\bannertool.exe (
  echo Descargando bannertool...
  curl -L -s -o tools\bannertool.zip https://github.com/carstene1ns/3ds-bannertool/releases/download/1.2.3/bannertool-1.2.3-windows.zip
  powershell -NoProfile -Command "Expand-Archive -Force -Path 'tools\bannertool.zip' -DestinationPath 'tools'"
  copy /y "tools\bannertool-1.2.3-windows\bannertool.exe" "tools\bannertool.exe" >nul
)
if not exist tools\makerom.exe (
  echo No se pudo descargar makerom. Revisa tu internet.
  goto fail
)
if not exist tools\bannertool.exe (
  echo No se pudo descargar bannertool. Revisa tu internet.
  goto fail
)

if not exist build_cia mkdir build_cia
echo Creando banner e icono...
tools\bannertool.exe makebanner -i resources\banner.png -a resources\banner.wav -o build_cia\banner.bnr
if errorlevel 1 goto fail
tools\bannertool.exe makesmdh -s "The Last Elevator" -l "Survive the descent" -p "ThedarknessZs" -i resources\icon.png -o build_cia\icon.icn
if errorlevel 1 goto fail

echo Armando el .cia (puede tardar un minuto)...
tools\makerom.exe -f cia -o LastElevator3DS.cia -target t -exefslogo -elf LastElevator3DS.elf -rsf resources\app.rsf -icon build_cia\icon.icn -banner build_cia\banner.bnr -DAPP_TITLE="The Last Elevator" -DAPP_PRODUCT_CODE=CTR-P-LELV -DAPP_UNIQUE_ID=0xED1E5 -DAPP_ROMFS=romfs -DAPP_CATEGORY=Application -DAPP_USE_ON_SD=true -DAPP_ENCRYPTED=false -DAPP_MEMORY_TYPE=Application -DAPP_SYSTEM_MODE=64MB -DAPP_SYSTEM_MODE_EXT=Legacy -DAPP_CPU_SPEED=268MHz -DAPP_ENABLE_L2_CACHE=false -DAPP_VERSION_MAJOR=1
if errorlevel 1 goto fail

echo.
echo LISTO: se creo LastElevator3DS.cia en esta carpeta.
echo Copialo a la tarjeta SD e instalalo con FBI.
pause
exit /b 0

:fail
echo.
echo Algo fallo. Mandame una captura de esta ventana.
pause
exit /b 1
