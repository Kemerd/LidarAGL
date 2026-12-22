@echo off
REM ============================================================================
REM  flash_esp32.bat  -  Back up, then install LidarAGL v1.70 on an ESP32-S3.
REM
REM  v1.70 puts TWO programs on the box (D-089,
REM  firmware\esp32s3_lidaragl_updater\DESIGN.md): the USB-drive updater in
REM  'factory' and the flight program in 'ota_0'. A cable install writes five
REM  files, and this script writes all five or nothing:
REM
REM      0x0       bootloader.bin         the UPDATER project's bootloader
REM      0x8000    partition-table.bin    the v1.70 table
REM      0x10000   LidarAGL_updater.bin   factory: the updater
REM      0x220000  ota_data_initial.bin   otadata, blank: first boot selects ota_0
REM      0xA0000   LidarAGL.bin           ota_0: the flight program
REM
REM  ORDER, ALWAYS:
REM    1. CHECK. The release folder docs\data\builds\2026-12-22_v1.70\ must hold
REM       SHA256SUMS listing every one of the five files, each must match, and
REM       flash_args must be the set above (tools\release\make_release.py verify).
REM       A missing SHA256SUMS, an unlisted file or one wrong byte: nothing is
REM       read from or written to the unit.
REM    2. BACKUP. The whole flash of the unit is read (one esptool session,
REM       tools\flightlog\flightlog.py backup) into
REM       docs\data\flight_logs\<YYYY-MM-DD_HHMMSS>\ : the image, the decoded
REM       flight recorder, the saved settings and the firmware it held (either
REM       layout). If the backup fails, NOTHING is flashed. Reading reboots the
REM       unit (harmless on the ground).
REM    3. CHECK AGAIN, then WRITE the five files in one esptool session. The
REM       flash is NEVER erased: nvs at 0x9000 (settings, learned ground) is not
REM       touched. On a unit that still has the v1.69 layout, the flight program
REM       and otadata land inside the old app slot and the first 8 KB of the old
REM       recorder ring (0x220000-0x222000); the rest of the old ring stays
REM       readable at 0x222000 on. That is why step 2 comes first.
REM
REM  Why released files and not `idf.py flash`:
REM    `idf.py flash` in the flight project writes the flight project's own
REM    bootloader and puts LidarAGL.bin in the first app slot, which in v1.70 is
REM    'factory', over the updater. It cannot install this layout. The released
REM    set is also the image its evidence page describes.
REM
REM  Usage:
REM    flash_esp32.bat                 -> port picker, check, backup, install v1.70
REM    flash_esp32.bat COM7            -> same on COM7, no picker
REM    flash_esp32.bat --build [COM7]  -> build BOTH projects from this tree
REM                                       (flight: the v1.70 release sdkconfig;
REM                                       updater: a fresh one from its
REM                                       sdkconfig.defaults), assemble them into
REM                                       a checked set with make_release.py,
REM                                       then back up and install that set
REM                                       exactly as above. A failed build or a
REM                                       refused set flashes nothing.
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
REM    -DDEMO_MODE=0 is ALWAYS passed to the flight build. The flag is a sticky
REM    CMake cache entry: once anyone runs `idf.py -DDEMO_MODE=1 build`, later
REM    plain builds keep producing DEMO images. A demo image on the AIRCRAFT
REM    drops ARM_FT to 50 ft and self-arms its AGL scaling - phantom callouts at
REM    wrong heights. make_release.py refuses a -DEMO image as a second guard.
REM
REM  Power (B-PWR-03): the harness 5 V and the PC's USB are NEVER connected at
REM  the same time. Unplug the cockpit cable before the USB-C cable goes in.
REM ============================================================================
setlocal enabledelayedexpansion

REM --- Where this script lives (captured before any SHIFT moves %0). ---------
set "HERE=%~dp0"
cd /d "%HERE%"
for %%R in ("%HERE%..\..") do set "ROOT=%%~fR"

REM --- The ESP-IDF venv Python: it has esptool 5.x and pyserial. ------------
set "IDF_PY=C:\Espressif\tools\python\v6.0.1\venv\Scripts\python.exe"
set "FLIGHTLOG=%ROOT%\tools\flightlog\flightlog.py"
set "MKREL=%ROOT%\tools\release\make_release.py"

