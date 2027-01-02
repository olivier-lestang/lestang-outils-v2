/* Portable C++17 twin of the pure exit-code report in lib/core/worker_death.dart
   (lots 493/661). The production Dart file and its file-I/O helpers remain the
   reference; this header adds no binding and reads no file.
   SPDX-License-Identifier: MIT. */
#ifndef LESTANG_NATIVE_COMMON_WORKER_DEATH_H
#define LESTANG_NATIVE_COMMON_WORKER_DEATH_H

#include <cstddef>
#include <cstdint>
#include <string>

namespace lestang::sandbox {

// The channel delivers Windows codes as signed or unsigned numbers. Masking
// modulo 2^32 gives both representations the same name and hexadecimal digits,
// while the decimal part keeps the original raw code, exactly as in Dart.
inline const char* ExitCodeName(std::uint32_t code) noexcept {
  switch (code) {
    case 0xC0000409u:
      return "STATUS_STACK_BUFFER_OVERRUN";
    case 0xC0000005u:
      return "STATUS_ACCESS_VIOLATION";
    case 0xE06D7363u:
      return "MSVC C++ exception";
    case 0xC00000FDu:
      return "STATUS_STACK_OVERFLOW";
    case 0xC0000017u:
      return "STATUS_NO_MEMORY";
    case 0xC0000135u:
      return "STATUS_DLL_NOT_FOUND";
    case 0xC0000142u:
      return "STATUS_DLL_INIT_FAILED";
    case 0x80000003u:
      return "STATUS_BREAKPOINT";
    default:
      return nullptr;
  }
}

inline std::string DescribeExitCode(std::int64_t code) {
  const auto masked = static_cast<std::uint32_t>(
      static_cast<std::uint64_t>(code) & 0xFFFFFFFFu);
  constexpr char kHexDigits[] = "0123456789ABCDEF";
  std::string hex = "0x00000000";
  for (std::size_t nibble = 0; nibble < 8; ++nibble) {
    const auto digit = static_cast<std::uint32_t>(
        (masked >> (nibble * 4)) & 0xFu);
    hex[9 - nibble] = kHexDigits[digit];
  }

  std::string report = "exit " + std::to_string(code) + " (" + hex;
  if (const char* name = ExitCodeName(masked); name != nullptr) {
    report += ", ";
    report += name;
  }
  report += ")";
  return report;
}

}  // namespace lestang::sandbox

#endif  // LESTANG_NATIVE_COMMON_WORKER_DEATH_H
