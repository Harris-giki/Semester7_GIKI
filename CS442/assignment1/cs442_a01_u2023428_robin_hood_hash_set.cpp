//===----------------------------------------------------------------------===//
//
// cs442_a01_u2023428_robin_hood_hash_set.cpp
//
// Implementation of the fixed capacity, concurrent Robin Hood hash set.
//
// Interface derived from the BusTub project skeleton (Carnegie Mellon University
// Database Group, https://github.com/cmu-db/bustub).
//
//===----------------------------------------------------------------------===//

#include "cs442_a01_u2023428_robin_hood_hash_set.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>  // NOLINT
#include <utility>

namespace bustub {

namespace {

/**
 * Tracks the run of stripe latches an in-flight probe has collected.
 *
 * A probe walks buckets forward, so the stripes it needs arrive in ascending order and the window
 * only ever grows at its far end. Taking latches in that one direction is what keeps the wait-for
 * graph free of cycles. The single acquisition that cannot honour the ordering is the wrap from the
 * last stripe back to stripe zero, so that one is attempted without blocking. A refusal there is
 * reported to the caller, which drops the whole window and walks again from the start, and because
 * nothing has been written at that point the restart costs only the reads it repeats.
 */
class AscendingStripeWindow {
 public:
  AscendingStripeWindow(RobinHoodStripe *stripes, size_t stripe_count, bool writing)
      : stripes_(stripes), stripe_count_(stripe_count), writing_(writing) {}

  AscendingStripeWindow(const AscendingStripeWindow &) = delete;
  AscendingStripeWindow(AscendingStripeWindow &&) = delete;
  auto operator=(const AscendingStripeWindow &) -> AscendingStripeWindow & = delete;
  auto operator=(AscendingStripeWindow &&) -> AscendingStripeWindow & = delete;

  ~AscendingStripeWindow() { ReleaseEverything(); }

  /** @return false when covering this stripe would mean waiting out of order; the caller must restart. */
  auto GrowToCover(size_t stripe_index) -> bool {
    while (!AlreadyCovers(stripe_index)) {
      const size_t frontier = held_count_ == 0 ? stripe_index : (first_held_ + held_count_) % stripe_count_;

      if (held_count_ != 0 && frontier < first_held_) {
        if (!AttemptAcquire(frontier)) {
          return false;
        }
      } else {
        Acquire(frontier);
      }

      if (held_count_ == 0) {
        first_held_ = frontier;
      }
      held_count_++;
    }
    return true;
  }

  void ReleaseEverything() {
    for (size_t offset = 0; offset < held_count_; offset++) {
      Release((first_held_ + offset) % stripe_count_);
    }
    held_count_ = 0;
  }

 private:
  auto AlreadyCovers(size_t stripe_index) const -> bool {
    if (held_count_ == 0) {
      return false;
    }
    return (stripe_index + stripe_count_ - first_held_) % stripe_count_ < held_count_;
  }

  void Acquire(size_t stripe_index) {
    if (writing_) {
      stripes_[stripe_index].latch_.lock();
    } else {
      stripes_[stripe_index].latch_.lock_shared();
    }
  }

  auto AttemptAcquire(size_t stripe_index) -> bool {
    return writing_ ? stripes_[stripe_index].latch_.try_lock() : stripes_[stripe_index].latch_.try_lock_shared();
  }

  void Release(size_t stripe_index) {
    if (writing_) {
      stripes_[stripe_index].latch_.unlock();
    } else {
      stripes_[stripe_index].latch_.unlock_shared();
    }
  }

