/* Portable C++17 twin of the pure security-log path helper in
   lib/core/security_log.dart (lots 218/667). Environment and file I/O stay
   in Dart; this header only joins the supplied strings.
   SPDX-License-Identifier: MIT. */
#ifndef LESTANG_NATIVE_COMMON_SECURITY_LOG_PATH_H
#define LESTANG_NATIVE_COMMON_SECURITY_LOG_PATH_H

#include <optional>
#include <string>

namespace lestang::security {

inline std::optional<std::string> SecurityLogPathOf(
    const std::string& platform, std::optional<std::string> appdata,
    std::optional<std::string> home, std::optional<std::string> state) {
  if (platform == "windows") {
    if (!appdata.has_value() || appdata->empty()) return std::nullopt;
    return *appdata + "\\Lestang Outils\\security.log";
  }
  if (platform == "macos") {
    if (!home.has_value() || home->empty()) return std::nullopt;
    return *home + "/Library/Application Support/Lestang Outils/security.log";
  }
  if (platform == "linux") {
    if (state.has_value() && !state->empty()) {
      return *state + "/lestang/security.log";
    }
    if (!home.has_value() || home->empty()) return std::nullopt;
    return *home + "/.local/state/lestang/security.log";
  }
  return std::nullopt;
}

}  // namespace lestang::security

#endif  // LESTANG_NATIVE_COMMON_SECURITY_LOG_PATH_H