REM --- The released v1.70 set. Its hashes live in its own SHA256SUMS, never in
REM --- this script: make_release.py verify reads and checks them. -------------
set "REL=%ROOT%\docs\data\builds\2026-12-22_v1.70"

REM --- The --build path's flight configuration: the v1.70 release sdkconfig
REM --- (the flown v1.65 one plus the layout, rollback and boot-record lines). -
set "FLIGHTCFG=%ROOT%\docs\data\flown_config\2026-12-22_v1.70\sdkconfig.v1.70"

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

REM ============================================================================
REM  0. THE SET TO INSTALL: the released folder, or (--build) a fresh build of
REM     both projects assembled into a checked set under .tmp\flash_build\.
REM ============================================================================
if "%MODE%"=="build" goto build_set
set "SET=%REL%"
goto check_set

:build_set
REM  A new folder per run, so an old build can never be flashed by mistake.
for /f "usebackq delims=" %%T in (`powershell -NoProfile -Command "Get-Date -Format yyyyMMdd_HHmmss"`) do set "STAMP=%%T"
set "BOUT=%ROOT%\.tmp\flash_build\%STAMP%"
set "SET=%BOUT%\release"
echo.
echo  Step 0: building BOTH programs from this tree into %BOUT%
echo  ----------------------------------------------
REM  Neither build may use a project's own git-ignored sdkconfig: ESP-IDF
REM  prefers it to sdkconfig.defaults, and a stale one builds a bootloader
REM  without app rollback or a boot record at another address (make_release.py
REM  refuses such a pair, but it is better not to build it). So:
REM    - the flight program is built from the v1.70 release configuration,
REM      copied into its build folder as that build's own sdkconfig, with light
REM      sleep off (D-070) and DEMO_MODE off;
REM    - the updater is built from a fresh sdkconfig in its build folder, which
REM      ESP-IDF creates from the updater's sdkconfig.defaults.
if not exist "%FLIGHTCFG%" (
    echo.
    echo  **** NO v1.70 FLIGHT CONFIGURATION AT %FLIGHTCFG% - NOTHING WAS BUILT, READ OR FLASHED ****
    set "RC=1"
    goto finish
)
mkdir "%BOUT%\flight" "%BOUT%\updater" 2>nul
copy /y "%FLIGHTCFG%" "%BOUT%\flight\sdkconfig" >nul
if errorlevel 1 (
    echo.
    echo  **** COULD NOT COPY THE FLIGHT CONFIGURATION INTO %BOUT%\flight - NOTHING FLASHED ****
    set "RC=1"
    goto finish
)
echo  - flight program ^(FLIGHT build, DEMO_MODE=0, SLEEP_MODE_ENABLE=0, v1.70 sdkconfig^)
powershell -NoProfile -ExecutionPolicy Bypass -Command ". 'C:\Espressif\tools\Microsoft.v6.0.1.PowerShell_profile.ps1' | Out-Null; $env:IDF_TOOLS_PATH='C:\Espressif\tools'; $env:IDF_PYTHON_ENV_PATH='C:\Espressif\tools\python\v6.0.1\venv'; Set-Location -LiteralPath '%HERE%'; idf.py -B '%BOUT%\flight' -D 'SDKCONFIG=%BOUT%\flight\sdkconfig' -DDEMO_MODE=0 -DSLEEP_MODE_ENABLE=0 build; exit $LASTEXITCODE"
set "RC=%ERRORLEVEL%"
if not "%RC%"=="0" (
    echo.
    echo  **** FLIGHT BUILD FAILED ^(exit %RC%^) - NOTHING WAS READ OR FLASHED ****
    goto finish
)
echo  - USB-drive updater
powershell -NoProfile -ExecutionPolicy Bypass -Command ". 'C:\Espressif\tools\Microsoft.v6.0.1.PowerShell_profile.ps1' | Out-Null; $env:IDF_TOOLS_PATH='C:\Espressif\tools'; $env:IDF_PYTHON_ENV_PATH='C:\Espressif\tools\python\v6.0.1\venv'; Set-Location -LiteralPath '%ROOT%\firmware\esp32s3_lidaragl_updater'; idf.py -B '%BOUT%\updater' -D 'SDKCONFIG=%BOUT%\updater\sdkconfig' build; exit $LASTEXITCODE"
set "RC=%ERRORLEVEL%"
if not "%RC%"=="0" (
    echo.
    echo  **** UPDATER BUILD FAILED ^(exit %RC%^) - NOTHING WAS READ OR FLASHED ****
    echo  The v1.70 layout cannot be installed without the updater.
    goto finish
)
REM  The same assembly and checks as a release: project names, one partition
REM  table shared by both, every file in its slot, no DEMO image, and both
REM  builds configured with app rollback and the shared boot-record area. A set
REM  without the updater cannot come out of this: make_release.py needs both
REM  build folders and writes all five files or none.
"%IDF_PY%" "%MKREL%" build --flight-build "%BOUT%\flight" --updater-build "%BOUT%\updater" --version from-image --out "%SET%"
set "RC=%ERRORLEVEL%"
if not "%RC%"=="0" (
    echo.
    echo  **** THE BUILT SET WAS REFUSED ^(exit %RC%^) - NOTHING WAS READ OR FLASHED ****
    goto finish
)

