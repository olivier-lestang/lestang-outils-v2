/* Deterministic smoke tests for the common resource-limit policy.
    */
#include "machine_profile.h"
#include "pdf_tile_cache.h"
#include "power_parsers.h"
#include "prefs_union.h"
#include "resource_limits.h"
#include "respawn_policy.h"
#include "security_log_path.h"
#include "worker_death.h"
#include "worker_measurement.h"
#include "worker_timeouts.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void Pin(const char* name, bool condition) {
  if (condition) {
    std::fprintf(stderr, "OK %s\n", name);
  } else {
    std::fprintf(stderr, "NOT OK %s\n", name);
    ++g_failures;
  }
}

}  // namespace

int main() {
  using namespace lestang::sandbox;

  Pin("debug names", std::string(BuildModeName(BuildMode::kDebug)) == "debug");
  Pin("profile names",
      std::string(BuildModeName(BuildMode::kProfile)) == "profile");
  Pin("release names",
      std::string(BuildModeName(BuildMode::kRelease)) == "release");
  Pin("OCR role names", std::string(WorkerRoleName(WorkerRole::kOcr)) == "ocr");

  Pin("minimum memory is accepted", IsValidMemoryMiB(64));
  Pin("maximum memory is accepted", IsValidMemoryMiB(65536));
  Pin("small memory is rejected", !IsValidMemoryMiB(63));
  Pin("large memory is rejected", !IsValidMemoryMiB(65537));

  std::string error;
  Pin("zero limits use platform defaults",
      ValidateResourceLimits(ResourceLimits{}, &error));
  Pin("negative CPU is rejected",
      !ValidateResourceLimits(ResourceLimits{0, -1, 0, 0}, &error));
  Pin("negative input size is rejected",
      !ValidateResourceLimits(ResourceLimits{0, 0, -1, 0}, &error));
  Pin("negative process count is rejected",
      !ValidateResourceLimits(ResourceLimits{0, 0, 0, -1}, &error));
  ResourceLimits negative_wall_clock;
  negative_wall_clock.wall_clock_seconds = -1;
  Pin("negative wall clock is rejected",
      !ValidateResourceLimits(negative_wall_clock, &error));
  ResourceLimits negative_output;
  negative_output.max_output_bytes = -1;
  Pin("negative output size is rejected",
      !ValidateResourceLimits(negative_output, &error));
  Pin("invalid memory names the field",
      !ValidateResourceLimits(ResourceLimits{63, 0, 0, 0}, &error) &&
      error.find("memory_mib") != std::string::npos);

  // Windows release reference: one eighth of RAM, floor 256, ceiling 1024,
  // fallback 512 when the RAM probe fails. OCR Release and Profile instead
  // use the fixed 2734 MiB budget; Debug keeps its existing policy.
  Pin("release fallback", WindowsReferenceMemoryMiB(BuildMode::kRelease,
                                                     WorkerRole::kRender, 0) == 512);
  Pin("release floor",
      WindowsReferenceMemoryMiB(BuildMode::kRelease, WorkerRole::kRender, 1024) == 256);
  Pin("release eighth",
      WindowsReferenceMemoryMiB(BuildMode::kRelease, WorkerRole::kRender, 8192) == 1024);
  Pin("release ceiling",
      WindowsReferenceMemoryMiB(BuildMode::kRelease, WorkerRole::kRender, 65536) == 1024);
  Pin("OCR release fixed ceiling",
      WindowsReferenceMemoryMiB(BuildMode::kRelease, WorkerRole::kOcr, 65536) == 2734);
  Pin("OCR profile fixed ceiling",
      WindowsReferenceMemoryMiB(BuildMode::kProfile, WorkerRole::kOcr, 1024) == 2734);
  Pin("OCR release unknown RAM stays fixed",
      WindowsReferenceMemoryMiB(BuildMode::kRelease, WorkerRole::kOcr, 0) == 2734);
  Pin("profile uses release reference",
      WindowsReferenceMemoryMiB(BuildMode::kProfile, WorkerRole::kRender, 4096) == 512);

  // Windows debug reference: floor 1024, ordinary ceiling 2048, fallback 1024.
  Pin("debug fallback", WindowsReferenceMemoryMiB(BuildMode::kDebug,
                                                   WorkerRole::kRender, 0) == 1024);
  Pin("debug floor",
      WindowsReferenceMemoryMiB(BuildMode::kDebug, WorkerRole::kRender, 4096) == 1024);
  Pin("debug ordinary ceiling",
      WindowsReferenceMemoryMiB(BuildMode::kDebug, WorkerRole::kRender, 32768) == 2048);
  Pin("OCR debug can exceed the ordinary ceiling",
      WindowsReferenceMemoryMiB(BuildMode::kDebug, WorkerRole::kOcr, 32768) == 4096);
  Pin("OCR debug keeps the floor",
      WindowsReferenceMemoryMiB(BuildMode::kDebug, WorkerRole::kOcr, 4096) == 1024);

  Pin("platform default has no hard cap",
      IsMemoryCompatibilityOk(BuildMode::kRelease, WorkerRole::kRender, 8192, 0));
  Pin("platform equal to Windows is compatible",
      IsMemoryCompatibilityOk(BuildMode::kRelease, WorkerRole::kRender, 8192, 1024));
  Pin("platform below Windows is refused",
      !IsMemoryCompatibilityOk(BuildMode::kRelease, WorkerRole::kRender, 8192, 512));
  Pin("platform above Windows is compatible",
      IsMemoryCompatibilityOk(BuildMode::kRelease, WorkerRole::kRender, 8192, 2048));
  Pin("invalid platform memory is refused",
      !IsMemoryCompatibilityOk(BuildMode::kRelease, WorkerRole::kRender, 8192, 63));

  std::int64_t address_space_mib = 0;
  Pin("Linux default keeps the Windows reference",
      ResolveLinuxAddressSpaceMiB(BuildMode::kRelease, WorkerRole::kRender, 8192,
                                  0, &address_space_mib, &error) &&
          address_space_mib == 3072);
  Pin("Linux explicit reference is accepted",
      ResolveLinuxAddressSpaceMiB(BuildMode::kRelease, WorkerRole::kRender, 8192,
                                  1024, &address_space_mib, &error) &&
          address_space_mib == 3072);
  Pin("Linux explicit headroom is accepted",
      ResolveLinuxAddressSpaceMiB(BuildMode::kRelease, WorkerRole::kRender, 8192,
                                  2048, &address_space_mib, &error) &&
          address_space_mib == 5120);
  Pin("Linux below Windows is refused",
      !ResolveLinuxAddressSpaceMiB(BuildMode::kRelease, WorkerRole::kRender, 8192,
                                   512, &address_space_mib, &error) &&
          error.find("Windows compatibility reference") != std::string::npos);
  Pin("Linux debug fallback keeps the reference",
      ResolveLinuxAddressSpaceMiB(BuildMode::kDebug, WorkerRole::kRender, 0, 0,
                                  &address_space_mib, &error) &&
          address_space_mib == 3072);
  Pin("Linux OCR release fixed budget",
      ResolveLinuxAddressSpaceMiB(BuildMode::kRelease, WorkerRole::kOcr, 8192,
                                  0, &address_space_mib, &error) &&
          address_space_mib == 6492);
  Pin("Linux OCR profile fixed budget",
      ResolveLinuxAddressSpaceMiB(BuildMode::kProfile, WorkerRole::kOcr, 1024,
                                  0, &address_space_mib, &error) &&
          address_space_mib == 6492);
  Pin("Linux OCR debug keeps existing budget",
      ResolveLinuxAddressSpaceMiB(BuildMode::kDebug, WorkerRole::kOcr, 32768,
                                  0, &address_space_mib, &error) &&
          address_space_mib == 9216);
  Pin("Linux OCR release below fixed budget is refused",
      !ResolveLinuxAddressSpaceMiB(BuildMode::kRelease, WorkerRole::kOcr, 8192,
                                   1024, &address_space_mib, &error) &&
          error.find("Windows compatibility reference") != std::string::npos);
  Pin("Linux invalid build mode is refused",
      !ResolveLinuxAddressSpaceMiB(static_cast<BuildMode>(99),
                                   WorkerRole::kRender, 8192, 0,
                                   &address_space_mib, &error));

  // Every published job record keeps its build, origin, and UTC timestamp.
  JobMeasurement measurement;
  measurement.job_id = "ocr-001";
  measurement.timestamp_utc = "2026-12-21T22:15:00Z";
  measurement.os = "linux";
  measurement.role = WorkerRole::kOcr;
  measurement.build = BuildMode::kDebug;
  measurement.host.id = "linuxvm-01";
  measurement.host.kind = "vm";
  measurement.host.label = "LinuxVM";
  measurement.host.hypervisor = "UTM";
  measurement.host.physical_host = "MacBook Neo";
  measurement.host.cpu_arch = "arm64";
  measurement.host.os_version = "Ubuntu 26.04";
  measurement.host.runner_name = "MacVM-Linux-1";
  measurement.ram_mib = 8192;
  measurement.duration_ms = 1234;
  measurement.peak_memory_mib = 512;
  measurement.exit_code = 0;
  measurement.respawns = 0;
  measurement.timeout = false;
  measurement.sandbox = "landlock+seccomp";

  Pin("epoch timestamp is UTC", FormatUtcTimestamp(0) == "1970-01-01T00:00:00Z");
  Pin("measurement is valid", ValidateJobMeasurement(measurement, &error));
  const std::string json = MeasurementToJson(measurement);
  Pin("measurement keeps the build", json.find("\"build\": \"debug\"") != std::string::npos);
  Pin("measurement keeps the origin", json.find("\"physical_host\": \"MacBook Neo\"") != std::string::npos);
  Pin("measurement keeps UTC", json.find("\"timestamp_utc\": \"2026-12-21T22:15:00Z\"") != std::string::npos);
  Pin("measurement keeps the role", json.find("\"role\": \"ocr\"") != std::string::npos);
  Pin("JSON escapes quotes and newlines",
      JsonEscape("a\"b\\c\n") == "a\\\"b\\\\c\\n");

  JobMeasurement invalid = measurement;
  invalid.job_id = "hostile/job";
  Pin("hostile identifiers are refused", !ValidateJobMeasurement(invalid, &error));
  invalid = measurement;
  invalid.timestamp_utc = "2026-12-21 22:15:00";
  Pin("local timestamps are refused", !ValidateJobMeasurement(invalid, &error));
  invalid = measurement;
  invalid.host.kind = "unknown";
  Pin("unknown origins are refused", !ValidateJobMeasurement(invalid, &error));
  invalid = measurement;
  invalid.ram_mib = 0;
  Pin("unknown RAM is refused", !ValidateJobMeasurement(invalid, &error));

  // Lot 656: the portable twin of worker_timeouts.dart pins every clock
  // transition without changing the Dart production caller.
  const std::int64_t mib = 1024 * 1024;
  Pin("non-open requests keep the seventy second default",
      RequestTimeoutOf("render").count() == 70 &&
          RequestTimeoutOf("ping").count() == 70 &&
          RequestTimeoutOf("").count() == 70 &&
          RequestTimeoutOf("Open", mib).count() == 70 &&
          RequestTimeoutOf("open ", mib).count() == 70 &&
          RequestTimeoutOf("render", std::numeric_limits<std::int64_t>::max())
                  .count() == 70);
  Pin("the open clock clamps negative sizes and keeps its floor",
      RequestTimeoutOf("open", -5).count() == 70 &&
          RequestTimeoutOf("open", 0).count() == 70 &&
          RequestTimeoutOf("open", mib - 1).count() == 70);
  Pin("each whole mebibyte buys exactly one second",
      RequestTimeoutOf("open", mib).count() == 71 &&
          RequestTimeoutOf("open", mib + 1).count() == 71 &&
          RequestTimeoutOf("open", 2 * mib - 1).count() == 71 &&
          RequestTimeoutOf("open", 2 * mib).count() == 72 &&
          RequestTimeoutOf("open", 100 * mib).count() == 170 &&
          RequestTimeoutOf("open", 173 * mib).count() == 243);
  Pin("the ten minute cap wins at every large size",
      RequestTimeoutOf("open", 529 * mib).count() == 599 &&
          RequestTimeoutOf("open", 530 * mib).count() == 600 &&
          RequestTimeoutOf("open", 531 * mib).count() == 600 &&
          RequestTimeoutOf("open", 5120 * mib).count() == 600 &&
          RequestTimeoutOf("open", std::numeric_limits<std::int64_t>::max())
                  .count() == 600);

  {
    using lestang::sandbox::RespawnPolicy;
    using lestang::sandbox::RespawnTime;
    constexpr RespawnTime kMicros = 1000000;
    constexpr RespawnTime kDay = 24 * 60 * 60 * kMicros;
    constexpr RespawnTime kWindow = 10 * 60 * kMicros;
    constexpr RespawnTime kT0 = 0;
    RespawnPolicy p(kWindow, 5);
    Pin("a fresh respawn policy has no incident and no wait",
        p.IncidentCount(kT0) == 0 &&
            p.WaitBeforeNextSpawn(kT0) == 0 && !p.gave_up());
    p.RecordIncident(kT0);
    Pin("the first backoff is one second",
        p.WaitBeforeNextSpawn(kT0 + 200000) == 800000 &&
            p.WaitBeforeNextSpawn(kT0 + kMicros) == 0);
    p.RecordIncident(kT0 + 10 * kMicros);
    p.RecordIncident(kT0 + 20 * kMicros);
    p.RecordIncident(kT0 + 30 * kMicros);
    p.RecordIncident(kT0 + 40 * kMicros);
    const auto backoff_wait = p.WaitBeforeNextSpawn(kT0 + 41 * kMicros);
    p.RecordIncident(kT0 + 50 * kMicros);
    const auto expired_count = p.IncidentCount(kT0 + 2 * 365 * kDay);
    Pin("the backoff reaches thirty seconds and the cap is sticky",
        backoff_wait == 29 * kMicros && expired_count == 0 && p.gave_up() &&
            p.WaitBeforeNextSpawn(kT0 + 2 * 365 * kDay) ==
                lestang::sandbox::kRespawnGiveUpWait);
    RespawnPolicy windowed(kWindow, 5);
    for (int i = 0; i < 5; ++i) {
      windowed.RecordIncident(kT0 + 10 * i * 60 * kMicros);
    }
    const auto at_forty =
        windowed.IncidentCount(kT0 + 40 * 60 * kMicros);
    const auto at_fifty =
        windowed.IncidentCount(kT0 + 50 * 60 * kMicros);
    const auto past_fifty =
        windowed.IncidentCount(kT0 + 50 * 60 * kMicros + 1);
    Pin("the strict window prunes before counting",
        !windowed.gave_up() && at_forty == 2 && at_fifty == 1 &&
            past_fifty == 0);

    RespawnPolicy boundary(kWindow, 5);
    boundary.RecordIncident(kT0);
    const auto at_window = boundary.IncidentCount(kT0 + kWindow);
    const auto past_window = boundary.IncidentCount(kT0 + kWindow + 1);
    Pin("the window boundary is strict to one microsecond",
        at_window == 1 && past_window == 0);
    RespawnPolicy backoff(kWindow, 5);
    backoff.RecordIncident(kT0);
    Pin("the backoff boundary is exact to one microsecond",
        backoff.WaitBeforeNextSpawn(kT0 + kMicros - 1) == 1 &&
            backoff.WaitBeforeNextSpawn(kT0 + kMicros) == 0 &&
            backoff.WaitBeforeNextSpawn(kT0 + kMicros + 1) == 0);
    RespawnPolicy ordered(10 * kMicros, 5);
    ordered.RecordIncident(kT0 + 10 * kMicros);
    ordered.RecordIncident(kT0);
    const auto unordered_count = ordered.IncidentCount(kT0 + 20 * kMicros);
    const auto ordered_pruned =
        ordered.IncidentCount(kT0 + 20 * kMicros + 1);
    Pin("out-of-order timestamps keep their insertion order",
        unordered_count == 2 && ordered_pruned == 0);
    RespawnPolicy negative(-1, 0);
    negative.RecordIncident(kT0);
    Pin("negative configurations never revive",
        negative.gave_up() && negative.IncidentCount(kT0) == 0 &&
            negative.WaitBeforeNextSpawn(kT0) ==
                lestang::sandbox::kRespawnGiveUpWait);

    std::uint32_t digest = 2166136261u;
    std::uint64_t cases = 0;
    const std::array<std::array<std::int64_t, 2>, 5> configs{{
        {{kWindow, 5}},
        {{2 * kMicros, 2}},
        {{0, 1}},
        {{-1, 0}},
        {{kWindow, -1}},
    }};
    const std::array<int, 6> queries{{-1, 0, 1, 2, 10, 11}};
    for (std::size_t config_index = 0; config_index < configs.size();
         ++config_index) {
      const auto& config = configs[config_index];
      for (int length = 0; length <= 6; ++length) {
        int combinations = 1;
        for (int i = 0; i < length; ++i) combinations *= 3;
        for (int code = 0; code < combinations; ++code) {
          int cursor = code;
          std::array<int, 6> offsets{};
          for (int i = 0; i < length; ++i) {
            offsets[i] = cursor % 3 - 1;
            cursor /= 3;
          }
          for (std::size_t q1_index = 0; q1_index < queries.size();
               ++q1_index) {
            for (std::size_t q2_index = 0; q2_index < queries.size();
                 ++q2_index) {
              const int q1 = queries[q1_index];
              const int q2 = queries[q2_index];
              RespawnPolicy model(config[0], config[1]);
              const auto at = [](int seconds) -> RespawnTime {
                return seconds * lestang::sandbox::kRespawnMicrosPerSecond;
              };
              for (int i = 0; i < length; ++i) {
                model.RecordIncident(at(offsets[i]));
              }
              const auto count1 = static_cast<std::int64_t>(
                  model.IncidentCount(at(q1)));
              const auto wait = model.WaitBeforeNextSpawn(at(q2));
              const auto count2 = static_cast<std::int64_t>(
                  model.IncidentCount(at(q2)));
              const std::array<std::int64_t, 9> values{{
                  static_cast<std::int64_t>(config_index),
                  length,
                  code,
                  static_cast<std::int64_t>(q1_index),
                  static_cast<std::int64_t>(q2_index),
                  count1,
                  wait,
                  count2,
                  model.gave_up() ? 1 : 0,
              }};
              for (const auto value : values) {
                auto bits = static_cast<std::uint64_t>(value);
                for (int shift = 0; shift < 64; shift += 8) {
                  digest ^= static_cast<std::uint32_t>((bits >> shift) & 0xffu);
                  digest *= 16777619u;
                }
              }
              ++cases;
            }
          }
        }
      }
    }
    Pin("the portable respawn twin matches all 196740 scenarios",
        cases == 196740u && digest == 0xd7b7080eu);
  }

  {
    using lestang::pdf_render::TileLru;
    using lestang::pdf_render::TileBytes;
    const auto size_of = [](TileLru& cache,
                            const std::string& key) -> std::int64_t {
      const auto* bytes = cache.Get(key);
      return bytes == nullptr ? -1
                              : static_cast<std::int64_t>(bytes->size());
    };

    TileLru eviction(300);
    eviction.Put("a", TileBytes(100, 7));
    eviction.Put("b", TileBytes(100, 7));
    eviction.Put("c", TileBytes(100, 7));
    eviction.Put("d", TileBytes(100, 7));
    Pin("the tile LRU evicts the oldest tile first",
        eviction.Length() == 3 && eviction.TotalBytes() == 300 &&
            size_of(eviction, "a") == -1 && size_of(eviction, "b") == 100 &&
            size_of(eviction, "c") == 100 && size_of(eviction, "d") == 100);

    TileLru refreshed(200);
    refreshed.Put("a", TileBytes(100, 7));
    refreshed.Put("b", TileBytes(100, 7));
    size_of(refreshed, "a");
    refreshed.Put("c", TileBytes(100, 7));
    Pin("a tile read refreshes its age",
        size_of(refreshed, "b") == -1 && size_of(refreshed, "a") == 100 &&
            size_of(refreshed, "c") == 100);

    TileLru preserved(2);
    preserved.Put("a", TileBytes(2, 7));
    preserved.Put("a", TileBytes(3, 7));
    Pin("an oversized replacement leaves the old value untouched",
        preserved.Length() == 1 && preserved.TotalBytes() == 2 &&
            size_of(preserved, "a") == 2);
    TileLru zero(0);
    zero.Put("a", TileBytes());
    zero.Put("b", TileBytes(1, 7));
    Pin("a zero budget accepts empty tiles and refuses nonempty ones",
        zero.Length() == 1 && zero.TotalBytes() == 0 &&
            size_of(zero, "a") == 0 && size_of(zero, "b") == -1);
    TileLru negative(-1);
    negative.Put("a", TileBytes());
    Pin("a negative budget refuses every tile",
        negative.Length() == 0 && negative.TotalBytes() == 0 &&
            size_of(negative, "a") == -1);

    TileLru replacement(3);
    replacement.Put("a", TileBytes(2, 7));
    replacement.Put("b", TileBytes(1, 7));
    replacement.Put("a", TileBytes(1, 7));
    std::vector<std::string> replacement_keys;
    replacement.RemoveWhere([&](const std::string& key) {
      replacement_keys.push_back(key);
      return false;
    });
    Pin("a replacement pays its old bytes and rejuvenates its key",
        replacement_keys == std::vector<std::string>{"b", "a"} &&
            replacement.Length() == 2 && replacement.TotalBytes() == 2);
    replacement.TrimTo(-1);
    Pin("a negative trim empties the cache without a negative total",
        replacement.Length() == 0 && replacement.TotalBytes() == 0);
    replacement.Put("c", TileBytes(1, 7));
    replacement.Clear();
    Pin("clear empties the tile cache",
        replacement.Length() == 0 && replacement.TotalBytes() == 0 &&
            size_of(replacement, "c") == -1);

    std::uint32_t digest = 2166136261u;
    std::uint64_t cases = 0;
    const auto mix = [&digest](std::int64_t value) {
      auto bits = static_cast<std::uint64_t>(value);
      for (int byte = 0; byte < 8; ++byte) {
        digest ^= static_cast<std::uint32_t>(bits & 0xffu);
        digest *= 16777619u;
        bits >>= 8;
      }
    };
    const std::array<std::int64_t, 4> budgets{{-1, 0, 2, 3}};
    const std::array<int, 4> put_a_sizes{{0, 1, 2, 4}};
    const std::array<std::string, 3> tile_keys{{"a", "b", "c"}};
    const std::array<std::int64_t, 3> trim_caps{{-1, 0, 1}};
    for (std::size_t config_index = 0; config_index < budgets.size();
         ++config_index) {
      for (int length = 0; length <= 4; ++length) {
        int combinations = 1;
        for (int i = 0; i < length; ++i) combinations *= 16;
        for (int code = 0; code < combinations; ++code) {
          int cursor = code;
          std::array<int, 4> ops{};
          for (int i = 0; i < length; ++i) {
            ops[i] = cursor % 16;
            cursor /= 16;
          }
          TileLru cache(budgets[config_index]);
          for (int i = 0; i < length; ++i) {
            const int op = ops[i];
            if (op <= 3) {
              cache.Put("a", TileBytes(put_a_sizes[op], 7));
            } else if (op <= 5) {
              cache.Put("b", TileBytes(op == 4 ? 1 : 2, 7));
            } else if (op <= 7) {
              cache.Put("c", TileBytes(op == 6 ? 1 : 2, 7));
            } else if (op <= 10) {
              cache.Get(tile_keys[op - 8]);
            } else if (op <= 13) {
              cache.TrimTo(trim_caps[op - 11]);
            } else if (op == 14) {
              cache.RemoveWhere(
                  [](const std::string& key) { return key == "a"; });
            } else {
              cache.Clear();
            }
          }

          std::vector<std::string> keys;
          cache.RemoveWhere([&](const std::string& key) {
            keys.push_back(key);
            return false;
          });
          const std::array<std::int64_t, 3> sizes{{
              size_of(cache, "a"),
              size_of(cache, "b"),
              size_of(cache, "c"),
          }};
          mix(static_cast<std::int64_t>(config_index));
          mix(length);
          mix(code);
          mix(static_cast<std::int64_t>(cache.Length()));
          mix(cache.TotalBytes());
          mix(static_cast<std::int64_t>(keys.size()));
          for (const auto& key : keys) {
            for (const unsigned char c : key) mix(c);
          }
          for (const auto size : sizes) mix(size);
          mix(static_cast<std::int64_t>(cache.Length()));
          mix(cache.TotalBytes());
          ++cases;
        }
      }
    }
    Pin("the portable tile cache matches all 279620 scenarios",
        cases == 279620u && digest == 0xca330481u);
  }

  {
    Pin("named and raw exit codes keep the exact Dart report",
        DescribeExitCode(0xC0000409LL) ==
            "exit 3221226505 (0xC0000409, STATUS_STACK_BUFFER_OVERRUN)" &&
        DescribeExitCode(-1073740791LL) ==
            "exit -1073740791 (0xC0000409, STATUS_STACK_BUFFER_OVERRUN)" &&
        DescribeExitCode(42) == "exit 42 (0x0000002A)" &&
        DescribeExitCode(-1) == "exit -1 (0xFFFFFFFF)");

    std::uint32_t digest = 2166136261u;
    std::uint64_t cases = 0;
    const auto mix_byte = [&digest](std::uint32_t value) {
      digest ^= value;
      digest *= 16777619u;
    };
    const auto mix_int = [&](std::int64_t value) {
      auto bits = static_cast<std::uint64_t>(value);
      for (int byte = 0; byte < 8; ++byte) {
        mix_byte(static_cast<std::uint32_t>(bits & 0xffu));
        bits >>= 8;
      }
    };
    const auto mix_report = [&](std::int64_t raw) {
      mix_int(raw);
      const std::string report = DescribeExitCode(raw);
      for (const unsigned char c : report) mix_byte(c);
      mix_byte(0u);
      ++cases;
    };

    constexpr std::int64_t kWord = 0x100000000LL;
    for (std::int64_t code = 0; code < 65536; ++code) {
      mix_report(code);
      mix_report(code - kWord);
      mix_report(code + kWord);
    }
    const std::array<std::int64_t, 11> named_bases{{
        0xC0000409LL, 0xC0000005LL, 0xE06D7363LL, 0xC00000FDLL,
        0xC0000017LL, 0xC0000135LL, 0xC0000142LL, 0x80000003LL,
        0x80000000LL, 0xFFFFFFFFLL, 0x7FFFFFFFLL,
    }};
    for (const auto base : named_bases) {
      mix_report(base);
      mix_report(base - kWord);
      mix_report(base + kWord);
    }
    const std::array<std::int64_t, 10> extremes{{
        std::numeric_limits<std::int64_t>::min(),
        -0x100000001LL,
        -0x100000000LL,
        -1,
        0,
        1,
        0xFFFFFFFFLL,
        0x100000000LL,
        0x100000001LL,
        std::numeric_limits<std::int64_t>::max(),
    }};
    for (const auto raw : extremes) mix_report(raw);

    Pin("the portable exit-code report matches all 196651 scenarios",
        cases == 196651u && digest == 0x76a12d80u);
  }

  {
    using lestang::prefs::ApplyUnionChange;
    using lestang::prefs::ApplyUnionClear;
    using lestang::prefs::UnionMap;

    struct UnionValue {
      bool is_null;
      std::int32_t number;

      bool operator==(const UnionValue& other) const {
        return is_null == other.is_null &&
               (is_null || number == other.number);
      }
    };

    const auto engaged = [](std::int32_t number) -> std::optional<UnionValue> {
      return UnionValue{false, number};
    };
    const UnionMap<UnionValue> disk{
        {"flutter.a", UnionValue{false, 1}},
        {"other", UnionValue{true, 0}},
    };
    const auto original = disk;
    const auto replaced = ApplyUnionChange(disk, "flutter.a", engaged(3));
    Pin("a union replacement preserves order and the input map",
        replaced == UnionMap<UnionValue>{
                        {"flutter.a", UnionValue{false, 3}},
                        {"other", UnionValue{true, 0}},
                    } &&
            disk == original);
    const auto appended = ApplyUnionChange(disk, "flutter.c", engaged(3));
    Pin("a new union key appends at the end",
        appended == UnionMap<UnionValue>{
                        {"flutter.a", UnionValue{false, 1}},
                        {"other", UnionValue{true, 0}},
                        {"flutter.c", UnionValue{false, 3}},
                    });
    const auto removed = ApplyUnionChange(disk, "flutter.a", std::optional<UnionValue>{});
    Pin("a null union change removes only its key",
        removed == UnionMap<UnionValue>{{"other", UnionValue{true, 0}}} &&
            removed.front().value.is_null);
    const auto cleared = ApplyUnionClear(UnionMap<UnionValue>{
        {"flutter.", UnionValue{false, 1}},
        {"www.flutter.a", UnionValue{false, 2}},
        {"", UnionValue{false, 3}},
        {"other", UnionValue{true, 0}},
    });
    Pin("the union clear keeps only keys outside the exact prefix",
        cleared == UnionMap<UnionValue>{
                       {"www.flutter.a", UnionValue{false, 2}},
                       {"", UnionValue{false, 3}},
                       {"other", UnionValue{true, 0}},
                   });

    std::uint32_t digest = 2166136261u;
    std::uint64_t cases = 0;
    const auto mix_byte = [&digest](std::uint32_t value) {
      digest ^= value;
      digest *= 16777619u;
    };
    const auto mix_int = [&](std::int32_t value) {
      auto bits = static_cast<std::uint32_t>(value);
      for (int byte = 0; byte < 4; ++byte) {
        mix_byte(bits & 0xffu);
        bits >>= 8;
      }
    };
    const auto mix_string = [&](const std::string& value) {
      for (const unsigned char c : value) mix_byte(c);
      mix_byte(0u);
    };
    const auto mix_value = [&](const UnionValue& value) {
      if (value.is_null) {
        mix_byte(0u);
      } else {
        mix_byte(1u);
        mix_int(value.number);
      }
    };
    const auto mix_map = [&](const UnionMap<UnionValue>& entries) {
      mix_byte(static_cast<std::uint32_t>(entries.size()));
      for (const auto& entry : entries) {
        mix_string(entry.key);
        mix_value(entry.value);
      }
    };
    const auto mix_change = [&](const UnionMap<UnionValue>& before,
                                const std::string& key,
                                const std::optional<UnionValue>& operation,
                                const UnionMap<UnionValue>& output,
                                const UnionMap<UnionValue>& after) {
      mix_byte(0u);
      mix_map(before);
      mix_string(key);
      if (!operation.has_value()) {
        mix_byte(0u);
      } else {
        mix_byte(1u);
        mix_value(*operation);
      }
      mix_map(output);
      mix_map(after);
      mix_byte(0u);
      ++cases;
    };
    const auto mix_clear = [&](const UnionMap<UnionValue>& before,
                               const UnionMap<UnionValue>& output,
                               const UnionMap<UnionValue>& after) {
      mix_byte(1u);
      mix_map(before);
      mix_map(output);
      mix_map(after);
      mix_byte(0u);
      ++cases;
    };

    const std::array<std::string, 5> keys{{
        "flutter.a", "flutter.b", "other", "", "flutter.",
    }};
    const std::array<std::string, 6> operation_keys{{
        "flutter.a", "flutter.b", "other", "", "flutter.", "flutter.c",
    }};
    const auto disk_value = [](int code) {
      if (code == 0) return UnionValue{true, 0};
      return UnionValue{false, code == 1 ? 0 : (code == 2 ? 1 : -1)};
    };
    const auto operation_value = [](int code) -> std::optional<UnionValue> {
      if (code == 0) return std::nullopt;
      return UnionValue{false, code == 1 ? 0 : (code == 2 ? 1 : -1)};
    };
    const auto walk_disk = [&](const UnionMap<UnionValue>& entries) {
      for (const auto& key : operation_keys) {
        for (int code = 0; code < 4; ++code) {
          const auto operation = operation_value(code);
          const auto output = ApplyUnionChange(entries, key, operation);
          mix_change(entries, key, operation, output, entries);
        }
      }
      const auto output = ApplyUnionClear(entries);
      mix_clear(entries, output, entries);
    };

    walk_disk(UnionMap<UnionValue>{});
    for (std::size_t first = 0; first < keys.size(); ++first) {
      for (int first_value = 0; first_value < 4; ++first_value) {
        walk_disk(UnionMap<UnionValue>{
            {keys[first], disk_value(first_value)},
        });
      }
    }
    for (std::size_t first = 0; first < keys.size(); ++first) {
      for (std::size_t second = 0; second < keys.size(); ++second) {
        if (second == first) continue;
        for (int code = 0; code < 16; ++code) {
          walk_disk(UnionMap<UnionValue>{
              {keys[first], disk_value(code % 4)},
              {keys[second], disk_value((code / 4) % 4)},
          });
        }
      }
    }

    Pin("the portable prefs union matches all 8525 scenarios",
        cases == 8525u && digest == 0x40beab6eu);
  }

  {
    using lestang::profile::BudgetsFor;
    using lestang::profile::CopyBudgetsWith;
    using lestang::profile::MachineTier;
    using lestang::profile::MachineTierOf;
    using lestang::profile::OverviewScaleOf;
    using lestang::profile::PowerBudgets;
    using lestang::profile::TileBudgetFor;
    using lestang::profile::TileBudgetUnderPressure;

    constexpr std::int64_t profile_mib = 1024 * 1024;
    constexpr std::int64_t profile_gib = 1024 * profile_mib;
    Pin("the machine profile keeps its tier and tile thresholds",
        MachineTierOf(4095, 8) == MachineTier::low &&
        MachineTierOf(std::nullopt, 2) == MachineTier::low &&
        MachineTierOf(8192, 4) == MachineTier::standard &&
        MachineTierOf(16384, 4) == MachineTier::high &&
        TileBudgetFor(6143) == 64 * profile_mib &&
        TileBudgetFor(6144) == 128 * profile_mib &&
        TileBudgetFor(std::nullopt) == 96 * profile_mib);
    const PowerBudgets low_budget = BudgetsFor(MachineTier::low, 2048, 3);
    Pin("the low budget caps the pool and skips prefetch",
        low_budget == PowerBudgets{2, 64 * profile_mib, false} &&
        CopyBudgetsWith(low_budget, std::nullopt, 123, std::nullopt) ==
            PowerBudgets{2, 123, false});
    Pin("the overview keeps a fitting scale and the pressure line is strict",
        OverviewScaleOf(595, 842, 2.0,
                        lestang::profile::kOverviewTilePixels) == 2.0 &&
        TileBudgetUnderPressure(200 * profile_mib, profile_gib,
                                10 * profile_gib) == 200 * profile_mib &&
        TileBudgetUnderPressure(200 * profile_mib + 1, profile_gib,
                                10 * profile_gib + 1) == 100 * profile_mib);

    std::uint32_t digest = 2166136261u;
    std::uint64_t cases = 0;
    const auto mix_byte = [&digest](std::uint32_t value) {
      digest ^= value;
      digest *= 16777619u;
    };
    const auto mix_i64 = [&](std::int64_t value) {
      auto bits = static_cast<std::uint64_t>(value);
      for (int byte = 0; byte < 8; ++byte) {
        mix_byte(bits & 0xffu);
        bits >>= 8;
      }
    };
    const auto mix_double = [&](double value) {
      if (std::isnan(value)) {
        mix_byte(0u);
        return;
      }
      if (value == std::numeric_limits<double>::infinity()) {
        mix_byte(1u);
        return;
      }
      if (value == -std::numeric_limits<double>::infinity()) {
        mix_byte(2u);
        return;
      }
      mix_byte(3u);
      std::uint64_t bits = 0;
      static_assert(sizeof(bits) == sizeof(value), "double must be 64 bits");
      std::memcpy(&bits, &value, sizeof(bits));
      for (int byte = 0; byte < 8; ++byte) {
        mix_byte(bits & 0xffu);
        bits >>= 8;
      }
    };
    const auto mix_optional_i64 = [&](const std::optional<std::int64_t>& value) {
      if (!value.has_value()) {
        mix_byte(0u);
      } else {
        mix_byte(1u);
        mix_i64(*value);
      }
    };
    const auto mix_optional_bool = [&](const std::optional<bool>& value) {
      if (!value.has_value()) {
        mix_byte(0u);
      } else {
        mix_byte(1u);
        mix_byte(*value ? 1u : 0u);
      }
    };
    const auto mix_budgets = [&](const PowerBudgets& value) {
      mix_i64(value.pool_size);
      mix_i64(value.tile_budget_bytes);
      mix_byte(value.prefetch ? 1u : 0u);
    };

    const std::array<std::optional<std::int64_t>, 8> ram_values{{
        std::nullopt, -1, 4095, 4096, 16383, 16384, 6144, 12288,
    }};
    const std::array<std::optional<std::int64_t>, 8> tile_values{{
        std::nullopt, -1, 6143, 6144, 12287, 12288, 16383, 16384,
    }};
    const std::array<std::int64_t, 8> core_values{{
        -2, 0, 1, 2, 3, 7, 8, 16,
    }};
    const std::array<std::int64_t, 7> pool_values{{
        -2, 0, 1, 2, 3, 4, 8,
    }};
    const std::array<MachineTier, 3> tiers{{
        MachineTier::low, MachineTier::standard, MachineTier::high,
    }};

    for (const auto ram : ram_values) {
      for (const auto cores : core_values) {
        const auto output = MachineTierOf(ram, cores);
        mix_byte(1u);
        mix_optional_i64(ram);
        mix_i64(cores);
        mix_byte(static_cast<std::uint32_t>(output));
        ++cases;
      }
    }
    for (const auto ram : tile_values) {
      const auto output = TileBudgetFor(ram);
      mix_byte(2u);
      mix_optional_i64(ram);
      mix_i64(output);
      ++cases;
    }

    struct CopyOperation {
      std::optional<std::int64_t> pool;
      std::optional<std::int64_t> tile;
      std::optional<bool> prefetch;
    };
    const std::array<CopyOperation, 5> copy_operations{{
        {std::nullopt, std::nullopt, std::nullopt},
        {-7, std::nullopt, std::nullopt},
        {std::nullopt, 123, std::nullopt},
        {std::nullopt, std::nullopt, false},
        {9, 456, true},
    }};
    for (const auto tier : tiers) {
      for (const auto ram : ram_values) {
        for (const auto pool : pool_values) {
          const auto base = BudgetsFor(tier, ram, pool);
          mix_byte(3u);
          mix_byte(static_cast<std::uint32_t>(tier));
          mix_optional_i64(ram);
          mix_i64(pool);
          mix_budgets(base);
          ++cases;
          for (const auto& operation : copy_operations) {
            const auto output = CopyBudgetsWith(
                base, operation.pool, operation.tile, operation.prefetch);
            mix_byte(4u);
            mix_budgets(base);
            mix_optional_i64(operation.pool);
            mix_optional_i64(operation.tile);
            mix_optional_bool(operation.prefetch);
            mix_budgets(output);
            ++cases;
          }
        }
      }
    }

    const std::array<std::int64_t, 9> pressure_budgets{{
        -3, -1, 0, 1, 32 * profile_mib - 1, 32 * profile_mib,
        32 * profile_mib + 1, 200 * profile_mib,
        std::numeric_limits<std::int64_t>::max(),
    }};
    const std::array<std::optional<std::int64_t>, 9> pressure_available{{
        std::nullopt, -1, 0, profile_gib - 1, profile_gib, profile_gib + 1,
        2 * profile_gib, 8 * profile_gib,
        std::numeric_limits<std::int64_t>::max(),
    }};
    const std::array<std::optional<std::int64_t>, 6> pressure_total{{
        std::nullopt, -1, 0, 1, 16 * profile_gib,
        std::numeric_limits<std::int64_t>::max(),
    }};
    for (const auto budget : pressure_budgets) {
      for (const auto available : pressure_available) {
        for (const auto total : pressure_total) {
          const auto output = TileBudgetUnderPressure(budget, available, total);
          mix_byte(5u);
          mix_i64(budget);
          mix_optional_i64(available);
          mix_optional_i64(total);
          mix_i64(output);
          ++cases;
        }
      }
    }
    struct PressurePair {
      std::int64_t available;
      std::int64_t total;
    };
    const std::array<PressurePair, 6> directed_pressure{{
        {1717986917, 16 * profile_gib},
        {1717986918, 16 * profile_gib},
        {1717986919, 16 * profile_gib},
        {profile_gib, 10 * profile_gib},
        {profile_gib, 10 * profile_gib + 1},
        {profile_gib, 10 * profile_gib - 1},
    }};
    const std::array<std::int64_t, 2> directed_budgets{{
        200 * profile_mib, 200 * profile_mib + 1,
    }};
    for (const auto budget : directed_budgets) {
      for (const auto& pair : directed_pressure) {
        const auto output = TileBudgetUnderPressure(
            budget, pair.available, pair.total);
        mix_byte(5u);
        mix_i64(budget);
        mix_optional_i64(pair.available);
        mix_optional_i64(pair.total);
        mix_i64(output);
        ++cases;
      }
    }

    const auto infinity = std::numeric_limits<double>::infinity();
    const auto nan = std::numeric_limits<double>::quiet_NaN();
    const std::array<double, 9> dim_values{{
        -infinity, -1.0, -0.0, 0.0, 1.0, 595.0, 20000.0, infinity, nan,
    }};
    const std::array<double, 9> scale_values{{
        -infinity, -1.0, -0.0, 0.0, 0.5, 1.0, 2.0, infinity, nan,
    }};
    const std::array<std::int64_t, 6> overview_budgets{{
        -1, 0, 1, 4 * profile_mib, 16 * profile_mib, 1024 * profile_mib,
    }};
    for (const auto width : dim_values) {
      for (const auto height : dim_values) {
        for (const auto scale : scale_values) {
          for (const auto budget : overview_budgets) {
            const auto output = OverviewScaleOf(width, height, scale, budget);
            mix_byte(6u);
            mix_double(width);
            mix_double(height);
            mix_double(scale);
            mix_i64(budget);
            mix_double(output);
            ++cases;
          }
        }
      }
    }

    Pin("the portable machine profile matches all 5952 scenarios",
        cases == 5952u && digest == 0xda4ff092u);
  }

  {
    using lestang::security::SecurityLogPathOf;

    const auto windows = SecurityLogPathOf(
        "windows", "C:\\Users\\olivl\\AppData\\Roaming",
        std::nullopt, std::nullopt);
    Pin("the Windows security log keeps its roaming path",
        windows.has_value() &&
        *windows == "C:\\Users\\olivl\\AppData\\Roaming\\Lestang Outils\\security.log");
    const auto linux_state = SecurityLogPathOf(
        "linux", std::nullopt, "/home/user", "/tmp/state");
    const auto linux_home = SecurityLogPathOf(
        "linux", std::nullopt, "/", "");
    Pin("the Linux state wins and the home fallback keeps its slashes",
        linux_state.has_value() &&
        *linux_state == "/tmp/state/lestang/security.log" &&
        linux_home.has_value() &&
        *linux_home == "//.local/state/lestang/security.log");
    const auto unicode = SecurityLogPathOf(
        "windows", "\xC3\xA9", std::nullopt, std::nullopt);
    const auto unsupported = SecurityLogPathOf(
        "android", "X", "/data", "/state");
    Pin("the path twin preserves UTF-8 and unsupported platforms",
        unicode.has_value() &&
        *unicode == "\xC3\xA9\\Lestang Outils\\security.log" &&
        !unsupported.has_value());

    std::uint32_t digest = 2166136261u;
    std::uint64_t cases = 0;
    const auto mix_byte = [&digest](std::uint32_t value) {
      digest ^= value;
      digest *= 16777619u;
    };
    const auto mix_u64 = [&](std::uint64_t value) {
      for (int index = 0; index < 8; ++index) {
        mix_byte(value & 0xffu);
        value >>= 8;
      }
    };
    const auto mix_string = [&](const std::string& value) {
      mix_u64(value.size());
      for (const unsigned char byte : value) mix_byte(byte);
    };
    const auto mix_optional_string =
        [&](const std::optional<std::string>& value) {
          if (!value.has_value()) {
            mix_byte(0u);
          } else {
            mix_byte(1u);
            mix_string(*value);
          }
        };
    const auto mix_case = [&](const std::string& platform,
                              const std::optional<std::string>& appdata,
                              const std::optional<std::string>& home,
                              const std::optional<std::string>& state,
                              const std::optional<std::string>& output) {
      mix_string(platform);
      mix_optional_string(appdata);
      mix_optional_string(home);
      mix_optional_string(state);
      mix_optional_string(output);
    };

    const std::array<std::string, 9> platforms{{
        "windows", "macos", "linux", "android", "ios", "", "Windows",
        " linux ", "unknown",
    }};
    const std::array<std::optional<std::string>, 8> appdata_values{{
        std::nullopt, "", "C:\\Users\\olivl\\AppData\\Roaming", "C:\\",
        "relative", "\xC3\xA9", "A B", "X",
    }};
    const std::array<std::optional<std::string>, 8> home_values{{
        std::nullopt, "", "/Users/olivl", "/home/user", "/", "relative",
        "\xC3\xA9", "A B",
    }};
    const std::array<std::optional<std::string>, 8> state_values{{
        std::nullopt, "", "/home/user/.local/state", "/tmp/state", "/",
        "relative", "\xC3\xA9", "A B",
    }};
    for (const auto& platform : platforms) {
      for (const auto& appdata : appdata_values) {
        for (const auto& home : home_values) {
          for (const auto& state : state_values) {
            const auto output =
                SecurityLogPathOf(platform, appdata, home, state);
            mix_byte(1u);
            mix_case(platform, appdata, home, state, output);
            ++cases;
          }
        }
      }
    }

    struct PathCase {
      std::string platform;
      std::optional<std::string> appdata;
      std::optional<std::string> home;
      std::optional<std::string> state;
    };
    const std::array<PathCase, 12> directed{{
        {"windows", "C:\\", std::nullopt, std::nullopt},
        {"windows", "\xC3\xA9", std::nullopt, std::nullopt},
        {"macos", std::nullopt, "/", std::nullopt},
        {"macos", std::nullopt, "\xC3\xA9", std::nullopt},
        {"linux", std::nullopt, "/ignored", "/"},
        {"linux", std::nullopt, "/", ""},
        {"linux", std::nullopt, "relative", "relative"},
        {"linux", "C:\\ignored", "/home/user", std::nullopt},
        {"android", "X", "/data", "/state"},
        {"", "X", "/data", "/state"},
        {"Windows", "X", "/data", "/state"},
        {" linux ", "X", "/data", "/state"},
    }};
    for (const auto& test : directed) {
      const auto output = SecurityLogPathOf(
          test.platform, test.appdata, test.home, test.state);
      mix_byte(2u);
      mix_case(test.platform, test.appdata, test.home, test.state, output);
      ++cases;
    }

    Pin("the portable security log path matches all 4620 scenarios",
        cases == 4620u && digest == 0x185c4f20u);
  }

  {
    using lestang::power::BatteryInfo;
    using lestang::power::BatteryMapInput;
    using lestang::power::ParseBatteryMap;
    using lestang::power::ParsePmsetBatt;
    using lestang::power::ParsePmsetPercent;
    using lestang::power::ParseSysCapacity;
    using lestang::power::ParseSysStatus;
    using lestang::power::ParseWinChargeRemaining;
    using lestang::power::ParseWinPowerLine;
    using lestang::power::PowerSource;

    const auto unicode_status = ParseSysStatus(
        "\xE2\x80\x83" "Discharging" "\xE2\x80\x83");
    const auto capacity_hex = ParseSysCapacity("0x50");
    const auto capacity_upper_hex = ParseSysCapacity("0X64");
    const auto first_percent = ParsePmsetPercent("101% then 50%");
    const auto first_charge = ParseWinChargeRemaining("\n92\nOffline");
    const auto valid_battery = ParseBatteryMap(BatteryMapInput{true, 45, false});
    const auto invalid_battery = ParseBatteryMap(BatteryMapInput{true, 101, true});
    Pin("the portable sysfs parser preserves Unicode trim",
        unicode_status == PowerSource::battery);
    Pin("the portable pmset parser keeps AC priority",
        ParsePmsetBatt("Battery Power + AC Power") == PowerSource::mains);
    Pin("the portable Windows parser keeps Online priority",
        ParseWinPowerLine("Offline Online") == PowerSource::mains);
    Pin("the portable capacity parser reads lowercase hex",
        capacity_hex.value_or(-1) == 80);
    Pin("the portable capacity parser reads uppercase hex",
        capacity_upper_hex.value_or(-1) == 100);
    Pin("the portable pmset percent keeps the first invalid value",
        !first_percent.has_value());
    Pin("the portable WMI parser keeps the first line",
        first_charge.value_or(-1) == 92);
    Pin("the portable battery map keeps a valid value",
        valid_battery.has_value() && valid_battery->level == 45 &&
        !valid_battery->charging);
    Pin("the portable battery map refuses an invalid value",
        !invalid_battery.has_value());

    std::uint32_t digest = 2166136261u;
    std::uint64_t cases = 0;
    const auto mix_byte = [&digest](std::uint32_t value) {
      digest ^= value;
      digest *= 16777619u;
    };
    const auto mix_u64 = [&](std::uint64_t value) {
      for (int index = 0; index < 8; ++index) {
        mix_byte(value & 0xffu);
        value >>= 8;
      }
    };
    const auto mix_string = [&](const std::string& value) {
      mix_u64(value.size());
      for (const unsigned char byte : value) mix_byte(byte);
    };
    const auto mix_optional_int = [&](const std::optional<int>& value) {
      if (!value.has_value()) {
        mix_byte(0u);
      } else {
        mix_byte(1u);
        mix_byte(*value < 0 ? 1u : 0u);
        const auto magnitude = *value < 0
                                   ? -static_cast<std::int64_t>(*value)
                                   : static_cast<std::int64_t>(*value);
        mix_u64(static_cast<std::uint64_t>(magnitude));
      }
    };
    const auto mix_optional_bool = [&](const std::optional<bool>& value) {
      if (!value.has_value()) {
        mix_byte(0u);
      } else {
        mix_byte(1u);
        mix_byte(*value ? 1u : 0u);
      }
    };
    const auto mix_source = [&](PowerSource value) {
      mix_byte(value == PowerSource::battery
                   ? 1u
                   : value == PowerSource::mains ? 2u : 3u);
    };
    const auto mix_battery = [&](const std::optional<BatteryInfo>& value) {
      if (!value.has_value()) {
        mix_byte(0u);
      } else {
        mix_byte(1u);
        mix_u64(static_cast<std::uint64_t>(value->level));
        mix_byte(value->charging ? 1u : 0u);
      }
    };

    const std::array<std::string, 4> status_leading{{
        "", " ", "\t", "\xC2\xA0",
    }};
    const std::array<std::string, 8> status_core{{
        "", "Discharging", "discharging", "Charging", "Full",
        "Not charging", "Discharging ", " Discharging",
    }};
    const std::array<std::string, 4> status_suffix{{
        "", "\n", "\r\n", "\xEF\xBB\xBF",
    }};
    for (const auto& leading : status_leading) {
      for (const auto& core : status_core) {
        for (const auto& suffix : status_suffix) {
          const auto value = leading + core + suffix;
          mix_byte(1u);
          mix_string(value);
          mix_source(ParseSysStatus(value));
          ++cases;
        }
      }
    }

    const std::array<std::string, 4> pmset_prefix{{
        "", "Now drawing from '", "AC Power and ", "\xC3\xA9",
    }};
    const std::array<std::string, 5> pmset_ac{{
        "", "AC Power", "ac power", "XAC PowerY", "AC  Power",
    }};
    const std::array<std::string, 5> pmset_battery{{
        "", "Battery Power", "battery power", "XBattery PowerY",
        "Battery  Power",
    }};
    const std::array<std::string, 2> pmset_suffix{{"", "\n"}};
    for (const auto& prefix : pmset_prefix) {
      for (const auto& ac : pmset_ac) {
        for (const auto& battery : pmset_battery) {
          for (const auto& suffix : pmset_suffix) {
            const auto value = prefix + ac + "|" + battery + suffix;
            mix_byte(2u);
            mix_string(value);
            mix_source(ParsePmsetBatt(value));
            ++cases;
          }
        }
      }
    }

    const std::array<std::string, 4> win_leading{{
        "", " ", "\t", "\xC2\xA0",
    }};
    const std::array<std::string, 5> win_online{{
        "", "Online", "Offline", "Online Offline", "online",
    }};
    const std::array<std::string, 5> win_offline{{
        "", "Offline", "XOfflineY", "Offline Online", "offline",
    }};
    const std::array<std::string, 2> win_suffix{{"", "\r\n"}};
    for (const auto& leading : win_leading) {
      for (const auto& online : win_online) {
        for (const auto& offline : win_offline) {
          for (const auto& suffix : win_suffix) {
            const auto value = leading + online + "|" + offline + suffix;
            mix_byte(3u);
            mix_string(value);
            mix_source(ParseWinPowerLine(value));
            ++cases;
          }
        }
      }
    }

    const std::array<std::string, 4> cap_leading{{
        "", " ", "\t", "\xC2\xA0",
    }};
    const std::array<std::string, 12> cap_number{{
        "", "0", "00", "5", "+5", "-0", "-1", "100", "101",
        "0x50", "0X64", "1.0",
    }};
    const std::array<std::string, 4> cap_trailing{{
        "", "\n", " ", "\xEF\xBB\xBF",
    }};
    const std::array<std::string, 3> cap_tail{{"", "abc", "%"}};
    for (const auto& leading : cap_leading) {
      for (const auto& number : cap_number) {
        for (const auto& trailing : cap_trailing) {
          for (const auto& tail : cap_tail) {
            const auto value = leading + number + trailing + tail;
            mix_byte(4u);
            mix_string(value);
            mix_optional_int(ParseSysCapacity(value));
            ++cases;
          }
        }
      }
    }

    const std::array<std::string, 4> percent_prefix{{
        "", "Battery", "\xC3\xA9", "1",
    }};
    const std::array<std::string, 10> percent_number{{
        "", "0", "5", "49", "100", "101", "0005", "1f",
        "\xEF\xBC\x91\xEF\xBC\x92", "999999999999999999999",
    }};
    const std::array<std::string, 3> percent_separator{{"%", " %", "x%"}};
    const std::array<std::string, 3> percent_suffix{{
        "", " remaining", "% 50%",
    }};
    for (const auto& prefix : percent_prefix) {
      for (const auto& number : percent_number) {
        for (const auto& separator : percent_separator) {
          for (const auto& suffix : percent_suffix) {
            const auto value = prefix + number + separator + suffix;
            mix_byte(5u);
            mix_string(value);
            mix_optional_int(ParsePmsetPercent(value));
            ++cases;
          }
        }
      }
    }

    const std::array<std::string, 4> charge_leading{{
        "", " ", "\n", "\xC2\xA0",
    }};
    const std::array<std::string, 10> charge_first{{
        "", "0", "5", "+5", "-1", "100", "101", "0x50", "abc", "1.0",
    }};
    const std::array<std::string, 4> charge_middle{{
        "", "\n", "\r\n", " ",
    }};
    const std::array<std::string, 4> charge_second{{
        "", "Offline", "60", "\n60",
    }};
    const std::array<std::string, 3> charge_trailing{{
        "", "\n", "\xEF\xBB\xBF",
    }};
    for (const auto& leading : charge_leading) {
      for (const auto& first : charge_first) {
        for (const auto& middle : charge_middle) {
          for (const auto& second : charge_second) {
            for (const auto& trailing : charge_trailing) {
              const auto value =
                  leading + first + middle + second + trailing;
              mix_byte(6u);
              mix_string(value);
              mix_optional_int(ParseWinChargeRemaining(value));
              ++cases;
            }
          }
        }
      }
    }

    const std::array<bool, 2> present_values{{false, true}};
    const std::array<std::optional<int>, 13> level_values{{
        std::nullopt, -1, 0, 1, 45, 99, 100, 101, 140, -100, 7, 50, 75,
    }};
    const std::array<std::optional<bool>, 3> charging_values{{
        std::nullopt, false, true,
    }};
    for (const bool present : present_values) {
      for (const auto& level : level_values) {
        for (const auto& charging : charging_values) {
          mix_byte(7u);
          mix_byte(present ? 1u : 0u);
          mix_optional_int(level);
          mix_optional_bool(charging);
          mix_battery(ParseBatteryMap(BatteryMapInput{
              present, level, charging}));
          ++cases;
        }
      }
    }

    Pin("the portable power parser corpus counts 3462 scenarios",
        cases == 3462u);
    Pin("the portable power parsers match all 3462 scenarios",
        cases == 3462u && digest == 0x5ea5582eu);
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "resource limits smoke failed: %d pin(s)\n", g_failures);
    return 1;
  }
  std::fprintf(stderr, "resource limits smoke answered all its pins\n");
  return 0;
}