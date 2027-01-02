/* Portable C++17 twin of lib/pdf_editor/model/signature_status.dart (lot 660).
   The production Dart maps and glue remain the reference; this header adds no
   binding. SPDX-License-Identifier: MIT. */
#ifndef LESTANG_NATIVE_COMMON_SIGNATURE_STATUS_H
#define LESTANG_NATIVE_COMMON_SIGNATURE_STATUS_H

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>
#include <vector>

namespace lestang::pdf_editor {

using ByteRange = std::vector<std::int64_t>;

enum class SignatureStatus : std::uint8_t {
  kNone = 0,
  kValid = 1,
  kPartial = 2,
};

// The four integers stay normalized before they cross the native boundary.
// Malformed lengths remain representable so the twin can answer false instead
// of letting the dynamic Dart glue index a short list.
inline bool ByteRangeCoversAll(const ByteRange& range,
                               std::int64_t file_bytes) noexcept {
  if (range.size() != 4 || range[0] != 0) return false;

  const std::int64_t left = range[2];
  const std::int64_t right = range[3];
  constexpr auto kMin = std::numeric_limits<std::int64_t>::min();
  constexpr auto kMax = std::numeric_limits<std::int64_t>::max();
  // Refuse an overflow before adding. In particular, a wrapped sum must never
  // become equal to an opposite-signed file size and validate a signature.
  if (right > 0 && left > kMax - right) return false;
  if (right < 0 && left < kMin - right) return false;
  return left + right == file_bytes;
}

inline SignatureStatus SignatureStatusOf(
    const std::vector<ByteRange>& raw_signatures, std::int64_t file_bytes,
    const std::vector<bool>& verified) noexcept {
  if (raw_signatures.empty()) return SignatureStatus::kNone;
  for (const auto& range : raw_signatures) {
    if (!ByteRangeCoversAll(range, file_bytes)) {
      return SignatureStatus::kPartial;
    }
  }
  if (verified.empty() || verified.size() != raw_signatures.size()) {
    return SignatureStatus::kPartial;
  }
  for (const bool valid : verified) {
    if (!valid) return SignatureStatus::kPartial;
  }
  return SignatureStatus::kValid;
}

inline const char* SignatureStatusName(SignatureStatus status) noexcept {
  switch (status) {
    case SignatureStatus::kNone:
      return "none";
    case SignatureStatus::kValid:
      return "valid";
    case SignatureStatus::kPartial:
      return "partial";
  }
  return "partial";
}

// Only the exact lower-case word "none", without certification, keeps the
// complete rewrite. Every other word, including NONE, takes the safe road.
inline bool NeedsIncrementalSave(std::string_view status,
                                 bool certified) noexcept {
  return certified || status != "none";
}

}  // namespace lestang::pdf_editor

#endif  // LESTANG_NATIVE_COMMON_SIGNATURE_STATUS_H
