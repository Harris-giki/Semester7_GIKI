#!/bin/sh
# Runs every experiment in the report. Run from engine/:  sh bench/run_all.sh
# Every case: 1 warm-up + 5 timed runs; medians and speedups in ../results/summary_*.csv
set -e
B=./build/bench
R=../results
mkdir -p $R
rm -f $R/raw_*.csv $R/summary_*.csv

# hardware + toolchain
{
  echo "date: $(date)"
  echo "os: $(uname -srm)"
  echo "cpu: $(sysctl -n machdep.cpu.brand_string 2>/dev/null || grep -m1 'model name' /proc/cpuinfo)"
  echo "logical cpus: $(sysctl -n hw.ncpu 2>/dev/null || nproc)"
  echo "performance cores: $(sysctl -n hw.perflevel0.physicalcpu 2>/dev/null)"
  echo "efficiency cores: $(sysctl -n hw.perflevel1.physicalcpu 2>/dev/null)"
  echo "P-core L2 (bytes): $(sysctl -n hw.perflevel0.l2cachesize 2>/dev/null)"
  echo "E-core L2 (bytes): $(sysctl -n hw.perflevel1.l2cachesize 2>/dev/null)"
  echo "L1d per core (bytes): $(sysctl -n hw.l1dcachesize 2>/dev/null)"
  echo "memory (bytes): $(sysctl -n hw.memsize 2>/dev/null)"
  echo "compiler: $(${CXX:-g++-15} --version | head -1)"
  echo "flags: -std=c++20 -O3 -march=native -fopenmp -pthread -ffp-contract=off"
} > $R/hardware.txt

run() { name=$1; shift; echo "== $name"; $B --exp=$name --raw=$R/raw_$name.csv --summary=$R/summary_$name.csv "$@"; }

# E1 main result: 2 sizes x (1,2,4,8,10) threads, serial vs design A vs design B
run E1 --worlds=256x128x256,512x256x512 --impls=serial,omp,pt --threads=1,2,4,8,10 \
       --scheds=static --chunks=16 --assigns=cyclic

# E2 design B: chunk size x assignment (the uncertain design choice)
run E2 --worlds=512x128x512 --impls=pt --threads=4,8 --chunks=4,8,16,32,64 --assigns=slab,cyclic

# E3 design A: static vs dynamic frontier schedule
run E3 --worlds=512x128x512 --impls=omp --threads=2,4,8,10 --scheds=static,dynamic

# E4 PDCRemainder-737: uneven partition (737 = 46*16+1), odd thread counts
run E4 --worlds=737x64x737 --seed=737 --impls=serial,omp,pt --threads=3,5,7,8 \
       --chunks=16 --assigns=slab,cyclic

# E5 light-source clustering on/off (why slab is imbalanced)
run E5a --worlds=512x128x512 --lit=1 --impls=pt --threads=8 --chunks=16 --assigns=slab,cyclic
run E5b --worlds=512x128x512 --lit=0 --impls=pt --threads=8 --chunks=16 --assigns=slab,cyclic

# E6 explosions (compute-bound kernel): 2 sizes of TNT cube
run E6a --worlds=256x96x256 --blast=8 --threads=1,2,4,8,10
run E6b --worlds=256x96x256 --blast=12 --threads=1,2,4,8,10

# E7 memory bandwidth ceiling
run E7 --stream=512 --threads=2,4,8,10

echo "done: results in $R"
