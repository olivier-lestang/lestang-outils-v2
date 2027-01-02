/* Cross-platform parity smoke for the portable PDF render contract.
   SPDX-License-Identifier: MIT. */
#include "layer_order.h"
#include "pdf_file_names.h"
#include "pdf_pool_policy.h"
#include "pdf_render_contract.h"
#include "pixel_snap.h"
#include "signature_status.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace {

using lestang::layer_order::BringToFront;
using lestang::layer_order::IndexOf;
using lestang::layer_order::LayerMove;
using lestang::layer_order::Move;
using lestang::layer_order::MoveBackward;
using lestang::layer_order::MoveForward;
using lestang::layer_order::SendToBack;
using lestang::pdf_render::CopyBgraToPackedTopDown;
using lestang::pdf_render::CropRectPoints;
using lestang::pdf_render::IdleSleepDue;
using lestang::pdf_render::MakeCropMatrix;
using lestang::pdf_render::MakeTileDescriptor;
using lestang::pdf_render::PageSizePoints;
using lestang::pdf_render::PickShard;
using lestang::pdf_render::PixelCrop;
using lestang::pdf_render::PoolSizeFor;
using lestang::pdf_render::PrefetchNeighbours;
using lestang::pdf_render::QueueIndexFor;
using lestang::pdf_render::RenderError;
using lestang::pdf_render::TileDescriptor;
using lestang::pdf_render::ValidateTileBuffer;
using lestang::pdf_render::ValidateTransportBytes;
using lestang::pdf_render::HairlineOf;
using lestang::pdf_render::SnapPx;
using lestang::pdf_render::SnappedInkHeight;
using lestang::pdf_editor::ByteRange;
using lestang::pdf_editor::ByteRangeCoversAll;
using lestang::pdf_editor::NeedsIncrementalSave;
using lestang::pdf_editor::PdfFileBaseName;
using lestang::pdf_editor::SignatureStatus;
using lestang::pdf_editor::SignatureStatusName;
using lestang::pdf_editor::SignatureStatusOf;

bool Pin(const char* name, bool condition) {
  std::printf("%s %s\n", condition ? "OK" : "NOT OK", name);
  return condition;
}

bool TestDescriptorAndBuffer() {
  TileDescriptor tile{};
  bool ok = Pin("packed 2x2 descriptor",
                MakeTileDescriptor(2, 2, &tile) == RenderError::kNone &&
                    tile.width == 2 && tile.height == 2 && tile.stride == 8 &&
                    tile.bytes == 16);
  const unsigned char pixels[16] = {0};
  ok = Pin("exact buffer accepted",
           ValidateTileBuffer(tile, pixels, sizeof(pixels)) ==
               RenderError::kNone) &&
       ok;
  ok = Pin("truncated buffer refused",
           ValidateTileBuffer(tile, pixels, sizeof(pixels) - 1) ==
               RenderError::kBufferSizeMismatch) &&
       ok;
  ok = Pin("trailing buffer refused",
           ValidateTileBuffer(tile, pixels, sizeof(pixels) + 1) ==
               RenderError::kBufferSizeMismatch) &&
       ok;
  TileDescriptor padded = tile;
  padded.stride = 12;
  padded.bytes = 24;
  ok = Pin("padded transport stride refused",
           ValidateTileBuffer(padded, pixels, sizeof(pixels)) ==
               RenderError::kStrideMismatch) &&
       ok;
  ok = Pin("null buffer refused",
           ValidateTileBuffer(tile, nullptr, sizeof(pixels)) ==
               RenderError::kInvalidArgument) &&
       ok;
  ok = Pin("zero width refused",
           MakeTileDescriptor(0, 2, &tile) ==
               RenderError::kInvalidArgument) &&
       ok;
  ok = Pin("side ceiling refused",
           MakeTileDescriptor(4097, 1, &tile) == RenderError::kTileBudget) &&
       ok;
  ok = Pin("pixel ceiling refused",
           MakeTileDescriptor(4096, 1221, &tile) ==
               RenderError::kTileBudget) &&
       ok;
  ok = Pin("transport ceiling accepted",
           ValidateTransportBytes(32u * 1024u * 1024u) ==
               RenderError::kNone) &&
       ok;
  ok = Pin("transport overflow refused",
           ValidateTransportBytes(32u * 1024u * 1024u + 1u) ==
               RenderError::kTransportBudget) &&
       ok;
  return ok;
}

