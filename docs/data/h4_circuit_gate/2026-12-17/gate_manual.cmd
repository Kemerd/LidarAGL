@echo off
rem H4 workaround evidence: (1) the post-route circuit gate of gy_pcm5102 by hand, on the routed board H2 left
rem (pcb/gy_pcm5102/kicad/gy_pcm5102.kicad_pcb), because the pipeline stops at step 2 and never reaches step 12;
rem (2) the step-2 circuit gate of esp32s3_supermini by hand, because its pipeline stops at step 1 (CUR-01).
setlocal
set "LR=C:\Users\Donny\AppData\Roaming\Nihil\legacy-root"
set "W=L:\Dev\LidarAGL\.claude\worktrees\h4"
set "PYTHONUTF8=1"
set "PYTHONHASHSEED=0"
set "PYTHONPATH=%LR%\pcb\tools;%LR%\cad;%LR%\sim\twin\tools;%LR%\sim\circuit\tools"
set "HIL_CIRCUIT_BIN=C:\Users\Donny\AppData\Local\Programs\Nihil-Dev\.tmp\build\engine-clang\circuit\hil_circuit_run.exe"
set "KPY=C:\Program Files\KiCad\10.0\bin\python.exe"
echo === copper_from_pcb gy_pcm5102
"%KPY%" -I -X utf8 "%LR%\sim\circuit\tools\copper_from_pcb.py" "%W%\pcb\gy_pcm5102\kicad\gy_pcm5102.kicad_pcb" --netlist "%W%\.tmp\post_gy\gy_pcm5102_netlist.json"
echo copper exit %ERRORLEVEL%
echo === circuit_gate gy_pcm5102 post-route
"%KPY%" -X utf8 "%LR%\sim\circuit\tools\circuit_gate.py" "%W%\.tmp\post_gy\gy_pcm5102_netlist.json" --board-dir "%W%\.tmp\post_gy" --mode full
echo gate gy exit %ERRORLEVEL%
echo === circuit_gate esp32s3_supermini pre-route
"%KPY%" -X utf8 "%LR%\sim\circuit\tools\circuit_gate.py" "%W%\.tmp\nl\esp32s3_supermini\esp32s3_supermini_netlist.json" --board-dir "%W%\.tmp\gate_s3" --mode full
echo gate s3 exit %ERRORLEVEL%
exit /b 0
