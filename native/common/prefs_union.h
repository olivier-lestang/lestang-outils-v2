/* Portable C++17 twin of the pure preference-union helpers in
   lib/core/prefs_union.dart (lots 267/664). UnionMap models the insertion
   order and unique keys of a Dart Map; the vector itself performs no I/O.
   SPDX-License-Identifier: MIT. */
#ifndef LESTANG_NATIVE_COMMON_PREFS_UNION_H
#define LESTANG_NATIVE_COMMON_PREFS_UNION_H

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

namespace lestang::prefs {

inline constexpr const char* kUnionPrefix = "flutter.";

template <typename T>
struct UnionEntry {
  std::string key;
  T value;
};

template <typename T>
bool operator==(const UnionEntry<T>& left, const UnionEntry<T>& right) {
  return left.key == right.key && left.value == right.value;
}

template <typename T>
using UnionMap = std::vector<UnionEntry<T>>;

// A null optional removes the key, exactly like a null Dart value. Any
// engaged value replaces in place or appends a new key at the end.
template <typename T>
UnionMap<T> ApplyUnionChange(const UnionMap<T>& disk, const std::string& key,
                             const std::optional<T>& value) {
  UnionMap<T> out = disk;
  auto existing = std::find_if(out.begin(), out.end(), [&](const auto& entry) {
    return entry.key == key;
  });
  if (!value.has_value()) {
    if (existing != out.end()) out.erase(existing);
    return out;
  }
  if (existing != out.end()) {
    existing->value = *value;
  } else {
    out.push_back(UnionEntry<T>{key, *value});
  }
  return out;
}

// Clear removes only the exact flutter. prefix and preserves survivor order.
template <typename T>
UnionMap<T> ApplyUnionClear(const UnionMap<T>& disk) {
  UnionMap<T> out;
  out.reserve(disk.size());
  for (const auto& entry : disk) {
    if (entry.key.rfind(kUnionPrefix, 0) != 0) out.push_back(entry);
  }
  return out;
}

}  // namespace lestang::prefs

#endif  // LESTANG_NATIVE_COMMON_PREFS_UNION_H
