//===----------------------------------------------------------------------===//
//
// cs442_a01_u2023428_robin_hood_hash_set.h
//
// A fixed capacity, concurrent hash set using Robin Hood open addressing.
//
// Interface derived from the BusTub project skeleton (Carnegie Mellon University
// Database Group, https://github.com/cmu-db/bustub).
//
//===----------------------------------------------------------------------===//

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>         // NOLINT
#include <shared_mutex>  // NOLINT
#include <string>
#include <utility>

#include "cs442_a01_u2023428_hash_util.h"

namespace bustub {

/** Avalanches a deterministic key value so power-of-two capacities use entropy from every hash bit. */
inline auto MixRobinHoodHash(uint64_t hash) -> size_t {
  hash ^= hash >> 33U;
  hash *= 0xff51afd7ed558ccdULL;
  hash ^= hash >> 33U;
  hash *= 0xc4ceb9fe1a85ec53ULL;
  return hash ^ (hash >> 33U);
}

/** Deterministic key hash for supported types; strings hash their bytes through HashUtil before mixing. */
template <typename KeyType>
struct RobinHoodHash;

template <>
struct RobinHoodHash<int> {
  auto operator()(int key) const -> size_t {
    return static_cast<size_t>(static_cast<uint64_t>(static_cast<int64_t>(key)) * 0x9e3779b97f4a7c15ULL);
  }
};

template <>
struct RobinHoodHash<int64_t> {
  auto operator()(int64_t key) const -> size_t {
    return static_cast<size_t>(static_cast<uint64_t>(key) * 0x9e3779b97f4a7c15ULL);
  }
};

template <>
struct RobinHoodHash<std::string> {
  auto operator()(const std::string &key) const -> size_t {
    return MixRobinHoodHash(HashUtil::HashBytes(key.data(), key.size()));
  }
};

/** The three states a bucket can be in. Only kHoldsLiveKey counts towards the table's size. */
enum class BucketState : uint8_t { kNeverWritten = 0, kHoldsLiveKey = 1, kTombstoned = 2 };

/**
 * One latch guarding a contiguous run of buckets, paired with the number of live keys whose home
 * bucket falls inside that run. Keeping a tally per stripe means Size() never becomes a single
 * cache line that every writer has to fight over, and the alignment stops neighbouring stripes from
 * landing on one line and bouncing against each other for no reason.
 */
struct alignas(64) RobinHoodStripe {
  std::shared_mutex latch_;
  std::atomic<size_t> live_key_count_{0};
};

/** A fixed-capacity, concurrent hash set using Robin Hood open addressing. */
template <typename KeyType, typename Hash = RobinHoodHash<KeyType>, typename KeyEqual = std::equal_to<KeyType>>
class RobinHoodHashSet {
 public:
  explicit RobinHoodHashSet(size_t capacity, Hash hasher = Hash{}, KeyEqual key_equal = KeyEqual{});

  RobinHoodHashSet() = delete;
  RobinHoodHashSet(const RobinHoodHashSet &) = delete;
  auto operator=(const RobinHoodHashSet &) -> RobinHoodHashSet & = delete;

  RobinHoodHashSet(RobinHoodHashSet &&other) noexcept;
  auto operator=(RobinHoodHashSet &&other) noexcept -> RobinHoodHashSet &;

  /** @return true when a key is inserted or an existing equal key is replaced, false when full. */
  auto Insert(const KeyType &key) -> bool;
  /** @return true if key was present and was marked deleted. */
  auto Remove(const KeyType &key) -> bool;
  void Clear();

  auto Contains(const KeyType &key) const -> bool;
  auto GetBucket(const KeyType &key) const -> size_t;
  auto Size() const -> size_t;
  auto Capacity() const -> size_t;
  auto BucketCount() const -> size_t { return Capacity(); }
  auto LoadFactor() const -> double;
  auto MaxProbeDistance() const -> size_t;

 private:
  /**
   * A single slot of the fixed-size table.
   *
   * The probe distance is kept as a 32 bit field rather than a size_t purely to keep this struct
   * small: probing reads several consecutive buckets, so the number of cache lines a probe spans is
   * what a lookup actually pays for. No table can hold more than 2^32 buckets in practice, and a
   * probe distance is always smaller than the capacity.
   */
  struct Bucket {
    KeyType stored_key_;
    uint32_t steps_from_home_{0};
    BucketState state_{BucketState::kNeverWritten};
  };

  /** Upper bound on how many latches a table allocates, so huge tables do not allocate one per bucket. */
  static constexpr size_t STRIPE_COUNT_CEILING = 1024;
  /** Lower bound on stripe width, so tiny tables do not pay for a latch that guards a single bucket. */
  static constexpr size_t NARROWEST_STRIPE = 8;

  auto HomeBucketIndexFor(const KeyType &key) const -> size_t;
  auto NextBucketIndexAfter(size_t bucket_index) const -> size_t;
  auto StripeIndexForBucket(size_t bucket_index) const -> size_t;
  auto FindBucketHoldingLiveKey(const KeyType &key) const -> size_t;
  void AdoptContentsOf(RobinHoodHashSet &&other) noexcept;

  std::unique_ptr<Bucket[]> buckets_;
  std::unique_ptr<RobinHoodStripe[]> stripes_;
  size_t bucket_count_{0};
  size_t buckets_per_stripe_{0};
  size_t stripe_count_{0};
  Hash hash_of_key_{};
  KeyEqual keys_are_equal_{};
};

}  // namespace bustub