bool TestFractionalCropsAndScale() {
  const PageSizePoints page{100.0, 80.0};
  PixelCrop crop{};
  bool ok = Pin("fractional crop grid",
                lestang::pdf_render::ComputePixelCrop(
                    page, 1.5, CropRectPoints{10.25, 20.25, 30.5, 20.5},
                    &crop) == RenderError::kNone &&
                    crop.x == 15 && crop.y == 30 && crop.width == 46 &&
                    crop.height == 31);
  ok = Pin("right and bottom remainders clamp",
           lestang::pdf_render::ComputePixelCrop(
               page, 1.5, CropRectPoints{90.0, 70.0, 20.0, 20.0}, &crop) ==
                   RenderError::kNone &&
               crop.x == 135 && crop.y == 105 && crop.width == 15 &&
               crop.height == 15) &&
       ok;
  ok = Pin("subpixel crop refused",
           lestang::pdf_render::ComputePixelCrop(
               page, 1.0, CropRectPoints{1.0, 1.0, 0.1, 0.1}, &crop) ==
               RenderError::kCropAbsent) &&
       ok;
  ok = Pin("zero scale refused",
           lestang::pdf_render::ComputePixelCrop(
               page, 0.0, CropRectPoints{0.0, 0.0, 10.0, 10.0}, &crop) ==
               RenderError::kInvalidScale) &&
       ok;
  ok = Pin("NaN scale refused",
           lestang::pdf_render::ComputePixelCrop(
               page, std::nan(""), CropRectPoints{0.0, 0.0, 10.0, 10.0},
               &crop) == RenderError::kInvalidScale) &&
       ok;
  ok = Pin("oversized scale is not reduced",
           lestang::pdf_render::ComputePixelCrop(
               PageSizePoints{10000.0, 10000.0}, 100.0,
               CropRectPoints{0.0, 0.0, 10000.0, 10000.0}, &crop) ==
               RenderError::kTileBudget) &&
       ok;
  const auto matrix = MakeCropMatrix(1.25, PixelCrop{7, 11, 20, 30});
  ok = Pin("matrix keeps scale and integer origin",
           matrix.a == 1.25f && matrix.d == 1.25f && matrix.b == 0.0f &&
               matrix.c == 0.0f && matrix.e == -7.0f && matrix.f == -11.0f) &&
       ok;
  return ok;
}

bool TestByteOrderOrientationAndVersions() {
  // Two pixels per row, four bytes each, plus four padding bytes per
  // source row. The source is bottom-up: row zero is the visual bottom.
  const unsigned char source[24] = {
      30, 31, 32, 33, 40, 41, 42, 43, 99, 99, 99, 99,
      10, 11, 12, 13, 20, 21, 22, 23, 88, 88, 88, 88,
  };
  const unsigned char expected[16] = {
      10, 11, 12, 13, 20, 21, 22, 23,
      30, 31, 32, 33, 40, 41, 42, 43,
  };
  std::vector<unsigned char> destination(16, 0);
  TileDescriptor tile{};
  bool ok = Pin("bottom-up padded BGRA becomes packed top-down",
                CopyBgraToPackedTopDown(source, 12, 2, 2, false,
                                        destination.data(), destination.size(),
                                        &tile) == RenderError::kNone &&
                    tile.stride == 8 && tile.bytes == 16 &&
                    std::memcmp(destination.data(), expected, 16) == 0);
  std::fill(destination.begin(), destination.end(),
            static_cast<unsigned char>(0));
  ok = Pin("top-down source keeps row order",
           CopyBgraToPackedTopDown(source + 12, 12, 2, 1, true,
                                   destination.data(), 8, &tile) ==
                   RenderError::kNone &&
               std::memcmp(destination.data(), expected, 8) == 0) &&
       ok;
  ok = Pin("source padding cannot truncate a row",
           CopyBgraToPackedTopDown(source, 7, 2, 2, false,
                                   destination.data(), destination.size(),
                                   &tile) == RenderError::kStrideMismatch) &&
       ok;
  ok = Pin("identical PDFium versions align",
           lestang::pdf_render::PdfiumVersionsAlign("chromium/8244",
                                                     "chromium/8244")) &&
       ok;
  ok = Pin("different PDFium versions refuse parity",
           !lestang::pdf_render::PdfiumVersionsAlign("chromium/8244",
                                                      "chromium/9999")) &&
       ok;
  ok = Pin("missing PDFium version refuses parity",
           !lestang::pdf_render::PdfiumVersionsAlign(nullptr,
                                                      "chromium/8244")) &&
       ok;
  return ok;
}

