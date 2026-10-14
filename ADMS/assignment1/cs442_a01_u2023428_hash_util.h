//===----------------------------------------------------------------------===//
//
// cs442_a01_u2023428_hash_util.h
//
// Byte hashing helper used by the string specialisation of the set's default hasher.
//
// Derived from the BusTub project skeleton (Carnegie Mellon University Database
// Group, https://github.com/cmu-db/bustub), kept here so the submission builds
// on its own.
//
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>

namespace bustub {

using hash_t = std::size_t;

class HashUtil {
 public:
  static inline auto HashBytes(const char *bytes, size_t length) -> hash_t {
    // https://github.com/greenplum-db/gpos/blob/b53c1acd6285de94044ff91fbee91589543feba1/libgpos/src/utils.cpp#L126
    hash_t hash = length;
    for (size_t i = 0; i < length; ++i) {
      hash = ((hash << 5) ^ (hash >> 27)) ^ static_cast<int8_t>(bytes[i]);
    }
    return hash;
  }
};

}  // namespace bustub
