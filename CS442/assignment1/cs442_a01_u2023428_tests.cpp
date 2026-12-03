//===----------------------------------------------------------------------===//
//
// cs442_a01_u2023428_tests.cpp
//
// Self contained test driver for the Robin Hood hash set. Deliberately free of
// any external testing framework so the submission builds with nothing but a
// C++17 compiler.
//
//===----------------------------------------------------------------------===//

#include <atomic>
#include <chrono>              // NOLINT
#include <condition_variable>  // NOLINT
#include <cstdio>
#include <cstdlib>
#include <mutex>  // NOLINT
#include <random>
#include <stdexcept>
#include <string>
#include <thread>  // NOLINT
#include <unordered_set>
#include <utility>
#include <vector>

#include "cs442_a01_u2023428_robin_hood_hash_set.h"

namespace {

using bustub::RobinHoodHash;
using bustub::RobinHoodHashSet;

int g_checks_run = 0;
int g_checks_failed = 0;

void Check(bool condition, const char *what, int line) {
  g_checks_run++;
  if (!condition) {
    g_checks_failed++;
    std::printf("    FAILED (line %d): %s\n", line, what);
  }
}

#define CHECK(cond, what) Check((cond), (what), __LINE__)

/** Releases a set of threads at the same instant so they genuinely overlap. */
class ThreadGate {
 public:
  explicit ThreadGate(size_t thread_count) : thread_count_(thread_count) {}

  void ArriveAndWait() {
    std::unique_lock<std::mutex> lock(mutex_);
    ready_++;
    if (ready_ == thread_count_) {
      ready_cv_.notify_one();
    }
    start_cv_.wait(lock, [this] { return started_; });
  }

  void WaitUntilReady() {
    std::unique_lock<std::mutex> lock(mutex_);
    ready_cv_.wait(lock, [this] { return ready_ == thread_count_; });
  }

  void Open() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      started_ = true;
    }
    start_cv_.notify_all();
  }

 private:
  const size_t thread_count_;
  size_t ready_{0};
  bool started_{false};
  std::mutex mutex_;
  std::condition_variable ready_cv_;
  std::condition_variable start_cv_;
};

/** Finds keys that all hash to the same home bucket, so collisions can be forced on purpose. */
auto FindKeysWithHomeBucket(size_t capacity, size_t home_bucket, size_t count) -> std::vector<int> {
  std::vector<int> keys;
  for (int key = 0; key < 10000 && keys.size() < count; key++) {
    if (RobinHoodHash<int>{}(key) % capacity == home_bucket) {
      keys.push_back(key);
    }
  }
  if (keys.size() != count) {
    throw std::runtime_error("could not find enough colliding keys");
  }
  return keys;
}

void BasicOperations() {
  RobinHoodHashSet<int> table(8);
  CHECK(table.Capacity() == 8, "capacity is reported");
  CHECK(table.BucketCount() == 8, "bucket count matches capacity");
  CHECK(table.Size() == 0, "a fresh table is empty");
  CHECK(table.LoadFactor() == 0.0, "a fresh table has no load");
  CHECK(!table.Contains(1), "nothing is present yet");

  CHECK(table.Insert(1), "first insert succeeds");
  CHECK(table.Insert(2), "second insert succeeds");
  CHECK(table.Insert(1), "re-inserting an existing key still reports success");
  CHECK(table.Contains(1) && table.Contains(2), "both keys are found");
  CHECK(table.Size() == 2, "a duplicate does not grow the table");
  CHECK(table.LoadFactor() == 0.25, "load factor is size over capacity");
}

void StringKeys() {
  RobinHoodHashSet<std::string> table(7);
  CHECK(table.Insert("BusTub"), "string insert succeeds");
  CHECK(table.Insert("CMU DB"), "string insert succeeds");
  CHECK(table.Insert("15-445"), "string insert succeeds");
  CHECK(table.Contains("BusTub") && table.Contains("CMU DB") && table.Contains("15-445"), "strings are found");
  CHECK(!table.Contains("missing"), "an absent string is not found");
  CHECK(table.Size() == 3, "three strings are stored");
}

