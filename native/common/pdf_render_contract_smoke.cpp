/* Cross-platform parity smoke for the portable PDF render contract.
   SPDX-License-Identifier: MIT. */
#include "layer_order.h"
#include "pdf_pool_policy.h"
#include "pdf_render_contract.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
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
  const bool ok = descriptors && crops && bytes && pool_examples &&
                  pool_digest && layer_examples && layer_digest;
  std::printf("%s pdf_render_contract_smoke\n", ok ? "OK" : "NOT OK");
  return ok ? 0 : 1;
}
