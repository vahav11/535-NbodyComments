#!/bin/sh
# COMP 535 benchmarks (Linux VM). Run from the build folder:   cd build && sh ../bench.sh
# Every run adds one line to results.csv in this folder.
#
# IMPORTANT: OpenMPI pins each process to ONE core by default, so OpenMP threads
# inside a process all fight over that one core and get no speedup.
# "--bind-to none" turns that off. (This is the "MPI breaks OpenMP" problem.)
EXE=./N-body
N=5000
STEPS=200
ARGS="-n $N -headless -steps $STEPS -ckpt 0"
MPI="mpirun --bind-to none -x OMP_NUM_THREADS"

echo "=== Baseline: v1 (original sequential), 1 process, 1 thread ==="
export OMP_NUM_THREADS=1
$MPI -np 1 $EXE -v 1 $ARGS

echo "=== MPI only: v8, 1 thread per process ==="
for P in 1 2 4 8; do $MPI -np $P $EXE -v 8 $ARGS; done

echo "=== OpenMP only: v8, 1 process ==="
for T in 2 4 8; do OMP_NUM_THREADS=$T $MPI -np 1 $EXE -v 8 $ARGS; done

echo "=== Hybrid: 2 processes x 4 threads ==="
OMP_NUM_THREADS=4 $MPI -np 2 $EXE -v 8 $ARGS

echo "=== Checkpoint cost: 4 processes, saving every 100 steps ==="
OMP_NUM_THREADS=1 $MPI -np 4 $EXE -v 8 -n $N -headless -steps $STEPS -ckpt 100

echo "Done:"; cat results.csv