void CapacityEdges() {
  bool threw = false;
  try {
    RobinHoodHashSet<int> zero(0);
  } catch (const std::invalid_argument &) {
    threw = true;
  }
  CHECK(threw, "a zero capacity is rejected");

  RobinHoodHashSet<int> table(1);
  CHECK(table.Insert(1), "the single bucket accepts a key");
  CHECK(table.Insert(1), "the same key is accepted again");
  CHECK(!table.Insert(2), "a full table rejects a new key");
  CHECK(table.Size() == 1, "the rejected key was not stored");
  CHECK(table.LoadFactor() == 1.0, "a full table is at full load");
}

void RobinHoodDisplacement() {
  RobinHoodHashSet<int> table(4);
  const auto colliding = FindKeysWithHomeBucket(4, 0, 3);
  const auto neighbour = FindKeysWithHomeBucket(4, 1, 1).front();

  CHECK(table.Insert(colliding[0]), "insert lands in its home bucket");
  CHECK(table.Insert(colliding[1]), "insert probes past the taken bucket");
  CHECK(table.Insert(neighbour), "insert yields to the richer resident");
  CHECK(table.Insert(colliding[2]), "the fourth insert displaces");

  // The incoming key has travelled further than the neighbour, so it takes the bucket.
  CHECK(table.GetBucket(colliding[2]) == 2, "the poorer key wins the earlier bucket");
  CHECK(table.GetBucket(neighbour) == 3, "the displaced key moves along");
  CHECK(table.GetBucket(99) == table.BucketCount(), "an absent key reports the bucket count");
  CHECK(table.Size() == 4, "every key is stored");
}

void FullTable() {
  RobinHoodHashSet<int> table(4);
  CHECK(table.Insert(0) && table.Insert(4) && table.Insert(1) && table.Insert(8), "four keys fill the table");
  CHECK(!table.Insert(12), "a fifth key is refused");
  CHECK(table.Size() == 4, "the refused key was not stored");
  CHECK(table.Contains(0) && table.Contains(4) && table.Contains(1) && table.Contains(8), "all four survive");
}

void ProbeDistance() {
  RobinHoodHashSet<int> table(4);
  const auto colliding = FindKeysWithHomeBucket(4, 0, 3);
  CHECK(table.MaxProbeDistance() == 0, "an empty table has no probe distance");

  table.Insert(colliding[0]);
  table.Insert(colliding[1]);
  table.Insert(colliding[2]);

  CHECK(table.GetBucket(colliding[0]) == 0, "first key sits at home");
  CHECK(table.GetBucket(colliding[1]) == 1, "second key sits one along");
  CHECK(table.GetBucket(colliding[2]) == 2, "third key sits two along");
  CHECK(table.MaxProbeDistance() == 2, "the furthest live key sets the maximum");
  CHECK(table.Remove(colliding[2]), "the furthest key is removed");
  CHECK(table.MaxProbeDistance() == 1, "tombstones do not count towards the maximum");
}

void Wraparound() {
  RobinHoodHashSet<int> table(8);
  const auto colliding = FindKeysWithHomeBucket(8, 6, 3);
  table.Insert(colliding[0]);
  table.Insert(colliding[1]);
  table.Insert(colliding[2]);
  CHECK(table.GetBucket(colliding[0]) == 6, "first key sits at home");
  CHECK(table.GetBucket(colliding[1]) == 7, "second key takes the last bucket");
  CHECK(table.GetBucket(colliding[2]) == 0, "probing wraps to the front");
  CHECK(table.Contains(colliding[2]), "the wrapped key is found again");
}

void TombstonesAreProbedThrough() {
  RobinHoodHashSet<int> table(8);
  const auto colliding = FindKeysWithHomeBucket(8, 6, 3);
  table.Insert(colliding[0]);
  table.Insert(colliding[1]);
  table.Insert(colliding[2]);

  CHECK(table.GetBucket(colliding[2]) == 0, "the third key wrapped to the front");
  CHECK(table.Remove(colliding[1]), "the middle key is removed");
  CHECK(!table.Contains(colliding[1]), "the removed key is gone");
  CHECK(table.Contains(colliding[2]), "lookup continues past the tombstone");
  CHECK(!table.Remove(colliding[1]), "removing twice reports failure");
  CHECK(table.Size() == 2, "two keys remain");
}

