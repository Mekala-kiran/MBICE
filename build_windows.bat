@echo off
REM Only needed if the prebuilt bin\*.exe do not run.
REM Requires MinGW-w64 g++ on PATH (e.g. MSYS2 UCRT64:  pacman -S mingw-w64-ucrt-x86_64-gcc)
if not exist bin mkdir bin
for %%s in (abic engine delia_sc gstats) do g++ -O2 -std=c++17 -static -o bin\%%s.exe src\%%s.cpp -lpsapi
echo Built. Now run:  python run_windows.py --selftest
