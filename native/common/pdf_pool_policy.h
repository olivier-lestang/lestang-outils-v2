/* Portable render-pool policy twin of lib/render_worker/pdf_pool_policy.dart.
   SPDX-License-Identifier: MIT.

   Lot 655 keeps the Dart production policy unchanged while the native twin
   proves parity. The functions are pure, allocation-free except for the
   prefetch result, and depend on neither PDFium nor a UI framework. */
#ifndef LESTANG_NATIVE_COMMON_PDF_POOL_POLICY_H
#define LESTANG_NATIVE_COMMON_PDF_POOL_POLICY_H

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <vector>

namespace lestang::pdf_render {

// Two shards serve machines with fewer than four cores, three serve the
// larger machines. Non-positive core counts keep the Dart fallback of two.
inline int PoolSizeFor(int cores) {
  if (cores <= 0) return 2;
  return cores >= 4 ? 3 : 2;
}

// Selects a live shard over the prefix shared by has_doc, dead and pending.
// Document holders walk before shards that may open the document on demand.
// A null able pointer has the same meaning as the nullable Dart list.
inline int PickShard(int front, int pri, const std::vector<bool>& has_doc,
                     const std::vector<bool>& dead,
                     const std::vector<int>& pending,
                     const std::vector<bool>* able = nullptr) {
  const std::size_t count =
      std::min({has_doc.size(), dead.size(), pending.size()});

  const auto calmest = [&](bool holders) {
    int best = -1;
    int best_pending = 0;
    bool best_behind = false;
    for (std::size_t i = 0; i < count; ++i) {
      if (dead[i]) continue;
      const bool is_front =
          front >= 0 && i == static_cast<std::size_t>(front);
      const bool serves =
          holders ? has_doc[i]
                  : (able != nullptr && i < able->size() && (*able)[i]);
      if (!serves) continue;
      if (pri <= 1 && is_front) return front;
      const int pending_i = pending[i];
      if (best < 0 || pending_i < best_pending) {
        best = static_cast<int>(i);
        best_pending = pending_i;
        best_behind = !is_front;
        continue;
      }
      // A shard behind the front wins an equal pending count.
      if (pending_i == best_pending && !best_behind && !is_front) {
        best = static_cast<int>(i);
        best_behind = true;
      }
    }
    return best;
  };

  const int holder = calmest(true);
  if (holder >= 0) return holder;

  // No live holder: the front opens the only copy when it is eligible.
  if (front < 0 || static_cast<std::size_t>(front) >= count ||
      dead[static_cast<std::size_t>(front)]) {
    return calmest(false);
  }
  if (able == nullptr) return -1;
  const std::size_t front_index = static_cast<std::size_t>(front);
  if (front_index < able->size() && (*able)[front_index]) return front;
  return calmest(false);
}

// Pages are one-based and the next page walks before the previous one. The
// upper-bound behavior for page > page_count intentionally mirrors the Dart
// twin; changing that policy belongs in a separate, synchronized lot.
inline std::vector<int> PrefetchNeighbours(int page, int page_count) {
  std::vector<int> out;
  if (page_count <= 1 || page < 1) return out;
  // Written as page < page_count to avoid signed overflow at INT_MAX while
  // preserving page + 1 <= page_count over the integer domain.
  if (page < page_count) out.push_back(page + 1);
  if (page > 1) out.push_back(page - 1);
  return out;
}

// Higher priorities leave first; arrival order breaks equal-priority ties.
inline std::size_t QueueIndexFor(const std::vector<int>& waiting, int pri) {
  for (std::size_t i = 0; i < waiting.size(); ++i) {
    if (pri < waiting[i]) return i;
  }
  return waiting.size();
}

// A steady clock measures elapsed idle time without wall-clock adjustments.
inline bool IdleSleepDue(
    bool any_open, std::chrono::steady_clock::time_point last_activity,
    std::chrono::steady_clock::time_point now,
    std::chrono::steady_clock::duration timeout = std::chrono::minutes(5)) {
  if (any_open) return false;
  return now - last_activity >= timeout;
}

}  // namespace lestang::pdf_render

#endif  // LESTANG_NATIVE_COMMON_PDF_POOL_POLICY_H