bool TestPoolPolicyExamples() {
  const std::vector<bool> able_all{true, true, true};
  const std::vector<bool> able_two{true, true};

  bool ok = Pin("pool size follows the core count",
                PoolSizeFor(-3) == 2 && PoolSizeFor(0) == 2 &&
                    PoolSizeFor(1) == 2 && PoolSizeFor(3) == 2 &&
                    PoolSizeFor(4) == 3 && PoolSizeFor(16) == 3);
  ok = Pin("the stage and its neighbour walk the front",
           PickShard(0, 0, {true, true, true}, {false, false, false},
                     {4, 0, 0}) == 0 &&
               PickShard(0, 1, {true, true, true}, {false, false, false},
                         {2, 0, 0}) == 0) &&
       ok;
  ok = Pin("the rail walks the calmest holder and behind on a tie",
           PickShard(0, 2, {true, true, true}, {false, false, false},
                     {5, 1, 3}) == 1 &&
               PickShard(0, 2, {true, true, true}, {false, false, false},
                         {0, 0, 0}) == 1) &&
       ok;
  ok = Pin("dead shards and shards without the document never serve",
           PickShard(0, 2, {true, true, true}, {false, true, true},
                     {0, 0, 0}) == 0 &&
               PickShard(0, 2, {true, false, true}, {true, false, false},
                         {0, 0, 2}) == 2 &&
               PickShard(0, 0, {true, true}, {true, true}, {0, 0}) == -1) &&
       ok;
  ok = Pin("one document walks on one holder before a colder shard",
           PickShard(0, 2, {true, false, false}, {false, false, false},
                     {6, 0, 2}, &able_all) == 0 &&
               PickShard(0, 2, {false, true, false}, {false, false, false},
                         {0, 4, 0}, &able_all) == 1 &&
               PickShard(0, 0, {false, true, false}, {false, false, false},
                         {0, 0, 0}, &able_all) == 1) &&
       ok;
  ok = Pin("a cold pool opens on the front or an able shard behind",
           PickShard(0, 2, {false, false, false}, {false, false, false},
                     {0, 0, 0}, &able_all) == 0 &&
               PickShard(0, 2, {false, false, false}, {false, false, false},
                         {0, 3, 1}, &able_all) == 0 &&
               PickShard(0, 2, {false, false, false}, {false, false, false},
                         {0, 3, 1},
                         nullptr) == -1) &&
       ok;
  const std::vector<bool> able_front_refused{false, true, true};
  ok = Pin("a front that cannot open leaves the copy behind",
           PickShard(0, 2, {false, false, false}, {false, false, false},
                     {0, 3, 1}, &able_front_refused) == 2 &&
               PickShard(0, 2, {true, false, false}, {false, false, false},
                         {6, 0, 2}) == 0 &&
               PickShard(0, 2, {true, false}, {false, true}, {0, 0},
                         &able_two) == 0) &&
       ok;
  ok = Pin("a dead holder leaves the copy to a live able shard",
           PickShard(0, 2, {true, false}, {true, false}, {0, 0},
                     &able_two) == 1) &&
       ok;

  const std::vector<bool> able_short{false};
  ok = Pin("ragged lists walk only their shared prefix",
           PickShard(0, 2, {false, false, true}, {false, false},
                     {0, 0, 0}, &able_all) == 0 &&
               PickShard(0, 2, {false, false}, {false, false}, {0, 0},
                         &able_short) == -1 &&
               PickShard(-1, 2, {false, false}, {false, false}, {2, 1},
                         &able_two) == 1) &&
       ok;

  ok = Pin("prefetch walks next then previous within the Dart bounds",
           PrefetchNeighbours(1, 1).empty() &&
               PrefetchNeighbours(0, 5).empty() &&
               PrefetchNeighbours(1, 5) == std::vector<int>{2} &&
               PrefetchNeighbours(5, 5) == std::vector<int>{4} &&
               PrefetchNeighbours(2, 5) == std::vector<int>{3, 1} &&
               PrefetchNeighbours(6, 5) == std::vector<int>{5} &&
               PrefetchNeighbours(7, 5) == std::vector<int>{6}) &&
       ok;
  ok = Pin("the tile queue keeps priority and arrival order",
           QueueIndexFor({}, 0) == 0u && QueueIndexFor({2, 2}, 0) == 0u &&
               QueueIndexFor({0, 1}, 2) == 2u &&
               QueueIndexFor({0, 2}, 1) == 1u &&
               QueueIndexFor({1, 1, 1}, 1) == 3u) &&
       ok;

  using Clock = std::chrono::steady_clock;
  const Clock::time_point now{};
  const Clock::time_point six_minutes_ago = now - std::chrono::minutes(6);
  ok = Pin("idle sleep walks after the timeout alone",
           !IdleSleepDue(true, six_minutes_ago, now) &&
               !IdleSleepDue(false, now, now) &&
               IdleSleepDue(false, six_minutes_ago, now) &&
               !IdleSleepDue(false, six_minutes_ago, now,
                             std::chrono::minutes(10)) &&
               IdleSleepDue(false, now - std::chrono::minutes(5), now)) &&
       ok;
  return ok;
}

std::uint32_t MixPortableDigest(std::uint32_t hash, int value) {
  std::uint32_t remaining = static_cast<std::uint32_t>(value);
  for (int byte = 0; byte < 4; ++byte) {
    hash ^= remaining & 0xffu;
    hash *= 16777619u;
    remaining >>= 8;
  }
  return hash;
}

