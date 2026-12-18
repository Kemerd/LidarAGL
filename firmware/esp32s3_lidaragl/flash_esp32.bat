@echo off
REM ============================================================================
REM  flash_esp32.bat  -  Back up, then flash LidarAGL to an ESP32-S3.
REM
REM  ORDER, ALWAYS:
REM    1. BACKUP. The whole flash of the unit is read first (one esptool session,
REM       tools\flightlog\flightlog.py backup) into
REM       docs\data\flight_logs\<YYYY-MM-DD_HHMMSS>\ : the image, the decoded
REM       flight recorder, the saved settings and the firmware it held. The
REM       recorder and the settings are evidence. If the backup fails, NOTHING
REM       is flashed. Reading reboots the unit (harmless on the ground).
REM    2. FLASH. By default the RELEASED v1.68 files in
REM       docs\data\builds\2026-12-17_v1.68\ : their SHA-256 is checked against
REM       that folder's README, then exactly those three files are written at
REM       the offsets in its flash_args. The flash is NEVER erased (nvs at
REM       0x9000 and flightlog at 0x1D0000 stay as they are).
REM
REM  Why the released files and not `idf.py flash`:
REM    idf.py builds from this tree with sdkconfig.defaults, which differs from
REM    the flown sdkconfig (docs\data\flown_config\2026-12-09\README.md); that
REM    image would not be the one the evidence page describes.
REM
REM  Usage:
REM    flash_esp32.bat                 -> port picker, backup, flash released v1.68
REM    flash_esp32.bat COM7            -> same on COM7, no picker
REM    flash_esp32.bat --build [COM7]  -> backup, then build this tree and flash it
REM                                       with idf.py (DEMO_MODE=0 pinned)
REM    flash_esp32.bat --no-backup ... -> skip the backup; asks you to type YES.
REM                                       Only for a blank new board.
REM
REM  Port selection:
REM    flash_esp32_menu.ps1 draws an arrow-key list of COM devices and remembers
REM    your pick in flash_esp32_default.txt (git-ignored).
REM
REM  ESP-IDF environment (the --build path):
REM    The ESP-IDF v6.0.1 EIM install exposes its environment through a PowerShell
REM    profile, AND that profile leaves IDF_TOOLS_PATH / IDF_PYTHON_ENV_PATH empty,
REM    so idf.py looks for its venv in the wrong place. We set them explicitly.
REM
REM  DEMO_MODE (the --build path):
REM    -DDEMO_MODE=0 is ALWAYS passed. The flag is a sticky CMake cache entry: once
REM    anyone runs `idf.py -DDEMO_MODE=1 build` here, later plain builds keep
REM    producing DEMO images. A demo image on the AIRCRAFT drops ARM_FT to 50 ft
REM    and self-arms its AGL scaling - phantom callouts at wrong heights.
REM ============================================================================
setlocal enabledelayedexpansion

REM --- Where this script lives (captured before any SHIFT moves %0). ---------
set "HERE=%~dp0"
cd /d "%HERE%"

REM --- The ESP-IDF venv Python: it has esptool 5.x and pyserial. ------------
set "IDF_PY=C:\Espressif\tools\python\v6.0.1\venv\Scripts\python.exe"
set "FLIGHTLOG=%HERE%..\..\tools\flightlog\flightlog.py"

REM --- The released image: folder, and SHA-256 of each file from its README.
REM --- (docs\data\builds\2026-12-17_v1.68\README.md, "Files" table) ----------
set "REL=%HERE%..\..\docs\data\builds\2026-12-17_v1.68"
set "SHA_BOOT=2ac13cf6c11aa4dc819407c20cffe358138820aae10cd8a8a19c90d08e96c07e"
set "SHA_PT=4f192d2e455194c8fc1e978cdb7d284d4b31417ebf8b8bbb595fc34b83779bb1"
set "SHA_APP=d5d466ba85fc5c69defe615a8af69a7ab4f31b46715bda068bd4ed1d4b40d243"

REM ----------------------------------------------------------------------------
REM  Arguments: --build, --no-backup, and at most one port (COMx).
REM ----------------------------------------------------------------------------
set "MODE=release"
set "NOBACKUP=0"
set "PORTARG="
:args
if "%~1"=="" goto args_done
if /i "%~1"=="--build" (
    set "MODE=build"
) else if /i "%~1"=="--no-backup" (
    set "NOBACKUP=1"
) else (
    set "ARG=%~1"
    if "!ARG:~0,1!"=="-" (
        echo.
        echo  Unknown option %~1  ^(known: --build, --no-backup, COMx^) - nothing flashed.
        endlocal
        exit /b 2
    )
    set "PORTARG=%~1"
)
shift
goto args
:args_done

REM --- Without the ESP-IDF Python there is no esptool: stop before anything. -
if not exist "%IDF_PY%" (
    echo.
    echo  ESP-IDF Python not found at %IDF_PY% - nothing flashed.
    set "RC=1"
    goto finish
)

REM ----------------------------------------------------------------------------
REM  Run the interactive picker. It renders the menu to the console itself and
REM  prints ONLY the chosen "COMx" on stdout, which we capture here. An explicit
REM  port is forwarded so the picker can short-circuit; it then reads no input,
REM  so its stdin is closed and the YES prompt below still gets what is typed
REM  (or piped) to this script.
REM ----------------------------------------------------------------------------
set "PORT="
if defined PORTARG (
    for /f "usebackq delims=" %%P in (`powershell -NoProfile -ExecutionPolicy Bypass -File "%HERE%flash_esp32_menu.ps1" "%PORTARG%" ^<nul`) do set "PORT=%%P"
) else (
    for /f "usebackq delims=" %%P in (`powershell -NoProfile -ExecutionPolicy Bypass -File "%HERE%flash_esp32_menu.ps1" ""`) do set "PORT=%%P"
)

