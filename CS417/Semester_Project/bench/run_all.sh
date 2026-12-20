#!/usr/bin/env sh
# Runs every experiment used in the report and writes results/*.csv.
# Takes roughly 14 minutes on an Apple M4. Plug the laptop in and close
# other apps first: background load shows up as outliers.
set -eu
cd "$(dirname "$0")/.."
B=./build/bench
mkdir -p results
rm -f results/raw_*.csv results/summary_*.csv

# Hardware + toolchain details for the report.
{
    echo "date: $(date)"
    echo "os: $(uname -srm)"
    if [ "$(uname)" = Darwin ]; then
        echo "cpu: $(sysctl -n machdep.cpu.brand_string)"
        echo "logical cpus: $(sysctl -n hw.ncpu)"
        echo "performance cores: $(sysctl -n hw.perflevel0.physicalcpu 2>/dev/null || echo ?)"
        echo "efficiency cores: $(sysctl -n hw.perflevel1.physicalcpu 2>/dev/null || echo ?)"
        echo "P-core L2 (bytes): $(sysctl -n hw.perflevel0.l2cachesize 2>/dev/null || echo ?)"
        echo "E-core L2 (bytes): $(sysctl -n hw.perflevel1.l2cachesize 2>/dev/null || echo ?)"
        echo "L1d per core (bytes): $(sysctl -n hw.l1dcachesize)"
        echo "memory (bytes): $(sysctl -n hw.memsize)"
    else
        lscpu
        free -b
    fi
    echo "compiler: $(${CXX:-g++-15} --version 2>/dev/null | head -1 || g++ --version | head -1)"
    echo "flags: -std=c++17 -O3 -march=native -fopenmp -ffp-contract=off"
} > results/hardware.txt
cat results/hardware.txt

echo "== E4: tile size sweep (10 threads, dynamic) - run first, it picks T for E1-E3 =="
$B --label=tiles --sizes=2048,4096 --threads=10 --reps=5 \
   --strategies=tiled --schedules=dynamic --tiles=16,32,64,128,256,512 \
   --raw=results/raw_tiles.csv --summary=results/summary_tiles.csv

sleep 30  # let the chip cool down between experiments

echo "== E1: main matrix (2 sizes x 3 thread counts x 2 strategies x 2 schedules) =="
$B --label=main --sizes=2048,4096 --threads=2,4,10 --reps=5 \
   --strategies=rows,tiled --schedules=static,dynamic --tiles=128 \
   --raw=results/raw_main.csv --summary=results/summary_main.csv

sleep 30
echo "== E2: uneven partition PDCRemainder-737 =="
$B --label=PDCRemainder-737 --sizes=737 --threads=2,4,10 --reps=7 \
   --strategies=rows,tiled --schedules=static,dynamic --tiles=32,128 \
   --raw=results/raw_737.csv --summary=results/summary_737.csv

sleep 30
echo "== E3: thread scaling 1..10 at n=2048 =="
$B --label=scaling --sizes=2048 --threads=1,2,3,4,5,6,7,8,9,10 --reps=5 \
   --strategies=rows,tiled --schedules=static,dynamic --tiles=128 \
   --raw=results/raw_scaling.csv --summary=results/summary_scaling.csv

sleep 30
echo "== E5: naive i-j-k vs i-k-j serial (loop order only, no threads) =="
$B --label=naive --sizes=1024,2048 --reps=3 --naive --strategies= \
   --raw=results/raw_naive.csv --summary=results/summary_naive.csv

sleep 30
echo "== E6: one thread at n = 737 (is the tiled speedup from threads or from tiling?) =="
$B --label=single-737 --sizes=737 --threads=1 --reps=7 \
   --strategies=rows,tiled --schedules=static --tiles=32,128 \
   --raw=results/raw_single737.csv --summary=results/summary_single737.csv

echo "done: results/summary_*.csv"
