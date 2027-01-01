/* Portable worker timeout policy twin of lib/render_worker/worker_timeouts.dart.
   SPDX-License-Identifier: MIT.

   Lot 656 keeps the Dart production policy unchanged while the native twin
   pins the size-aware open/crypt clock and its cap. */
#ifndef LESTANG_NATIVE_COMMON_WORKER_TIMEOUTS_H
#define LESTANG_NATIVE_COMMON_WORKER_TIMEOUTS_H

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <string_view>

namespace lestang::sandbox {

inline constexpr std::chrono::seconds kRequestTimeoutDefault{70};
inline constexpr std::chrono::seconds kCryptOpenTimeoutBase{70};
inline constexpr std::int64_t kCryptOpenBytesPerSecond = 1024 * 1024;
inline constexpr std::chrono::seconds kCryptOpenTimeoutCap{10 * 60};

// Only the exact open command rides the size-aware clock. Negative sizes
// clamp to zero, each whole MiB buys one second, and the cap wins above 530
// MiB. The division is nonnegative, so C++ and Dart truncation agree.
inline std::chrono::seconds RequestTimeoutOf(
    std::string_view cmd, std::int64_t file_bytes = 0) {
  if (cmd != "open") return kRequestTimeoutDefault;
  const std::int64_t bytes = std::max<std::int64_t>(file_bytes, 0);
  const std::int64_t base = kCryptOpenTimeoutBase.count();
  const std::int64_t cap = kCryptOpenTimeoutCap.count();
  const std::int64_t seconds = base + bytes / kCryptOpenBytesPerSecond;
  return std::chrono::seconds(std::min(seconds, cap));
}

}  // namespace lestang::sandbox

#endif  // LESTANG_NATIVE_COMMON_WORKER_TIMEOUTS_H
