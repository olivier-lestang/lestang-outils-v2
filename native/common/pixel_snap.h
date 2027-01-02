/* Portable C++17 twin of the pure pixel-grid arithmetic in
   lib/core/pixel_snap.dart (lots 607/663). Flutter widgets and render objects
   remain in Dart; this header adds no binding and performs no I/O.
   SPDX-License-Identifier: MIT. */
#ifndef LESTANG_NATIVE_COMMON_PIXEL_SNAP_H
#define LESTANG_NATIVE_COMMON_PIXEL_SNAP_H

#include <cmath>

namespace lestang::pdf_render {

inline constexpr double kInkCenteredHeight = 1.125;

// Dart double.roundToDouble and std::round both choose the nearest integer,
// with halfway cases away from zero. Invalid ratios return the logical value
// untouched, exactly like the production helper.
inline double SnapPx(double logical, double device_pixel_ratio) noexcept {
  return device_pixel_ratio <= 0.0 || !std::isfinite(device_pixel_ratio)
             ? logical
             : std::round(logical * device_pixel_ratio) / device_pixel_ratio;
}

inline double SnappedInkHeight(double font_size,
                               double device_pixel_ratio) noexcept {
  return SnapPx(font_size * kInkCenteredHeight, device_pixel_ratio) / font_size;
}

inline double HairlineOf(double device_pixel_ratio) noexcept {
  return 1.0 / device_pixel_ratio;
}

}  // namespace lestang::pdf_render

#endif  // LESTANG_NATIVE_COMMON_PIXEL_SNAP_H