void TombstonesAreReused() {
  RobinHoodHashSet<int> table(8);
  const auto colliding = FindKeysWithHomeBucket(8, 6, 4);
  table.Insert(colliding[0]);
  table.Insert(colliding[1]);
  table.Insert(colliding[2]);
  CHECK(table.Remove(colliding[1]), "a hole is opened mid chain");
  CHECK(table.Insert(colliding[3]), "a new key reuses the hole");
  CHECK(table.GetBucket(colliding[3]) == 7, "the new key sits in the reused bucket");
  CHECK(table.Contains(colliding[3]) && table.Contains(colliding[2]), "the rest of the chain still resolves");
  CHECK(table.Size() == 3, "three keys are live");
}

void MoveSemantics() {
  RobinHoodHashSet<int> source(8);
  source.Insert(1);
  source.Insert(9);

  RobinHoodHashSet<int> moved(std::move(source));
  CHECK(moved.Capacity() == 8 && moved.Size() == 2, "the contents moved across");
  CHECK(moved.Contains(1) && moved.Contains(9), "the keys moved across");
  CHECK(source.Capacity() == 0 && source.Size() == 0, "the moved from table is empty");
  CHECK(!source.Insert(5) && !source.Remove(5), "the moved from table stays usable but holds nothing");
  CHECK(source.LoadFactor() == 0.0, "the moved from table has no load");
  CHECK(source.GetBucket(1) == source.Capacity(), "the moved from table finds nothing");
  source.Clear();

  RobinHoodHashSet<int> assigned(4);
  assigned.Insert(42);
  assigned = std::move(moved);
  CHECK(assigned.Capacity() == 8 && assigned.Size() == 2, "assignment replaced the old table");
  CHECK(assigned.Contains(1) && assigned.Contains(9), "the assigned keys are present");
  CHECK(!assigned.Contains(42), "the overwritten table's key is gone");
  CHECK(assigned.Insert(17) && assigned.Contains(17), "the assigned table still accepts keys");
  CHECK(assigned.Remove(1) && !assigned.Contains(1), "the assigned table still removes keys");
  CHECK(assigned.Size() == 2, "the size tracks the edits");
}

void Clearing() {
  RobinHoodHashSet<int> table(8);
  table.Insert(1);
  table.Insert(9);
  table.Remove(1);

  table.Clear();
  CHECK(table.Capacity() == 8, "clearing keeps the capacity");
  CHECK(table.Size() == 0 && table.LoadFactor() == 0.0, "clearing empties the table");
  CHECK(!table.Contains(1) && !table.Contains(9), "clearing drops live keys and tombstones");
  CHECK(table.Insert(17) && table.Contains(17), "the cleared table still works");

  RobinHoodHashSet<int> drained(4);
  RobinHoodHashSet<int> taker(std::move(drained));
  drained.Clear();
  CHECK(drained.Size() == 0 && drained.Capacity() == 0, "clearing a moved from table is safe");
}

void ConcurrentDuplicateInserts() {
  RobinHoodHashSet<int> table(64);
  constexpr int kThreads = 16;
  ThreadGate gate(kThreads);
  std::atomic<int> accepted{0};
  std::vector<std::thread> threads;

  for (int i = 0; i < kThreads; i++) {
    threads.emplace_back([&] {
      gate.ArriveAndWait();
      if (table.Insert(42)) {
        accepted.fetch_add(1);
      }
    });
  }
  gate.WaitUntilReady();
  gate.Open();
  for (auto &thread : threads) {
    thread.join();
  }

  CHECK(accepted.load() == kThreads, "every racing insert reports success");
  CHECK(table.Size() == 1, "only one entry exists afterwards");
  CHECK(table.Contains(42), "the key is present");
}

void ConcurrentInsertsAndLookups() {
  RobinHoodHashSet<int> table(512);
  constexpr int kWriters = 4;
  constexpr int kReaders = 4;
  constexpr int kPerWriter = 64;
  ThreadGate gate(kWriters + kReaders);
  std::atomic<int> accepted{0};
  std::vector<std::thread> threads;

  for (int writer = 0; writer < kWriters; writer++) {
    threads.emplace_back([&, writer] {
      gate.ArriveAndWait();
      for (int i = 0; i < kPerWriter; i++) {
        if (table.Insert(writer * kPerWriter + i)) {
          accepted.fetch_add(1);
        }
      }
    });
  }
  for (int reader = 0; reader < kReaders; reader++) {
    threads.emplace_back([&, reader] {
      gate.ArriveAndWait();
      for (int i = 0; i < kWriters * kPerWriter; i++) {
        // Writers run alongside, so an individual answer here is not predictable.
        (void)table.Contains((i + reader) % (kWriters * kPerWriter));
      }
    });
  }
  gate.WaitUntilReady();
  gate.Open();
  for (auto &thread : threads) {
    thread.join();
  }

  CHECK(accepted.load() == kWriters * kPerWriter, "no insert was lost");
  CHECK(table.Size() == static_cast<size_t>(kWriters * kPerWriter), "the size matches the inserts");
  bool all_found = true;
  for (int key = 0; key < kWriters * kPerWriter; key++) {
    all_found = all_found && table.Contains(key);
  }
  CHECK(all_found, "every inserted key is found afterwards");
}

