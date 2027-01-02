/* Portable C++17 twin of lib/render_worker/respawn_policy.dart (lots 218/658).
   The production Dart policy remains the reference; this header adds no binding.
   SPDX-License-Identifier: MIT.

   Time and durations are signed microseconds from an arbitrary epoch. As with
   the Dart clock, callers supply the timestamps; no system clock is read here.
   Differences between supplied timestamps must fit in std::int64_t. */
#ifndef LESTANG_NATIVE_COMMON_RESPAWN_POLICY_H
#define LESTANG_NATIVE_COMMON_RESPAWN_POLICY_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>

namespace lestang::sandbox {

using RespawnTime = std::int64_t;

inline constexpr RespawnTime kRespawnMicrosPerSecond = 1000000;
inline constexpr RespawnTime kRespawnWindowDefault =
    10 * 60 * kRespawnMicrosPerSecond;
inline constexpr RespawnTime kRespawnGiveUpWait =
    365 * 24 * 60 * 60 * kRespawnMicrosPerSecond;
inline constexpr std::array<RespawnTime, 5> kRespawnBackoffSteps{
    1 * kRespawnMicrosPerSecond, 2 * kRespawnMicrosPerSecond,
    4 * kRespawnMicrosPerSecond, 8 * kRespawnMicrosPerSecond,
    30 * kRespawnMicrosPerSecond};

// One mutable, manually driven clock. Incidents stay in insertion order, just
// as in the Dart Queue: even out-of-order caller timestamps are not sorted.
class RespawnPolicy {
 public:
  explicit RespawnPolicy(
      RespawnTime window = kRespawnWindowDefault,
      std::int64_t max_incidents = 5) noexcept
      : window_(window), max_incidents_(max_incidents) {}

  RespawnTime window() const noexcept { return window_; }
  std::int64_t max_incidents() const noexcept { return max_incidents_; }
  bool gave_up() const noexcept { return gave_up_; }

  std::size_t IncidentCount(RespawnTime now) noexcept {
    Prune(now);
    return incidents_.size();
  }

  void RecordIncident(RespawnTime now) {
    Prune(now);
    incidents_.push_back(now);
    const auto count = static_cast<std::uint64_t>(incidents_.size());
    if (max_incidents_ < 0 ||
        count > static_cast<std::uint64_t>(max_incidents_)) {
      gave_up_ = true;
    }
  }

  RespawnTime WaitBeforeNextSpawn(RespawnTime now) noexcept {
    Prune(now);
    if (gave_up_) return kRespawnGiveUpWait;
    if (incidents_.empty()) return 0;

    const std::size_t count = incidents_.size();
    const RespawnTime backoff =
        count < kRespawnBackoffSteps.size()
            ? kRespawnBackoffSteps[count - 1]
            : kRespawnBackoffSteps.back();
    const RespawnTime elapsed = now - incidents_.back();
    return backoff > elapsed ? backoff - elapsed : 0;
  }

 private:
  void Prune(RespawnTime now) noexcept {
    // The boundary is strict in Dart: an incident exactly one window old is
    // still relevant and leaves only when its age is greater than the window.
    while (!incidents_.empty() && now - incidents_.front() > window_) {
      incidents_.pop_front();
    }
  }

  RespawnTime window_;
  std::int64_t max_incidents_;
  std::deque<RespawnTime> incidents_;
  bool gave_up_ = false;
};

}  // namespace lestang::sandbox

#endif  // LESTANG_NATIVE_COMMON_RESPAWN_POLICY_H
