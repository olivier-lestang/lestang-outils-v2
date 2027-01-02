/* Portable C++17 twin of the pure file-name rule in lib/core/pdf_names.dart
   (lots 215/662). The production Dart file remains the reference; this header
   adds no binding and performs no file I/O. SPDX-License-Identifier: MIT. */
#ifndef LESTANG_NATIVE_COMMON_PDF_FILE_NAMES_H
#define LESTANG_NATIVE_COMMON_PDF_FILE_NAMES_H

#include <cstddef>
#include <string>

namespace lestang::pdf_editor {

// Split on either directory separator, keep the last segment, and remove ONE
// trailing ASCII .pdf suffix without regard to case. UTF-8 bytes outside that
// suffix are copied unchanged, exactly as the Dart string operation preserves
// the other Unicode code points.
inline std::string PdfFileBaseName(const std::string& path) {
  const auto separator = path.find_last_of("/\\");
  const std::size_t start =
      separator == std::string::npos ? 0 : separator + 1;
  std::size_t end = path.size();
  const auto lower = [](unsigned char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<unsigned char>(c + ('a' - 'A'))
                                : c;
  };
  if (end - start >= 4 && path[end - 4] == '.' &&
      lower(static_cast<unsigned char>(path[end - 3])) == 'p' &&
      lower(static_cast<unsigned char>(path[end - 2])) == 'd' &&
      lower(static_cast<unsigned char>(path[end - 1])) == 'f') {
    end -= 4;
  }
  return path.substr(start, end - start);
}

}  // namespace lestang::pdf_editor

#endif  // LESTANG_NATIVE_COMMON_PDF_FILE_NAMES_H