REM --- Picker cancelled (Esc) or found no ports -> nothing to flash. -----------
if not defined PORT (
    echo.
    echo  No port selected - nothing flashed.
    set "RC=1"
    goto finish
)

REM ============================================================================
REM  1. BACKUP (or the explicit, typed-out skip for a blank board)
REM ============================================================================
if "%NOBACKUP%"=="1" goto skip_backup

echo.
echo  Step 1: backing up the WHOLE flash of the unit on %PORT% before anything is written
echo  ----------------------------------------------
"%IDF_PY%" "%FLIGHTLOG%" backup --port %PORT%
set "RC=%ERRORLEVEL%"
if not "%RC%"=="0" (
    echo.
    echo  **** BACKUP FAILED ^(exit %RC%^) - NOTHING WAS FLASHED ****
    echo  The unit still holds its firmware, its settings and its flight log.
    echo  Fix the cause ^(port, cable, a serial monitor holding the port^) and run again.
    echo  Only a blank new board may skip the backup: flash_esp32.bat --no-backup
    goto finish
)
echo.
echo  Backup done. Commit the new docs\data\flight_logs\^<stamp^>\ folder printed above.
goto do_flash

:skip_backup
echo.
echo  --no-backup: the unit's flash will NOT be read before it is written.
echo  Its flight recorder and saved settings are kept by the flash ^(no erase^),
echo  but no copy of them is made. Only for a blank new board.
set "CONFIRM="
set /p "CONFIRM=  Type YES to flash without a backup: "
if not "!CONFIRM!"=="YES" (
    echo  Not confirmed - nothing flashed.
    set "RC=1"
    goto finish
)

:do_flash
if "%MODE%"=="build" goto build_flash

REM ============================================================================
REM  2a. FLASH THE RELEASED v1.68 FILES (default)
REM ============================================================================
echo.
echo  Step 2: checking the released v1.68 files against their evidence page
echo  ----------------------------------------------
call :check_sha "%REL%\bootloader.bin" %SHA_BOOT% || goto sha_failed
call :check_sha "%REL%\partition-table.bin" %SHA_PT% || goto sha_failed
call :check_sha "%REL%\LidarAGL.bin" %SHA_APP% || goto sha_failed

echo.
echo  Step 3: writing v1.68 to %PORT% ^(three regions, no erase^)
echo  ----------------------------------------------
REM  Offsets and flash settings from docs\data\builds\2026-12-17_v1.68\flash_args.
"%IDF_PY%" -m esptool --chip esp32s3 -p %PORT% -b 460800 --before default-reset --after hard-reset write-flash --flash-mode dio --flash-freq 80m --flash-size 4MB 0x0 "%REL%\bootloader.bin" 0x8000 "%REL%\partition-table.bin" 0x10000 "%REL%\LidarAGL.bin"
set "RC=%ERRORLEVEL%"
echo.
echo  ==== esptool exited with code %RC% ====
goto flash_result

:sha_failed
echo.
echo  **** A RELEASED FILE DOES NOT MATCH ITS SHA-256 - NOTHING FLASHED ****
echo  Re-copy docs\data\builds\2026-12-17_v1.68\ from git; never flash a file that does not match.
set "RC=1"
goto finish

REM ============================================================================
REM  2b. BUILD THIS TREE AND FLASH IT WITH idf.py (--build)
REM ============================================================================
:build_flash
echo.
echo  Step 2: building ^& flashing LidarAGL from this tree ^(FLIGHT build, DEMO_MODE=0^)  -^>  %PORT%
echo  Note: this image is built with sdkconfig.defaults, NOT the flown sdkconfig.
echo  ----------------------------------------------
powershell -NoProfile -ExecutionPolicy Bypass -Command ". 'C:\Espressif\tools\Microsoft.v6.0.1.PowerShell_profile.ps1' | Out-Null; $env:IDF_TOOLS_PATH='C:\Espressif\tools'; $env:IDF_PYTHON_ENV_PATH='C:\Espressif\tools\python\v6.0.1\venv'; idf.py -DDEMO_MODE=0 -p %PORT% flash; exit $LASTEXITCODE"
set "RC=%ERRORLEVEL%"
echo.
echo  ==== idf.py exited with code %RC% ====

:flash_result
if not "%RC%"=="0" (
    echo.
    echo  **** FLASH FAILED - THE UNIT STILL HOLDS ITS PREVIOUS FIRMWARE ****
    echo  ^(close the bench-sim / serial monitor first if you see a port-busy error^)
)

:finish
echo.
pause
REM  Propagate the real result: exiting 0 on a failed backup or flash would report
REM  stale firmware as freshly flashed - the one lie this script must never tell.
endlocal & exit /b %RC%

REM ----------------------------------------------------------------------------
REM  :check_sha FILE EXPECTED  -> errorlevel 0 when FILE's SHA-256 is EXPECTED.
REM ----------------------------------------------------------------------------
:check_sha
if not exist "%~1" (
    echo   MISSING  %~1
    exit /b 1
)
powershell -NoProfile -Command "if ((Get-FileHash -Algorithm SHA256 -LiteralPath '%~1').Hash -ne '%~2') { exit 1 }"
if errorlevel 1 (
    echo   MISMATCH %~nx1
    exit /b 1
)
echo   ok       %~nx1  %~2
exit /b 0
