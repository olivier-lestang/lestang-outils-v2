/* Portable C++17 twins of the pure power and battery parsers in
   lib/core/power.dart (lots 246/610/668). OS probes stay in Dart.
   SPDX-License-Identifier: MIT. */
#ifndef LESTANG_NATIVE_COMMON_POWER_PARSERS_H
#define LESTANG_NATIVE_COMMON_POWER_PARSERS_H

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>

namespace lestang::power {

enum class PowerSource { battery, mains, unknown };

struct BatteryInfo {
  int level;
  bool charging;
};

struct BatteryMapInput {
  bool present;
  std::optional<int> level;
  std::optional<bool> charging;
};

namespace detail {

inline bool IsDartWhitespace(std::uint32_t cp) {
  return (cp >= 0x09 && cp <= 0x0d) || cp == 0x20 || cp == 0x85 ||
         cp == 0xa0 || cp == 0x1680 || (cp >= 0x2000 && cp <= 0x200a) ||
         cp == 0x2028 || cp == 0x2029 || cp == 0x202f || cp == 0x205f ||
         cp == 0x3000 || cp == 0xfeff;
}

inline std::uint32_t DecodeFront(const std::string& value, std::size_t& index) {
  const std::size_t start = index;
  const auto first = static_cast<unsigned char>(value[index++]);
  if (first < 0x80) return first;
  std::size_t length = 0;
  std::uint32_t cp = 0;
  std::uint32_t minimum = 0;
  if (first >= 0xc2 && first <= 0xdf) {
    length = 2;
    cp = first & 0x1f;
    minimum = 0x80;
  } else if (first >= 0xe0 && first <= 0xef) {
    length = 3;
    cp = first & 0x0f;
    minimum = 0x800;
  } else if (first >= 0xf0 && first <= 0xf4) {
    length = 4;
    cp = first & 0x07;
    minimum = 0x10000;
  } else {
    index = start + 1;
    return first;
  }
  if (start + length > value.size()) {
    index = start + 1;
    return first;
  }
  for (std::size_t offset = 1; offset < length; ++offset) {
    const auto byte = static_cast<unsigned char>(value[start + offset]);
    if ((byte & 0xc0) != 0x80) {
      index = start + 1;
      return first;
    }
    cp = (cp << 6) | (byte & 0x3f);
  }
  if (cp < minimum || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) {
    index = start + 1;
    return first;
  }
  index = start + length;
  return cp;
}

inline std::string Trim(const std::string& value) {
  std::size_t begin = 0;
  while (begin < value.size()) {
    std::size_t following = begin;
    const auto cp = DecodeFront(value, following);
    if (!IsDartWhitespace(cp)) break;
    begin = following;
  }
  std::size_t end = begin;
  std::size_t cursor = begin;
  while (cursor < value.size()) {
    const auto cp = DecodeFront(value, cursor);
    if (!IsDartWhitespace(cp)) end = cursor;
  }
  return value.substr(begin, end - begin);
}

inline std::optional<std::int64_t> TryParseInt(const std::string& source) {
  if (source.empty()) return std::nullopt;
  std::size_t index = 0;
  bool negative = false;
  if (source[index] == '+' || source[index] == '-') {
    negative = source[index] == '-';
    ++index;
  }
  if (index >= source.size()) return std::nullopt;
  int base = 10;
  if (index + 1 < source.size() && source[index] == '0' &&
      (source[index + 1] == 'x' || source[index + 1] == 'X')) {
    base = 16;
    index += 2;
  }
  const std::size_t start = index;
  std::uint64_t number = 0;
  while (index < source.size()) {
    const char c = source[index];
    int digit = -1;
    if (c >= '0' && c <= '9') {
      digit = c - '0';
    } else if (base == 16 && c >= 'a' && c <= 'f') {
      digit = c - 'a' + 10;
    } else if (base == 16 && c >= 'A' && c <= 'F') {
      digit = c - 'A' + 10;
    }
    if (digit < 0 || digit >= base) return std::nullopt;
    const auto unsigned_digit = static_cast<std::uint64_t>(digit);
    if (number > (std::numeric_limits<std::uint64_t>::max() -
                  unsigned_digit) /
                     static_cast<std::uint64_t>(base)) {
      return std::nullopt;
    }
    number = number * static_cast<std::uint64_t>(base) + unsigned_digit;
    ++index;
  }
  if (index == start) return std::nullopt;
  const auto signed_max =
      static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
  if (negative) {
    if (number > signed_max + 1u) return std::nullopt;
    if (number == signed_max + 1u) {
      return std::numeric_limits<std::int64_t>::min();
    }
    return -static_cast<std::int64_t>(number);
  }
  if (number > signed_max) return std::nullopt;
  return static_cast<std::int64_t>(number);
}

inline std::optional<int> BoundedPercent(std::optional<std::int64_t> value) {
  if (!value.has_value() || *value < 0 || *value > 100) return std::nullopt;
  return static_cast<int>(*value);
}

}  // namespace detail

inline PowerSource ParseSysStatus(const std::string& value) {
  return detail::Trim(value) == "Discharging" ? PowerSource::battery
                                               : PowerSource::mains;
}

inline PowerSource ParsePmsetBatt(const std::string& value) {
  if (value.find("AC Power") != std::string::npos) return PowerSource::mains;
  if (value.find("Battery Power") != std::string::npos) {
    return PowerSource::battery;
  }
  return PowerSource::unknown;
}

inline PowerSource ParseWinPowerLine(const std::string& value) {
  const auto trimmed = detail::Trim(value);
  if (trimmed.find("Online") != std::string::npos) return PowerSource::mains;
  if (trimmed.find("Offline") != std::string::npos) {
    return PowerSource::battery;
  }
  return PowerSource::unknown;
}

inline std::optional<BatteryInfo> ParseBatteryMap(
    const BatteryMapInput& map) {
  if (!map.present || !map.level.has_value() || !map.charging.has_value() ||
      *map.level < 0 || *map.level > 100) {
    return std::nullopt;
  }
  return BatteryInfo{*map.level, *map.charging};
}

inline std::optional<int> ParseSysCapacity(const std::string& value) {
  return detail::BoundedPercent(detail::TryParseInt(detail::Trim(value)));
}

inline std::optional<int> ParsePmsetPercent(const std::string& value) {
  std::size_t index = 0;
  while (index < value.size()) {
    if (value[index] < '0' || value[index] > '9') {
      ++index;
      continue;
    }
    std::size_t end = index;
    while (end < value.size() && value[end] >= '0' && value[end] <= '9') {
      ++end;
    }
    if (end < value.size() && value[end] == '%') {
      return detail::BoundedPercent(
          detail::TryParseInt(value.substr(index, end - index)));
    }
    index = end;
  }
  return std::nullopt;
}

inline std::optional<int> ParseWinChargeRemaining(const std::string& value) {
  const auto trimmed = detail::Trim(value);
  const auto newline = trimmed.find('\n');
  const auto first = newline == std::string::npos
                         ? trimmed
                         : trimmed.substr(0, newline);
  return detail::BoundedPercent(detail::TryParseInt(detail::Trim(first)));
}

}  // namespace lestang::power

#endif  // LESTANG_NATIVE_COMMON_POWER_PARSERS_H