bool TestPoolPolicyDigest() {
  const auto bits = [](int value, int count) {
    std::vector<bool> out;
    out.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
      out.push_back((value & (1 << i)) != 0);
    }
    return out;
  };

  std::uint32_t digest = 2166136261u;
  std::size_t cases = 0;
  for (int count = 0; count <= 3; ++count) {
    const int bit_patterns = 1 << count;
    int pending_patterns = 1;
    for (int i = 0; i < count; ++i) pending_patterns *= 3;
    for (int front = -1; front <= count; ++front) {
      for (int pri = 0; pri <= 2; ++pri) {
        for (int has_bits = 0; has_bits < bit_patterns; ++has_bits) {
          const std::vector<bool> has_doc = bits(has_bits, count);
          for (int dead_bits = 0; dead_bits < bit_patterns; ++dead_bits) {
            const std::vector<bool> dead = bits(dead_bits, count);
            for (int pending_code = 0; pending_code < pending_patterns;
                 ++pending_code) {
              int remaining_code = pending_code;
              std::vector<int> pending;
              pending.reserve(static_cast<std::size_t>(count));
              for (int i = 0; i < count; ++i) {
                pending.push_back(remaining_code % 3);
                remaining_code /= 3;
              }
              for (int able_code = -1; able_code < bit_patterns;
                   ++able_code) {
                std::vector<bool> able_storage;
                const std::vector<bool>* able = nullptr;
                if (able_code >= 0) {
                  able_storage = bits(able_code, count);
                  able = &able_storage;
                }
                const int result = PickShard(front, pri, has_doc, dead,
                                             pending, able);
                digest = MixPortableDigest(digest, count);
                digest = MixPortableDigest(digest, front);
                digest = MixPortableDigest(digest, pri);
                digest = MixPortableDigest(digest, has_bits);
                digest = MixPortableDigest(digest, dead_bits);
                digest = MixPortableDigest(digest, pending_code);
                digest = MixPortableDigest(digest, able_code);
                digest = MixPortableDigest(digest, result);
                ++cases;
              }
            }
          }
        }
      }
    }
  }
  std::printf("pool parity cases=%llu digest=%08x\n",
              static_cast<unsigned long long>(cases),
              static_cast<unsigned int>(digest));
  return Pin("the exhaustive small-pool digest matches Dart",
             cases == 242256u && digest == 0xaa8f77b5u);
}

bool TestLayerOrderExamples() {
  bool ok = true;
  const std::vector<std::string> empty;
  ok = Pin("empty layer lists stay empty for every command",
           Move(empty, "a", LayerMove::kFront).empty() &&
               Move(empty, "a", LayerMove::kForward).empty() &&
               Move(empty, "a", LayerMove::kBackward).empty() &&
               Move(empty, "a", LayerMove::kBack).empty()) &&
       ok;

  const std::vector<std::string> original{"a", "b", "c"};
  const std::vector<std::string> snapshot = original;
  ok = Pin("the four layer commands keep the Dart bottom-to-top order",
           BringToFront(original, "a") ==
                   std::vector<std::string>({"b", "c", "a"}) &&
               SendToBack(original, "c") ==
                   std::vector<std::string>({"c", "a", "b"}) &&
               MoveForward(original, "a") ==
                   std::vector<std::string>({"b", "a", "c"}) &&
               MoveBackward(original, "c") ==
                   std::vector<std::string>({"a", "c", "b"})) &&
       ok;
  ok = Pin("unknown ids and edges answer unchanged",
           IndexOf(original, "a") == 0 && IndexOf(original, "z") == -1 &&
               BringToFront(original, "c") == original &&
               SendToBack(original, "a") == original &&
               MoveForward(original, "c") == original &&
               MoveBackward(original, "a") == original &&
               Move(original, "z", LayerMove::kFront) == original) &&
       ok;
  ok = Pin("layer operations never mutate their input",
           original == snapshot) &&
       ok;

  const std::vector<std::string> duplicates{"a", "b", "a"};
  const std::vector<std::string> duplicates_snapshot = duplicates;
  ok = Pin("duplicate ids follow the first occurrence and collapse on a move",
           BringToFront(duplicates, "a") ==
                   std::vector<std::string>({"b", "a"}) &&
               MoveForward(duplicates, "a") ==
                   std::vector<std::string>({"b", "a"}) &&
               MoveBackward(duplicates, "a") == duplicates &&
               Move(std::vector<std::string>({"a", "a", "b"}), "a",
                    LayerMove::kBack) ==
                   std::vector<std::string>({"a", "a", "b"}) &&
               MoveForward(std::vector<std::string>({"a", "b", "b"}), "b") ==
                   std::vector<std::string>({"a", "b"})) &&
       ok;
  ok = Pin("duplicate inputs are not mutated either",
           duplicates == duplicates_snapshot) &&
       ok;
  return ok;
}