  RobinHoodStripe *stripes_;
  size_t stripe_count_;
  bool writing_;
  size_t first_held_{0};
  size_t held_count_{0};
};

}  // namespace

template <typename KeyType, typename Hash, typename KeyEqual>
RobinHoodHashSet<KeyType, Hash, KeyEqual>::RobinHoodHashSet(size_t capacity, Hash hasher, KeyEqual key_equal)
    : hash_of_key_(std::move(hasher)), keys_are_equal_(std::move(key_equal)) {
  if (capacity == 0) {
    throw std::invalid_argument("RobinHoodHashSet cannot be built with a capacity of zero.");
  }

  bucket_count_ = capacity;
  buckets_ = std::make_unique<Bucket[]>(capacity);

  // Wide tables get a bounded number of latches; narrow ones get latches that cover several buckets
  // each, since a latch per bucket would cost far more than the contention it removes.
  const size_t even_share = (capacity + STRIPE_COUNT_CEILING - 1) / STRIPE_COUNT_CEILING;
  buckets_per_stripe_ = std::max(even_share, NARROWEST_STRIPE);
  stripe_count_ = (capacity + buckets_per_stripe_ - 1) / buckets_per_stripe_;
  stripes_ = std::make_unique<RobinHoodStripe[]>(stripe_count_);
}

template <typename KeyType, typename Hash, typename KeyEqual>
RobinHoodHashSet<KeyType, Hash, KeyEqual>::RobinHoodHashSet(RobinHoodHashSet &&other) noexcept {
  AdoptContentsOf(std::move(other));
}

template <typename KeyType, typename Hash, typename KeyEqual>
auto RobinHoodHashSet<KeyType, Hash, KeyEqual>::operator=(RobinHoodHashSet &&other) noexcept -> RobinHoodHashSet & {
  if (this != &other) {
    AdoptContentsOf(std::move(other));
  }
  return *this;
}

/** Takes over another table's storage and leaves that table empty but still usable. */
template <typename KeyType, typename Hash, typename KeyEqual>
void RobinHoodHashSet<KeyType, Hash, KeyEqual>::AdoptContentsOf(RobinHoodHashSet &&other) noexcept {
  buckets_ = std::move(other.buckets_);
  stripes_ = std::move(other.stripes_);
  bucket_count_ = other.bucket_count_;
  buckets_per_stripe_ = other.buckets_per_stripe_;
  stripe_count_ = other.stripe_count_;
  hash_of_key_ = std::move(other.hash_of_key_);
  keys_are_equal_ = std::move(other.keys_are_equal_);

  other.bucket_count_ = 0;
  other.buckets_per_stripe_ = 0;
  other.stripe_count_ = 0;
}

template <typename KeyType, typename Hash, typename KeyEqual>
auto RobinHoodHashSet<KeyType, Hash, KeyEqual>::Insert(const KeyType &key) -> bool {
  if (bucket_count_ == 0) {
    return false;
  }
  const size_t home_bucket = HomeBucketIndexFor(key);

  while (true) {
    AscendingStripeWindow window(stripes_.get(), stripe_count_, true);
    size_t probe = home_bucket;
    bool restart_needed = false;
    bool key_is_already_live = false;
    bool chain_has_room = false;

    // First pass reads only. It decides whether the key is already here and, on the way, latches
    // every stripe the displacement below is allowed to touch.
    for (size_t step = 0; step < bucket_count_; step++) {
      if (!window.GrowToCover(StripeIndexForBucket(probe))) {
        restart_needed = true;
        break;
      }

      const Bucket &bucket = buckets_[probe];
      if (bucket.state_ == BucketState::kHoldsLiveKey) {
        if (keys_are_equal_(bucket.stored_key_, key)) {
          key_is_already_live = true;
          break;
        }
      } else {
        chain_has_room = true;
        if (bucket.state_ == BucketState::kNeverWritten) {
          break;
        }
      }

      probe = NextBucketIndexAfter(probe);
    }

    if (restart_needed) {
      window.ReleaseEverything();
      std::this_thread::yield();
      continue;
    }
    if (key_is_already_live) {
      return true;
    }
    if (!chain_has_room) {
      return false;
    }

    // Second pass writes. Carry the key forward and hand the bucket to whichever of the two has
    // travelled further from its home, then keep carrying the one that lost the comparison.
    KeyType carried_key = key;
    uint32_t carried_steps = 0;
    size_t cursor = home_bucket;

    while (buckets_[cursor].state_ == BucketState::kHoldsLiveKey) {
      Bucket &resident = buckets_[cursor];
      if (resident.steps_from_home_ < carried_steps) {
        std::swap(resident.stored_key_, carried_key);
        std::swap(resident.steps_from_home_, carried_steps);
      }
      cursor = NextBucketIndexAfter(cursor);
      carried_steps++;
    }

    Bucket &landing_spot = buckets_[cursor];
    landing_spot.stored_key_ = std::move(carried_key);
    landing_spot.steps_from_home_ = carried_steps;
    landing_spot.state_ = BucketState::kHoldsLiveKey;
    stripes_[StripeIndexForBucket(home_bucket)].live_key_count_.fetch_add(1, std::memory_order_relaxed);
    return true;
  }
}

template <typename KeyType, typename Hash, typename KeyEqual>
auto RobinHoodHashSet<KeyType, Hash, KeyEqual>::Remove(const KeyType &key) -> bool {
  if (bucket_count_ == 0) {
    return false;
  }
  const size_t home_bucket = HomeBucketIndexFor(key);

  while (true) {
    AscendingStripeWindow window(stripes_.get(), stripe_count_, true);
    size_t probe = home_bucket;
    bool restart_needed = false;

    for (size_t step = 0; step < bucket_count_; step++) {
      if (!window.GrowToCover(StripeIndexForBucket(probe))) {
        restart_needed = true;
        break;
      }

      Bucket &bucket = buckets_[probe];
      if (bucket.state_ == BucketState::kNeverWritten) {
        return false;
      }

      if (bucket.state_ == BucketState::kHoldsLiveKey && keys_are_equal_(bucket.stored_key_, key)) {
        bucket.stored_key_ = KeyType{};
        bucket.steps_from_home_ = 0;
        bucket.state_ = BucketState::kTombstoned;
        stripes_[StripeIndexForBucket(home_bucket)].live_key_count_.fetch_sub(1, std::memory_order_relaxed);
        return true;
      }

      probe = NextBucketIndexAfter(probe);
    }

    if (!restart_needed) {
      return false;
    }
    window.ReleaseEverything();
    std::this_thread::yield();
  }
}

template <typename KeyType, typename Hash, typename KeyEqual>
void RobinHoodHashSet<KeyType, Hash, KeyEqual>::Clear() {
  if (bucket_count_ == 0) {
    return;
  }

  for (size_t stripe = 0; stripe < stripe_count_; stripe++) {
    stripes_[stripe].latch_.lock();
  }

  for (size_t index = 0; index < bucket_count_; index++) {
    buckets_[index].stored_key_ = KeyType{};
    buckets_[index].steps_from_home_ = 0;
    buckets_[index].state_ = BucketState::kNeverWritten;
  }

  for (size_t stripe = stripe_count_; stripe > 0; stripe--) {
    stripes_[stripe - 1].live_key_count_.store(0, std::memory_order_relaxed);
    stripes_[stripe - 1].latch_.unlock();
  }
}

template <typename KeyType, typename Hash, typename KeyEqual>
auto RobinHoodHashSet<KeyType, Hash, KeyEqual>::Contains(const KeyType &key) const -> bool {
  return FindBucketHoldingLiveKey(key) != bucket_count_;
}

template <typename KeyType, typename Hash, typename KeyEqual>
auto RobinHoodHashSet<KeyType, Hash, KeyEqual>::GetBucket(const KeyType &key) const -> size_t {
  return FindBucketHoldingLiveKey(key);
}

/** Walks the probe chain of key and reports where it lives, or bucket_count_ when it does not. */
template <typename KeyType, typename Hash, typename KeyEqual>
auto RobinHoodHashSet<KeyType, Hash, KeyEqual>::FindBucketHoldingLiveKey(const KeyType &key) const -> size_t {
  if (bucket_count_ == 0) {
    return 0;
  }
  const size_t home_bucket = HomeBucketIndexFor(key);

  while (true) {
    AscendingStripeWindow window(stripes_.get(), stripe_count_, false);
    size_t probe = home_bucket;
    bool restart_needed = false;

    for (size_t step = 0; step < bucket_count_; step++) {
      if (!window.GrowToCover(StripeIndexForBucket(probe))) {
        restart_needed = true;
        break;
      }

      const Bucket &bucket = buckets_[probe];
      // Tombstones are stepped over; a bucket that was never written ends the chain for good.
      if (bucket.state_ == BucketState::kNeverWritten) {
        return bucket_count_;
      }
      if (bucket.state_ == BucketState::kHoldsLiveKey && keys_are_equal_(bucket.stored_key_, key)) {
        return probe;
      }

      probe = NextBucketIndexAfter(probe);
    }

    if (!restart_needed) {
      return bucket_count_;
    }
    window.ReleaseEverything();
    std::this_thread::yield();
  }
}

template <typename KeyType, typename Hash, typename KeyEqual>
auto RobinHoodHashSet<KeyType, Hash, KeyEqual>::Size() const -> size_t {
  size_t running_total = 0;
  for (size_t stripe = 0; stripe < stripe_count_; stripe++) {
    running_total += stripes_[stripe].live_key_count_.load(std::memory_order_relaxed);
  }
  return running_total;
}

template <typename KeyType, typename Hash, typename KeyEqual>
auto RobinHoodHashSet<KeyType, Hash, KeyEqual>::Capacity() const -> size_t {
  return bucket_count_;
}

template <typename KeyType, typename Hash, typename KeyEqual>
auto RobinHoodHashSet<KeyType, Hash, KeyEqual>::LoadFactor() const -> double {
  if (bucket_count_ == 0) {
    return 0.0;
  }
  return static_cast<double>(Size()) / static_cast<double>(bucket_count_);
}

template <typename KeyType, typename Hash, typename KeyEqual>
auto RobinHoodHashSet<KeyType, Hash, KeyEqual>::MaxProbeDistance() const -> size_t {
  if (bucket_count_ == 0) {
    return 0;
  }

  for (size_t stripe = 0; stripe < stripe_count_; stripe++) {
    stripes_[stripe].latch_.lock_shared();
  }

  size_t furthest_travelled = 0;
  for (size_t index = 0; index < bucket_count_; index++) {
    const Bucket &bucket = buckets_[index];
    if (bucket.state_ == BucketState::kHoldsLiveKey) {
      furthest_travelled = std::max(furthest_travelled, static_cast<size_t>(bucket.steps_from_home_));
    }
  }

  for (size_t stripe = stripe_count_; stripe > 0; stripe--) {
    stripes_[stripe - 1].latch_.unlock_shared();
  }
  return furthest_travelled;
}

template <typename KeyType, typename Hash, typename KeyEqual>
auto RobinHoodHashSet<KeyType, Hash, KeyEqual>::HomeBucketIndexFor(const KeyType &key) const -> size_t {
  return hash_of_key_(key) % bucket_count_;
}

template <typename KeyType, typename Hash, typename KeyEqual>
auto RobinHoodHashSet<KeyType, Hash, KeyEqual>::NextBucketIndexAfter(size_t bucket_index) const -> size_t {
  const size_t stepped = bucket_index + 1;
  return stepped == bucket_count_ ? 0 : stepped;
}

template <typename KeyType, typename Hash, typename KeyEqual>
auto RobinHoodHashSet<KeyType, Hash, KeyEqual>::StripeIndexForBucket(size_t bucket_index) const -> size_t {
  return bucket_index / buckets_per_stripe_;
}

template class RobinHoodHashSet<int>;
template class RobinHoodHashSet<int64_t>;
template class RobinHoodHashSet<std::string>;

}  // namespace bustub
