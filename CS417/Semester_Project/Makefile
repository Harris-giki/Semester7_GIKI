# Build:  make            (or: make CXX=g++  on Linux)
# Test:   make test
# Bench:  make bench      (full experiment set, see bench/run_all.sh)
#
# macOS: Apple clang has no OpenMP, so we default to Homebrew GCC
# (brew install gcc). Linux: plain g++ works.

ifeq ($(shell uname),Darwin)
  CXX ?= g++-15
  ifeq ($(CXX),c++)
    CXX := g++-15
  endif
else
  CXX ?= g++
endif

# -ffp-contract=off stops the compiler fusing a*b+c into one FMA instruction
# in some loops but not others; that keeps serial and parallel results
# bit-identical, so any difference we see is a real bug.
CXXFLAGS = -std=c++17 -O3 -march=native -Wall -Wextra -fopenmp -ffp-contract=off -Iinclude

SRC = src/sequential.cpp src/openmp.cpp
HDR = include/matmul.hpp include/inputs.hpp

all: build/check build/bench

build/check: tests/check.cpp $(SRC) $(HDR)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(SRC) tests/check.cpp -o $@

build/bench: bench/bench.cpp $(SRC) $(HDR)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(SRC) bench/bench.cpp -o $@

test: build/check
	@mkdir -p results
	./build/check | tee results/correctness.txt

bench: build/bench
	sh bench/run_all.sh

clean:
	rm -rf build

.PHONY: all test bench clean
