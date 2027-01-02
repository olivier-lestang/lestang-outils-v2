/* Portable C++17 twin of the pure machine-profile helpers in
   lib/core/machine_profile.dart (lots 231/242/244/609/610/665).
   No process, UI or file I/O crosses this header; the Dart production file
   stays unchanged. SPDX-License-Identifier: MIT. */
#ifndef LESTANG_NATIVE_COMMON_MACHINE_PROFILE_H
#define LESTANG_NATIVE_COMMON_MACHINE_PROFILE_H

#include <cmath>
#include <cstdint>
#include <optional>

namespace lestang::profile {

enum class MachineTier { low, standard, high };

inline MachineTier MachineTierOf(std::optional<std::int64_t> ram_mb,
                                 std::int64_t cores) {
  if (ram_mb.has_value() && *ram_mb < 4 * 1024) {
    return MachineTier::low;
  }
  if (cores > 0 && cores <= 2) return MachineTier::low;
  if (ram_mb.has_value() && *ram_mb >= 16 * 1024) {
    return MachineTier::high;
  }
  if (cores >= 8) return MachineTier::high;
  return MachineTier::standard;
}

inline std::int64_t TileBudgetFor(std::optional<std::int64_t> ram_mb) {
  if (!ram_mb.has_value()) return 96 * 1024 * 1024;
  if (*ram_mb >= 12 * 1024) return 256 * 1024 * 1024;
  if (*ram_mb >= 6 * 1024) return 128 * 1024 * 1024;
  return 64 * 1024 * 1024;
}

struct PowerBudgets {
  std::int64_t pool_size;
  std::int64_t tile_budget_bytes;
  bool prefetch;

  bool operator==(const PowerBudgets& other) const {
    return pool_size == other.pool_size &&
           tile_budget_bytes == other.tile_budget_bytes &&
           prefetch == other.prefetch;
  }
};

inline PowerBudgets BudgetsFor(MachineTier tier,
                               std::optional<std::int64_t> ram_mb,
                               std::int64_t pool_size) {
  const std::int64_t tile = TileBudgetFor(ram_mb);
  switch (tier) {
    case MachineTier::low:
      return PowerBudgets{pool_size > 2 ? 2 : pool_size, tile, false};
    case MachineTier::standard:
    case MachineTier::high:
      return PowerBudgets{pool_size, tile, true};
  }
  return PowerBudgets{pool_size, tile, true};
}

// A null optional keeps the corresponding field, exactly like copyWith.
inline PowerBudgets CopyBudgetsWith(
    const PowerBudgets& base, std::optional<std::int64_t> pool_size,
    std::optional<std::int64_t> tile_budget_bytes,
    std::optional<bool> prefetch) {
  return PowerBudgets{
      pool_size.value_or(base.pool_size),
      tile_budget_bytes.value_or(base.tile_budget_bytes),
      prefetch.value_or(base.prefetch),
  };
}

inline constexpr std::int64_t kOverviewTilePixels = 4 * 1024 * 1024;

inline double OverviewScaleOf(double disp_w, double disp_h, double scale,
                              std::int64_t budget_pixels) {
  const double pixels = disp_w * disp_h;
  if (pixels <= 0 || budget_pixels <= 0 || scale <= 0) return scale;
  if (pixels * scale * scale <= static_cast<double>(budget_pixels)) {
    return scale;
  }
  const double fit = std::sqrt(static_cast<double>(budget_pixels) / pixels);
  return fit < scale ? fit : scale;
}

inline std::int64_t TileBudgetUnderPressure(
    std::int64_t budget, std::optional<std::int64_t> available_bytes,
    std::optional<std::int64_t> total_bytes) {
  if (!available_bytes.has_value() || !total_bytes.has_value() ||
      *total_bytes <= 0) {
    return budget;
  }
  if (*available_bytes < 1024 * 1024 * 1024) {
    constexpr std::int64_t floor = 32 * 1024 * 1024;
    return budget < floor ? budget : floor;
  }
  const double load =
      1 - static_cast<double>(*available_bytes) /
              static_cast<double>(*total_bytes);
  if (load > 0.9) return budget / 2;
  return budget;
}

}  // namespace lestang::profile

#endif  // LESTANG_NATIVE_COMMON_MACHINE_PROFILE_H