bool TestLayerOrderDigest() {
  const std::vector<std::string> targets{"a", "b", "z"};
  const LayerMove commands[] = {LayerMove::kFront, LayerMove::kForward,
                                LayerMove::kBackward, LayerMove::kBack};
  std::uint32_t digest = 2166136261u;
  std::size_t cases = 0;
  for (int count = 0; count <= 4; ++count) {
    for (int bits = 0; bits < (1 << count); ++bits) {
      std::vector<std::string> ids;
      ids.reserve(static_cast<std::size_t>(count));
      for (int i = 0; i < count; ++i) {
        ids.push_back((bits & (1 << i)) == 0 ? "a" : "b");
      }
      const std::vector<std::string> snapshot = ids;
      for (int target = 0; target < 3; ++target) {
        for (int command = 0; command < 4; ++command) {
          const std::vector<std::string> result =
              Move(ids, targets[static_cast<std::size_t>(target)],
                   commands[command]);
          if (ids != snapshot) {
            return Pin("the layer digest never mutates its input", false);
          }
          digest = MixPortableDigest(digest, count);
          digest = MixPortableDigest(digest, bits);
          digest = MixPortableDigest(digest, target);
          digest = MixPortableDigest(digest, command);
          digest = MixPortableDigest(
              digest, static_cast<int>(result.size()));
          for (const std::string& id : result) {
            // The exhaustive alphabet is ASCII and every generated id has one
            // byte, so Dart codeUnitAt(0) and this value are identical.
            digest = MixPortableDigest(
                digest, static_cast<int>(static_cast<unsigned char>(id[0])));
          }
          ++cases;
        }
      }
    }
  }
  std::printf("layer order parity cases=%llu digest=%08x\n",
              static_cast<unsigned long long>(cases),
              static_cast<unsigned int>(digest));
  return Pin("the exhaustive small-layer-order digest matches Dart",
             cases == 372u && digest == 0xa8e04ee5u);
}

std::uint32_t MixSignatureDigest(std::uint32_t hash,
                                 std::int64_t value) {
  auto remaining = static_cast<std::uint64_t>(value);
  for (int byte = 0; byte < 8; ++byte) {
    hash ^= static_cast<std::uint32_t>(remaining & 0xffu);
    hash *= 16777619u;
    remaining >>= 8;
  }
  return hash;
}

bool TestSignatureExamples() {
  bool ok = true;
  ok = Pin("a byte range covers the file without judging its hole",
           ByteRangeCoversAll(ByteRange{0, 1, 0, 2}, 2) &&
               ByteRangeCoversAll(ByteRange{0, 0, -1, 3}, 2) &&
               !ByteRangeCoversAll(ByteRange{0, 1, 0, 2}, 3) &&
               !ByteRangeCoversAll(ByteRange{1, 0, 0, 2}, 2) &&
               !ByteRangeCoversAll(ByteRange{0, 0, 2}, 2)) &&
       ok;
  constexpr auto kMin = std::numeric_limits<std::int64_t>::min();
  constexpr auto kMax = std::numeric_limits<std::int64_t>::max();
  ok = Pin("a wrapped byte range addition never validates a signature",
           !ByteRangeCoversAll(ByteRange{0, 0, kMax, 1}, kMin) &&
               !ByteRangeCoversAll(ByteRange{0, 0, kMin, -1}, kMax)) &&
       ok;

  const std::vector<ByteRange> no_signatures;
  const std::vector<ByteRange> one_signature{ByteRange{0, 1, 0, 2}};
  const std::vector<ByteRange> malformed{ByteRange{0, 0, 2}};
  const std::vector<bool> no_verdicts;
  const std::vector<bool> one_true{true};
  const std::vector<bool> one_false{false};
  ok = Pin("the signature status keeps none valid and partial distinct",
           SignatureStatusOf(no_signatures, 0, no_verdicts) ==
                   SignatureStatus::kNone &&
               SignatureStatusOf(one_signature, 2, one_true) ==
                   SignatureStatus::kValid &&
               SignatureStatusOf(one_signature, 2, no_verdicts) ==
                   SignatureStatus::kPartial &&
               SignatureStatusOf(one_signature, 2, one_false) ==
                   SignatureStatus::kPartial &&
               SignatureStatusOf(malformed, 2, one_true) ==
                   SignatureStatus::kPartial) &&
       ok;
  ok = Pin("the status names stay exact",
           std::strcmp(SignatureStatusName(SignatureStatus::kNone),
                       "none") == 0 &&
               std::strcmp(SignatureStatusName(SignatureStatus::kValid),
                           "valid") == 0 &&
               std::strcmp(SignatureStatusName(SignatureStatus::kPartial),
                           "partial") == 0) &&
       ok;
  ok = Pin("only exact none without certification avoids incremental save",
           !NeedsIncrementalSave("none", false) &&
               NeedsIncrementalSave("none", true) &&
               NeedsIncrementalSave("valid", false) &&
               NeedsIncrementalSave("partial", false) &&
               NeedsIncrementalSave("NONE", false)) &&
       ok;
  return ok;
}

