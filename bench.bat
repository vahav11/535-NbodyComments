@echo off
REM ==========================================================
REM  COMP 535 benchmarks (Windows). Run from the build folder:
REM      cd build
REM      ..\bench.bat
REM  Every run adds one line to results.csv in this folder.
REM  Close other heavy programs first. Takes a few minutes.
REM ==========================================================
set EXE=Release\N-body.exe
set ARGS=-n 5000 -headless -steps 200 -ckpt 0
echo This PC has %NUMBER_OF_PROCESSORS% logical processors.

echo.
echo === Baseline: v1 (original sequential), 1 process, 1 thread ===
mpiexec -genv OMP_NUM_THREADS 1 -n 1 %EXE% -v 1 %ARGS%

echo.
echo === MPI only: v8, 1 thread per process ===
mpiexec -genv OMP_NUM_THREADS 1 -n 1 %EXE% -v 8 %ARGS%
mpiexec -genv OMP_NUM_THREADS 1 -n 2 %EXE% -v 8 %ARGS%
mpiexec -genv OMP_NUM_THREADS 1 -n 4 %EXE% -v 8 %ARGS%
mpiexec -genv OMP_NUM_THREADS 1 -n 8 %EXE% -v 8 %ARGS%

echo.
echo === OpenMP only: v8, 1 process ===
mpiexec -genv OMP_NUM_THREADS 4 -n 1 %EXE% -v 8 %ARGS%
mpiexec -genv OMP_NUM_THREADS 8 -n 1 %EXE% -v 8 %ARGS%

echo.
echo === Hybrid: 4 processes x 2 threads ===
mpiexec -genv OMP_NUM_THREADS 2 -n 4 %EXE% -v 8 %ARGS%

echo.
echo === Checkpoint cost: 4 processes, saving every 100 steps ===
mpiexec -genv OMP_NUM_THREADS 1 -n 4 %EXE% -v 8 -n 5000 -headless -steps 200 -ckpt 100

echo.
echo Done. Send results.csv to Claude:
type results.csv
