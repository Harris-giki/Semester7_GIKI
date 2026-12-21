# BlockBrawl engine
#   make            build build/check and build/bench
#   make test       correctness tests -> ../results/correctness.txt
#   make bench      all timing experiments (bench/run_all.sh) -> ../results/*.csv
#   make wasm       WebAssembly build for the game -> ../game/public/engine/
#
# macOS: Apple clang has no OpenMP, so we default to Homebrew GCC (brew install gcc).
# Linux: make CXX=g++

ifeq ($(shell uname),Darwin)
  CXX ?= g++-15
  ifeq ($(CXX),c++)
    CXX := g++-15
  endif
else
  CXX ?= g++
endif

# -ffp-contract=off: no FMA fusion, so the explosion ray maths is bit-identical between
# serial, OpenMP and the WebAssembly build.
CXXFLAGS = -std=c++20 -O3 -march=native -Wall -Wextra -fopenmp -pthread -ffp-contract=off -Iinclude

SRC = src/world.cpp src/light_serial.cpp src/light_omp.cpp src/light_pthreads.cpp src/explode.cpp
HDR = include/vx/world.hpp include/vx/light.hpp include/vx/explode.hpp src/light_common.hpp

all: build/check build/bench

build/check: tests/check.cpp $(SRC) $(HDR)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(SRC) tests/check.cpp -o $@

build/bench: bench/bench.cpp $(SRC) $(HDR)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(SRC) bench/bench.cpp -o $@

test: build/check
	@mkdir -p ../results
	./build/check | tee ../results/correctness.txt

bench: build/bench
	sh bench/run_all.sh

# ---- WebAssembly (emscripten). OpenMP is not available there: serial + pthreads only. ----
WASM_SRC = src/world.cpp src/light_serial.cpp src/light_pthreads.cpp src/explode.cpp wasm/api.cpp
WASM_OUT = ../game/public/engine
EMFLAGS = -std=c++20 -O3 -ffp-contract=off -Iinclude -pthread \
  -sMODULARIZE=1 -sEXPORT_ES6=1 -sEXPORT_NAME=createEngine -sENVIRONMENT=web,worker \
  -sALLOW_MEMORY_GROWTH=0 -sINITIAL_MEMORY=256MB \
  -sPTHREAD_POOL_SIZE=8 -sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAPU32 \
  -sEXPORTED_FUNCTIONS=@wasm/exports.txt

wasm: $(WASM_SRC) $(HDR) wasm/exports.txt
	@mkdir -p $(WASM_OUT)
	em++ $(EMFLAGS) $(WASM_SRC) -o $(WASM_OUT)/engine.mjs
	$(MAKE) wasm-st

# single-threaded fallback for browsers without cross-origin isolation (no SharedArrayBuffer)
EMFLAGS_ST = -std=c++20 -O3 -ffp-contract=off -Iinclude \
  -sMODULARIZE=1 -sEXPORT_ES6=1 -sEXPORT_NAME=createEngine -sENVIRONMENT=web,worker \
  -sALLOW_MEMORY_GROWTH=0 -sINITIAL_MEMORY=256MB -sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAPU32 \
  -sEXPORTED_FUNCTIONS=@wasm/exports.txt

wasm-st: $(WASM_SRC) $(HDR) wasm/exports.txt
	@mkdir -p $(WASM_OUT)
	em++ $(EMFLAGS_ST) src/world.cpp src/light_serial.cpp src/explode.cpp wasm/api.cpp -o $(WASM_OUT)/engine-st.mjs

clean:
	rm -rf build

.PHONY: all test bench wasm wasm-st clean