bool TestSignatureDigest() {
  std::uint32_t digest = 2166136261u;
  std::size_t range_cases = 0;
  std::size_t status_cases = 0;
  std::size_t save_cases = 0;
  const std::array<std::int64_t, 4> range_values{{-1, 0, 1, 2}};
  const std::array<std::int64_t, 6> range_files{{-1, 0, 1, 2, 3, 4}};

  for (int length = 0; length <= 5; ++length) {
    int combinations = 1;
    for (int i = 0; i < length; ++i) combinations *= 4;
    for (int code = 0; code < combinations; ++code) {
      int cursor = code;
      ByteRange range;
      for (int i = 0; i < length; ++i) {
        const int digit = cursor % 4;
        cursor /= 4;
        range.push_back(range_values[static_cast<std::size_t>(digit)]);
      }
      for (std::size_t file_index = 0; file_index < range_files.size();
           ++file_index) {
        const bool covers =
            ByteRangeCoversAll(range, range_files[file_index]);
        digest = MixSignatureDigest(digest, 0);
        digest = MixSignatureDigest(digest, length);
        digest = MixSignatureDigest(digest, code);
        digest = MixSignatureDigest(
            digest, static_cast<std::int64_t>(file_index));
        digest = MixSignatureDigest(digest, covers ? 1 : 0);
        ++range_cases;
      }
    }
  }

  const std::vector<ByteRange> options{
      ByteRange{},
      ByteRange{0, 0, 0, 0},
      ByteRange{0, 1, 0, 2},
      ByteRange{1, 0, 0, 2},
      ByteRange{0, 0, 1, 1},
      ByteRange{0, 0, -1, 3},
      ByteRange{0, 0, 2},
  };
  const std::array<std::int64_t, 3> status_files{{0, 2, 3}};
  for (int raw_length = 0; raw_length <= 3; ++raw_length) {
    int raw_combinations = 1;
    for (int i = 0; i < raw_length; ++i) raw_combinations *= 7;
    for (int raw_code = 0; raw_code < raw_combinations; ++raw_code) {
      int raw_cursor = raw_code;
      std::vector<ByteRange> raw;
      for (int i = 0; i < raw_length; ++i) {
        const int digit = raw_cursor % 7;
        raw_cursor /= 7;
        raw.push_back(options[static_cast<std::size_t>(digit)]);
      }
      for (int verdict_length = 0; verdict_length <= 3; ++verdict_length) {
        const int verdict_combinations = 1 << verdict_length;
        for (int verdict_code = 0; verdict_code < verdict_combinations;
             ++verdict_code) {
          int verdict_cursor = verdict_code;
          std::vector<bool> verified;
          for (int i = 0; i < verdict_length; ++i) {
            verified.push_back(verdict_cursor % 2 != 0);
            verdict_cursor /= 2;
          }
          for (std::size_t file_index = 0;
               file_index < status_files.size(); ++file_index) {
            const SignatureStatus status = SignatureStatusOf(
                raw, status_files[file_index], verified);
            digest = MixSignatureDigest(digest, 1);
            digest = MixSignatureDigest(digest, raw_length);
            digest = MixSignatureDigest(digest, raw_code);
            digest = MixSignatureDigest(digest, verdict_length);
            digest = MixSignatureDigest(digest, verdict_code);
            digest = MixSignatureDigest(
                digest, static_cast<std::int64_t>(file_index));
            digest = MixSignatureDigest(
                digest, static_cast<std::int64_t>(status));
            ++status_cases;
          }
        }
      }
    }
  }

  const std::array<std::string_view, 4> statuses{
      {"none", "valid", "partial", "NONE"}};
  for (std::size_t status_index = 0; status_index < statuses.size();
       ++status_index) {
    for (int certified = 0; certified <= 1; ++certified) {
      const bool incremental =
          NeedsIncrementalSave(statuses[status_index], certified != 0);
      digest = MixSignatureDigest(digest, 2);
      digest = MixSignatureDigest(
          digest, static_cast<std::int64_t>(status_index));
      digest = MixSignatureDigest(digest, certified);
      digest = MixSignatureDigest(digest, incremental ? 1 : 0);
      ++save_cases;
    }
  }

  std::printf(
      "signature parity ranges=%llu statuses=%llu saves=%llu digest=%08x\n",
      static_cast<unsigned long long>(range_cases),
      static_cast<unsigned long long>(status_cases),
      static_cast<unsigned long long>(save_cases),
      static_cast<unsigned int>(digest));
  return Pin("the exhaustive signature status digest matches Dart",
             range_cases == 8190u && status_cases == 18000u &&
                 save_cases == 8u && digest == 0xa1cee45cu);
}

