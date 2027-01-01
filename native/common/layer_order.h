/* Portable C++17 twin of lib/pdf_editor/model/layer_order.dart (lots 631/657).
   The production Dart model remains the reference; this header adds no binding.
   SPDX-License-Identifier: MIT. */
#ifndef LESTANG_COMMON_LAYER_ORDER_H_
#define LESTANG_COMMON_LAYER_ORDER_H_

#include <cstddef>
#include <string>
#include <vector>

namespace lestang {
namespace layer_order {

// Ids are ordered from the bottom of the stack to the top. The PDF page
// content is not an id in this list and always remains below every layer.
enum class LayerMove { kFront, kForward, kBackward, kBack };

// Returns the first occurrence, like Dart List.indexOf, or -1 when absent.
inline std::ptrdiff_t IndexOf(const std::vector<std::string>& ids,
                              const std::string& id) {
  for (std::size_t i = 0; i < ids.size(); ++i) {
    if (ids[i] == id) return static_cast<std::ptrdiff_t>(i);
  }
  return -1;
}

namespace detail {

// `next` is derived by the public commands below and is therefore non-negative.
// Keeping this helper separate makes the duplicate and clamping rules explicit.
inline std::vector<std::string> MoveTo(const std::vector<std::string>& ids,
                                       const std::string& id,
                                       std::ptrdiff_t next) {
  const std::ptrdiff_t current = IndexOf(ids, id);
  if (current < 0 || current == next) return ids;

  // Dart removes every occurrence, not only the first one found above.
  std::vector<std::string> result;
  result.reserve(ids.size());
  for (const std::string& candidate : ids) {
    if (candidate != id) result.push_back(candidate);
  }

  // Preserve the Dart upper clamp. Public commands never produce a negative
  // seat, so no additional lower-clamping behaviour is introduced here.
  const std::ptrdiff_t size = static_cast<std::ptrdiff_t>(result.size());
  const std::ptrdiff_t seat = next > size ? size : next;
  result.insert(result.begin() + seat, id);
  return result;
}

}  // namespace detail

inline std::vector<std::string> BringToFront(
    const std::vector<std::string>& ids, const std::string& id) {
  if (IndexOf(ids, id) < 0) return ids;
  return detail::MoveTo(ids, id, static_cast<std::ptrdiff_t>(ids.size()) - 1);
}

inline std::vector<std::string> SendToBack(
    const std::vector<std::string>& ids, const std::string& id) {
  return detail::MoveTo(ids, id, 0);
}

inline std::vector<std::string> MoveForward(
    const std::vector<std::string>& ids, const std::string& id) {
  const std::ptrdiff_t current = IndexOf(ids, id);
  if (current < 0 ||
      current == static_cast<std::ptrdiff_t>(ids.size()) - 1) {
    return ids;
  }
  return detail::MoveTo(ids, id, current + 1);
}

inline std::vector<std::string> MoveBackward(
    const std::vector<std::string>& ids, const std::string& id) {
  const std::ptrdiff_t current = IndexOf(ids, id);
  if (current <= 0) return ids;
  return detail::MoveTo(ids, id, current - 1);
}

// Pure: the input vector is never mutated. As in Dart, an unknown id or an id
// whose FIRST occurrence is already at the requested destination is unchanged.
inline std::vector<std::string> Move(const std::vector<std::string>& ids,
                                     const std::string& id, LayerMove command) {
  switch (command) {
    case LayerMove::kFront:
      return BringToFront(ids, id);
    case LayerMove::kForward:
      return MoveForward(ids, id);
    case LayerMove::kBackward:
      return MoveBackward(ids, id);
    case LayerMove::kBack:
      return SendToBack(ids, id);
  }
  return ids;
}

}  // namespace layer_order
}  // namespace lestang

#endif  // LESTANG_COMMON_LAYER_ORDER_H_
