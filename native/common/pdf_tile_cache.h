/* Portable C++17 twin of lib/render_worker/pdf_tile_cache.dart (lots 231/659).
   The production Dart cache remains the reference; this header adds no binding.
   SPDX-License-Identifier: MIT. */
#ifndef LESTANG_NATIVE_COMMON_PDF_TILE_CACHE_H
#define LESTANG_NATIVE_COMMON_PDF_TILE_CACHE_H

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <list>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace lestang::pdf_render {

using TileBytes = std::vector<std::uint8_t>;

// One byte-budgeted least-recently-used cache. The list walks from oldest to
// youngest; the map only stores stable list iterators. Reads splice their entry
// to the young end without invalidating the iterators of the other entries.
class TileLru {
 public:
  static constexpr std::int64_t kDefaultBudgetBytes = 96 * 1024 * 1024;

  explicit TileLru(
      std::int64_t budget_bytes = kDefaultBudgetBytes) noexcept
      : budget_bytes_(budget_bytes) {}

  TileLru(const TileLru&) = delete;
  TileLru& operator=(const TileLru&) = delete;
  TileLru(TileLru&&) = delete;
  TileLru& operator=(TileLru&&) = delete;

  std::size_t Length() const noexcept { return entries_.size(); }
  std::int64_t TotalBytes() const noexcept { return total_bytes_; }
  std::int64_t BudgetBytes() const noexcept { return budget_bytes_; }

  // Returns nullptr for an absent key. A present empty tile returns a
  // non-null pointer to an empty vector, just as Dart returns an empty
  // Uint8List rather than null. A hit refreshes the age of the tile.
  const TileBytes* Get(const std::string& key) noexcept {
    const auto found = index_.find(key);
    if (found == index_.end()) return nullptr;
    entries_.splice(entries_.end(), entries_, found->second);
    return &found->second->bytes;
  }

  // A tile larger than the whole budget leaves the cache untouched, including
  // an older value under the same key. A replacement pays its old bytes and
  // rejuvenates the key. The subtraction form of the budget test cannot
  // overflow, unlike total_bytes_ + size near INT64_MAX.
  void Put(const std::string& key, TileBytes bytes) {
    const auto size = static_cast<std::int64_t>(bytes.size());
    if (size > budget_bytes_) return;

    Erase(key);
    while (size > budget_bytes_ - total_bytes_ && !entries_.empty()) {
      Erase(entries_.front().key);
    }
    entries_.push_back(Entry{key, std::move(bytes)});
    index_[key] = std::prev(entries_.end());
    total_bytes_ += size;
  }

  // The predicate walks every key from oldest to youngest before any removal,
  // matching the eager keys.where(test).toList() of the Dart reference.
  template <typename Predicate>
  void RemoveWhere(Predicate test) {
    std::vector<std::string> gone;
    for (const auto& entry : entries_) {
      if (test(entry.key)) gone.push_back(entry.key);
    }
    for (const auto& key : gone) Erase(key);
  }

  // A negative cap empties the cache; the total remains zero, never negative.
  void TrimTo(std::int64_t max_bytes) noexcept {
    while (total_bytes_ > max_bytes && !entries_.empty()) {
      Erase(entries_.front().key);
    }
  }

  void Clear() noexcept {
    entries_.clear();
    index_.clear();
    total_bytes_ = 0;
  }

 private:
  struct Entry {
    std::string key;
    TileBytes bytes;
  };

  using EntryIterator = std::list<Entry>::iterator;

  void Erase(const std::string& key) noexcept {
    const auto found = index_.find(key);
    if (found == index_.end()) return;
    total_bytes_ -= static_cast<std::int64_t>(found->second->bytes.size());
    entries_.erase(found->second);
    index_.erase(found);
  }

  std::int64_t budget_bytes_;
  std::int64_t total_bytes_ = 0;
  std::list<Entry> entries_;
  std::unordered_map<std::string, EntryIterator> index_;
};

}  // namespace lestang::pdf_render

#endif  // LESTANG_NATIVE_COMMON_PDF_TILE_CACHE_H