bool TestPdfFileNameExamples() {
  return Pin("the portable PDF base name keeps the Dart examples",
             PdfFileBaseName("a.pdf.pdf") == "a.pdf" &&
                 PdfFileBaseName("dir/a.pdf") == "a" &&
                 PdfFileBaseName("dir\\a.PDF") == "a" &&
                 PdfFileBaseName(".pdf").empty() &&
                 PdfFileBaseName("dir/").empty() &&
                 PdfFileBaseName("dir\\").empty() &&
                 PdfFileBaseName("\xC3\xA9.pdf") == "\xC3\xA9" &&
                 PdfFileBaseName("\xF0\x9F\x93\x84.PDF") ==
                     "\xF0\x9F\x93\x84" &&
                 PdfFileBaseName("a.pdf ") == "a.pdf " &&
                 PdfFileBaseName("a.pdf.bak") == "a.pdf.bak");
}

bool TestPdfFileNameDigest() {
  std::uint32_t digest = 2166136261u;
  std::uint64_t cases = 0;
  const auto mix_byte = [&digest](std::uint32_t value) {
    digest ^= value;
    digest *= 16777619u;
  };
  const auto mix_report = [&](const std::string& raw) {
    for (const unsigned char c : raw) mix_byte(c);
    mix_byte(0u);
    const std::string output = PdfFileBaseName(raw);
    for (const unsigned char c : output) mix_byte(c);
    mix_byte(0u);
    ++cases;
  };

  const std::array<std::string, 23> fixed{{
      "",
      "a",
      "a.pdf",
      "a.PDF",
      "a.PdF",
      "a.pdf.pdf",
      ".pdf",
      ".PDF",
      "pdf",
      "a.pdf.bak",
      "a.pdfpdf",
      "dir/a.pdf",
      "dir\\a.PDF",
      "dir/",
      "dir\\",
      "/a.pdf",
      "\\a.pdf",
      "\xC3\xA9.pdf",
      "\xF0\x9F\x93\x84.PDF",
      "dir/\xC3\xA9.PdF",
      "a.pDf ",
      "a.pdf ",
      " a.pdf",
  }};
  for (const auto& raw : fixed) mix_report(raw);

  const std::array<char, 7> alphabet{{'a', '.', 'p', 'd', 'f', '/', '\\'}};
  std::function<void(const std::string&, int)> walk =
      [&](const std::string& prefix, int remaining) {
        mix_report(prefix);
        if (remaining == 0) return;
        for (const char c : alphabet) walk(prefix + c, remaining - 1);
      };
  walk("", 6);

  return Pin("the portable PDF base name matches all 137280 scenarios",
             cases == 137280u && digest == 0x308802e7u);
}

std::uint32_t MixPixelByte(std::uint32_t hash, std::uint32_t value) {
  return (hash ^ value) * 16777619u;
}

std::uint32_t MixPixelDouble(std::uint32_t hash, double value) {
  if (std::isnan(value)) return MixPixelByte(hash, 0u);
  if (std::isinf(value)) {
    return MixPixelByte(hash, std::signbit(value) ? 2u : 1u);
  }
  hash = MixPixelByte(hash, 3u);
  std::uint64_t bits = 0;
  static_assert(sizeof(bits) == sizeof(value), "unexpected double size");
  static_assert(std::numeric_limits<double>::is_iec559,
                "pixel parity requires IEEE-754 doubles");
  std::memcpy(&bits, &value, sizeof(bits));
  for (int byte = 0; byte < 8; ++byte) {
    hash = MixPixelByte(
        hash, static_cast<std::uint32_t>((bits >> (byte * 8)) & 0xffu));
  }
  return hash;
}

std::uint32_t MixPixelReport(std::uint32_t hash, int tag, double left,
                             double right, double output) {
  hash = MixPixelByte(hash, static_cast<std::uint32_t>(tag));
  hash = MixPixelDouble(hash, left);
  hash = MixPixelDouble(hash, right);
  hash = MixPixelDouble(hash, output);
  return MixPixelByte(hash, 0u);
}

bool TestPixelSnapExamples() {
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const double inf = std::numeric_limits<double>::infinity();
  bool ok = Pin("pixel snap rounds halfway cases away from zero",
                SnapPx(12.5, 1.0) == 13.0 &&
                    SnapPx(-12.5, 1.0) == -13.0 &&
                    SnappedInkHeight(11.0, 1.0) == 12.0 / 11.0 &&
                    lestang::pdf_render::kInkCenteredHeight == 1.125);
  ok = Pin("invalid pixel ratios return the logical value untouched",
           SnapPx(12.0, 0.0) == 12.0 && SnapPx(12.0, -0.0) == 12.0 &&
               SnapPx(12.0, -1.0) == 12.0 &&
               SnapPx(12.0, nan) == 12.0 &&
               SnapPx(12.0, inf) == 12.0) &&
       ok;
  ok = Pin("pixel snap preserves signed zero and hairline infinities",
           std::signbit(SnapPx(-0.0, 1.0)) &&
               std::isinf(HairlineOf(0.0)) &&
               !std::signbit(HairlineOf(0.0)) &&
               std::isinf(HairlineOf(-0.0)) &&
               std::signbit(HairlineOf(-0.0))) &&
       ok;
  return ok;
}

