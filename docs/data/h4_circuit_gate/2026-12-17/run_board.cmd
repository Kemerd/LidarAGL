@echo off
rem H4 workaround (Nihil bug filed): run one board's OWN generator (its __main__) through Nihil's pipeline, because
rem `nihil gate pcb <board>` resolves a board that .nihil/boards.json lists under a system to the system's generator.
rem The environment mirrors the CLI's boardRunRequest/pipelineEnv (dist/cli/nihil.cjs): the legacy-root pipeline
rem folders on PYTHONPATH, KiCad's CLI and site folder, and the shipped circuit runner.
rem Usage: run_board.cmd <generator.py> [pipeline args...]
setlocal
set "LR=C:\Users\Donny\AppData\Roaming\Nihil\legacy-root"
set "PYTHONUTF8=1"
set "PYTHONHASHSEED=0"
set "PYTHONDONTWRITEBYTECODE=1"
set "PYTHONPATH=%LR%\pcb\tools;%LR%\cad;%LR%\sim\twin\tools;%LR%\sim\circuit\tools"
set "HIL_KICAD_CLI=C:\Program Files\KiCad\10.0\bin\kicad-cli.exe"
set "HIL_KICAD_SITE=L:\Tools\kicad_site"
set "HIL_CIRCUIT_BIN=C:\Users\Donny\AppData\Local\Programs\Nihil-Dev\.tmp\build\engine-clang\circuit\hil_circuit_run.exe"
set "NIHIL_PROJECT=L:\Dev\LidarAGL\.claude\worktrees\h4"
set "MPLCONFIGDIR=C:\Users\Donny\AppData\Roaming\Nihil\cache\matplotlib"
set "HIL_ASSEMBLY_CACHE=C:\Users\Donny\AppData\Roaming\Nihil\cache\assembly_footprints.json"
cd /d "%~dp1"
"C:\Program Files\KiCad\10.0\bin\python.exe" -X utf8 -c "import os, sys, runpy; s = os.path.abspath(sys.argv[1]); sys.argv = [s] + sys.argv[2:]; sys.path[0:1] = [os.path.dirname(s)] + [p for p in os.environ.get('PYTHONPATH', '').split(os.pathsep) if p]; runpy.run_path(s, run_name='__main__')" %*
exit /b %ERRORLEVEL%