REM ============================================================================
REM  1. CHECK THE SET before the unit is touched at all
REM ============================================================================
:check_set
echo.
echo  Step 1: checking %SET% against its SHA256SUMS
echo  ----------------------------------------------
"%IDF_PY%" "%MKREL%" verify "%SET%"
set "RC=%ERRORLEVEL%"
if not "%RC%"=="0" goto set_failed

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
REM  2. BACKUP (or the explicit, typed-out skip for a blank board)
REM ============================================================================
if "%NOBACKUP%"=="1" goto skip_backup

echo.
echo  Step 2: backing up the WHOLE flash of the unit on %PORT% before anything is written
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
echo  Its saved settings are kept by the flash ^(no erase^), but no copy of them
echo  or of its flight recorder is made. Only for a blank new board.
set "CONFIRM="
set /p "CONFIRM=  Type YES to flash without a backup: "
if not "!CONFIRM!"=="YES" (
    echo  Not confirmed - nothing flashed.
    set "RC=1"
    goto finish
)

REM ============================================================================
REM  3. CHECK AGAIN, then WRITE THE FIVE FILES (one esptool session, no erase)
REM ============================================================================
:do_flash
echo.
echo  Step 3: checking the set once more, right before writing
echo  ----------------------------------------------
"%IDF_PY%" "%MKREL%" verify "%SET%"
set "RC=%ERRORLEVEL%"
if not "%RC%"=="0" goto set_failed

echo.
echo  Step 4: writing the v1.70 set to %PORT% ^(five regions, no erase^)
echo  ----------------------------------------------
REM  Offsets and flash settings: the set's flash_args, which verify has just
REM  confirmed is exactly this list (DESIGN.md, "Flash layout").
"%IDF_PY%" -m esptool --chip esp32s3 -p %PORT% -b 460800 --before default-reset --after hard-reset write-flash --flash-mode dio --flash-freq 80m --flash-size 4MB 0x0 "%SET%\bootloader.bin" 0x8000 "%SET%\partition-table.bin" 0x10000 "%SET%\LidarAGL_updater.bin" 0x220000 "%SET%\ota_data_initial.bin" 0xA0000 "%SET%\LidarAGL.bin"
set "RC=%ERRORLEVEL%"
echo.
echo  ==== esptool exited with code %RC% ====
if not "%RC%"=="0" (
    echo.
    echo  **** FLASH FAILED - THE UNIT MAY HOLD A HALF-WRITTEN SET ****
    echo  Run flash_esp32.bat again: a complete write fixes it. Close the bench sim
    echo  or a serial monitor first if you saw a port-busy error. Nothing was erased,
    echo  so the saved settings are still on the unit.
    goto finish
)
echo.
echo  Installed. The unit restarts into the updater, which selects the flight
echo  program and restarts into it ^(first boot after a cable install^).
echo  Check the boot banner on a serial monitor, then unplug USB-C before the
echo  harness supply goes back on ^(B-PWR-03^).
goto finish

:set_failed
echo.
echo  **** THE SET DID NOT CHECK OUT ^(exit %RC%^) - NOTHING WAS FLASHED ****
echo  The release folder needs SHA256SUMS listing bootloader.bin, partition-table.bin,
echo  LidarAGL_updater.bin, ota_data_initial.bin and LidarAGL.bin, each matching.
echo  Re-copy the folder from git; never flash a file that does not match.

:finish
echo.
pause
REM  Propagate the real result: exiting 0 on a failed check, backup or flash
REM  would report stale firmware as freshly flashed - the one lie this script
REM  must never tell.
endlocal & exit /b %RC%