bool TestPixelSnapDigest() {
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const double inf = std::numeric_limits<double>::infinity();
  std::uint32_t digest = 2166136261u;
  std::uint64_t cases = 0;
  const auto mix_report = [&](int tag, double left, double right,
                              double output) {
    digest = MixPixelReport(digest, tag, left, right, output);
    ++cases;
  };

  const double snap_fixed[24][2] = {
      {12.375, 1.0},
      {12.5, 1.0},
      {-12.5, 1.0},
      {12.25, 2.0},
      {12.26, 2.0},
      {9.6, 1.25},
      {10.0, 1.25},
      {10.1, 1.25},
      {0.49, 1.0},
      {0.5, 1.0},
      {-0.5, 1.0},
      {-0.49, 1.0},
      {1e20, 1.5},
      {1e-20, 1.5},
      {-0.0, 1.0},
      {12.0, 0.0},
      {12.0, -1.0},
      {12.0, nan},
      {12.0, inf},
      {12.0, -inf},
      {12.0, -0.0},
      {nan, 1.0},
      {inf, 1.0},
      {-inf, 1.0},
  };
  for (const auto& pair : snap_fixed) {
    mix_report(0, pair[0], pair[1], SnapPx(pair[0], pair[1]));
  }
  for (int i = -160; i <= 160; ++i) {
    for (int j = 1; j <= 32; ++j) {
      const double logical = static_cast<double>(i) / 8.0;
      const double dpr = static_cast<double>(j) / 8.0;
      mix_report(0, logical, dpr, SnapPx(logical, dpr));
    }
  }

  const double ink_fixed[13][2] = {
      {11.0, 1.0}, {11.0, 1.5}, {10.0, 1.25}, {12.0, 2.0},
      {11.0, 0.0}, {11.0, -1.0}, {11.0, nan},  {11.0, inf},
      {0.0, 1.0},  {-0.0, 1.0},  {nan, 1.0},   {inf, 1.0},
      {-inf, 1.0},
  };
  for (const auto& pair : ink_fixed) {
    mix_report(1, pair[0], pair[1], SnappedInkHeight(pair[0], pair[1]));
  }
  const double ink_sizes[6] = {10.0, 11.0, 12.0, 13.0, 15.0, 16.0};
  for (const double size : ink_sizes) {
    for (int j = 1; j <= 32; ++j) {
      const double dpr = static_cast<double>(j) / 8.0;
      mix_report(1, size, dpr, SnappedInkHeight(size, dpr));
    }
  }

  const double hair_fixed[9] = {1.0, 1.5, 2.0, 0.0, -0.0,
                                -1.0, nan, inf, -inf};
  for (const double dpr : hair_fixed) {
    mix_report(2, dpr, 0.0, HairlineOf(dpr));
  }
  for (int j = 1; j <= 32; ++j) {
    const double dpr = static_cast<double>(j) / 8.0;
    mix_report(2, dpr, 0.0, HairlineOf(dpr));
  }

  std::printf("pixel snap parity cases=%llu digest=%08x\n",
              static_cast<unsigned long long>(cases),
              static_cast<unsigned int>(digest));
  return Pin("the portable pixel snap matches all 10542 scenarios",
             cases == 10542u && digest == 0xf777f53au);
}

}  // namespace

int main() {
  // Run every group even after a failure: one red pin must not hide the
  // diagnostics of the other portable contracts.
  const bool descriptors = TestDescriptorAndBuffer();
  const bool crops = TestFractionalCropsAndScale();
  const bool bytes = TestByteOrderOrientationAndVersions();
  const bool pool_examples = TestPoolPolicyExamples();
  const bool pool_digest = TestPoolPolicyDigest();
  const bool layer_examples = TestLayerOrderExamples();
  const bool layer_digest = TestLayerOrderDigest();
  const bool signature_examples = TestSignatureExamples();
  const bool signature_digest = TestSignatureDigest();
  const bool file_name_examples = TestPdfFileNameExamples();
  const bool file_name_digest = TestPdfFileNameDigest();
  const bool pixel_examples = TestPixelSnapExamples();
  const bool pixel_digest = TestPixelSnapDigest();
  const bool ok = descriptors && crops && bytes && pool_examples &&
                  pool_digest && layer_examples && layer_digest &&
                  signature_examples && signature_digest &&
                  file_name_examples && file_name_digest &&
                  pixel_examples && pixel_digest;
  std::printf("%s pdf_render_contract_smoke\n", ok ? "OK" : "NOT OK");
  return ok ? 0 : 1;
}