void ConcurrentRemovals() {
  RobinHoodHashSet<int> table(128);
  constexpr int kKeys = 64;
  constexpr int kThreads = 8;
  for (int key = 0; key < kKeys; key++) {
    table.Insert(key);
  }

  ThreadGate gate(kThreads);
  std::atomic<int> removals{0};
  std::vector<std::thread> threads;
  for (int i = 0; i < kThreads; i++) {
    threads.emplace_back([&] {
      gate.ArriveAndWait();
      for (int key = 0; key < kKeys; key++) {
        if (table.Remove(key)) {
          removals.fetch_add(1);
        }
      }
    });
  }
  gate.WaitUntilReady();
  gate.Open();
  for (auto &thread : threads) {
    thread.join();
  }

  CHECK(removals.load() == kKeys, "each key is removed exactly once");
  CHECK(table.Size() == 0, "the table ends up empty");
}

void OverlappingOperations() {
  RobinHoodHashSet<int> table(64);
  constexpr int kThreads = 8;
  constexpr int kIterations = 500;
  ThreadGate gate(kThreads);
  std::atomic<int> finished{0};
  std::vector<std::thread> threads;

  for (int id = 0; id < kThreads; id++) {
    threads.emplace_back([&, id] {
      gate.ArriveAndWait();
      for (int i = 0; i < kIterations; i++) {
        const int key = (id * 17 + i) % 96;
        // Overlapping writers make each individual answer unpredictable.
        (void)table.Insert(key);
        (void)table.Contains((key + 1) % 96);
        (void)table.Remove((key + 32) % 96);
      }
      finished.fetch_add(1);
    });
  }
  gate.WaitUntilReady();
  gate.Open();
  for (auto &thread : threads) {
    thread.join();
  }

  // A deadlock or livelock would stop these joins from ever completing.
  CHECK(finished.load() == kThreads, "every thread made it through");
  CHECK(table.Size() <= table.Capacity(), "the table stayed coherent");
}

/** Cross checks the table against std::unordered_set over a long random operation mix. */
void RandomisedComparison() {
  std::mt19937 rng(20232428U);
  bool agreed = true;
  bool distances_agreed = true;

  for (int round = 0; round < 60; round++) {
    const size_t capacity = 1 + (rng() % 64);
    RobinHoodHashSet<int> table(capacity);
    std::unordered_set<int> reference;

    for (int op = 0; op < 400; op++) {
      const int key = static_cast<int>(rng() % 80);
      switch (rng() % 3) {
        case 0: {
          const bool inserted = table.Insert(key);
          if (reference.count(key) != 0) {
            agreed = agreed && inserted;
          } else if (reference.size() < capacity) {
            agreed = agreed && inserted;
            reference.insert(key);
          } else {
            agreed = agreed && !inserted;
          }
          break;
        }
        case 1:
          agreed = agreed && (table.Remove(key) == (reference.count(key) != 0));
          reference.erase(key);
          break;
        default:
          agreed = agreed && (table.Contains(key) == (reference.count(key) != 0));
          break;
      }
      agreed = agreed && (table.Size() == reference.size());
    }

    // Recompute every live key's distance from its home bucket and compare with the table.
    size_t widest = 0;
    for (int key : reference) {
      const size_t bucket = table.GetBucket(key);
      agreed = agreed && (bucket < capacity);
      const size_t home = RobinHoodHash<int>{}(key) % capacity;
      widest = std::max(widest, (bucket + capacity - home) % capacity);
    }
    distances_agreed = distances_agreed && (table.MaxProbeDistance() == widest);
  }

  CHECK(agreed, "the table agrees with std::unordered_set across random operations");
  CHECK(distances_agreed, "reported probe distances match recomputed ones");
}

