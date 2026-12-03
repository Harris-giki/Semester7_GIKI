# CS442 – Advanced Database Management Systems

- Assignment 01 (`assignment1`): a fixed capacity, concurrent hash set using Robin Hood open addressing.
- Assignment 02 (`assignment2`): in progress.
- `slides/`: lecture slides (CMU 15-445/645 Database Systems, Fall 2025, which the course follows).

Course textbook: *Database System Concepts*, 7th ed. (Silberschatz, Korth, Sudarshan). Not included here, since it is copyrighted.

Build and run the assignment's tests:

```
cd CS442/assignment1
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/cs442_a01_u2023428_tests
```
