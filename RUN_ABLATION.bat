@echo off
cd /d %~dp0
echo MBICE ablation run - do not close this window (minimize is fine)
powershell -NoProfile -Command "python run_ablation.py 2>&1 | Tee-Object -FilePath run_log_ablation.txt"
pause