/** Many threads inserting one key whose probe chain runs through tombstones. */
void ConcurrentDuplicatesAlongAChain() {
  bool exactly_one_added = true;
  for (int round = 0; round < 25; round++) {
    RobinHoodHashSet<int> table(32);
    for (int key = 0; key < 24; key++) {
      table.Insert(key);
    }
    for (int key = 0; key < 24; key += 3) {
      table.Remove(key);
    }
    const size_t before = table.Size();

    std::vector<std::thread> threads;
    for (int t = 0; t < 12; t++) {
      threads.emplace_back([&] {
        for (int rep = 0; rep < 50; rep++) {
          table.Insert(4242);
        }
      });
    }
    for (auto &thread : threads) {
      thread.join();
    }
    exactly_one_added = exactly_one_added && (table.Size() == before + 1) && table.Contains(4242);
  }
  CHECK(exactly_one_added, "racing duplicate inserts add exactly one entry");
}

/** Reports insertion scaling. This is a measurement, not a correctness check. */
void ReportInsertionScaling() {
  constexpr int kThreads = 2;
  constexpr int kPerThread = 100000;
  constexpr int kTotal = kThreads * kPerThread;
  constexpr int kTrials = 5;
  constexpr size_t kCapacity = 262144;

  if (std::thread::hardware_concurrency() < 2) {
    std::printf("    skipped, this machine reports fewer than two hardware threads\n");
    return;
  }

  int64_t sequential_us = 0;
  int64_t parallel_us = 0;

  for (int trial = 0; trial < kTrials; trial++) {
    RobinHoodHashSet<int> table(kCapacity);
    const auto started = std::chrono::steady_clock::now();
    for (int key = 0; key < kTotal; key++) {
      table.Insert(key);
    }
    const auto ended = std::chrono::steady_clock::now();
    sequential_us += std::chrono::duration_cast<std::chrono::microseconds>(ended - started).count();
  }

  for (int trial = 0; trial < kTrials; trial++) {
    RobinHoodHashSet<int> table(kCapacity);
    ThreadGate gate(kThreads);
    std::vector<std::thread> threads;
    for (int id = 0; id < kThreads; id++) {
      threads.emplace_back([&, id] {
        gate.ArriveAndWait();
        const int first = id * kPerThread;
        for (int key = first; key < first + kPerThread; key++) {
          table.Insert(key);
        }
      });
    }
    gate.WaitUntilReady();
    const auto started = std::chrono::steady_clock::now();
    gate.Open();
    for (auto &thread : threads) {
      thread.join();
    }
    const auto ended = std::chrono::steady_clock::now();
    parallel_us += std::chrono::duration_cast<std::chrono::microseconds>(ended - started).count();
  }

  std::printf("    sequential %lld us, parallel %lld us, speedup %.2fx\n", static_cast<long long>(sequential_us),
              static_cast<long long>(parallel_us),
              static_cast<double>(sequential_us) / static_cast<double>(parallel_us));
}

struct NamedTest {
  const char *name_;
  void (*run_)();
};

}  // namespace

auto main() -> int {
  const NamedTest tests[] = {
      {"basic operations", BasicOperations},
      {"string keys", StringKeys},
      {"capacity edges", CapacityEdges},
      {"robin hood displacement", RobinHoodDisplacement},
      {"full table", FullTable},
      {"probe distance", ProbeDistance},
      {"wraparound", Wraparound},
      {"tombstones are probed through", TombstonesAreProbedThrough},
      {"tombstones are reused", TombstonesAreReused},
      {"move semantics", MoveSemantics},
      {"clearing", Clearing},
      {"concurrent duplicate inserts", ConcurrentDuplicateInserts},
      {"concurrent inserts and lookups", ConcurrentInsertsAndLookups},
      {"concurrent removals", ConcurrentRemovals},
      {"overlapping operations", OverlappingOperations},
      {"randomised comparison", RandomisedComparison},
      {"concurrent duplicates along a chain", ConcurrentDuplicatesAlongAChain},
  };

  for (const auto &test : tests) {
    const int failed_before = g_checks_failed;
    std::printf("  %s\n", test.name_);
    test.run_();
    if (g_checks_failed != failed_before) {
      std::printf("    ^ this test reported failures\n");
    }
  }

  std::printf("  insertion scaling\n");
  ReportInsertionScaling();

  std::printf("\n%d checks run, %d failed\n", g_checks_run, g_checks_failed);
  return g_checks_failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
