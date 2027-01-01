/* Deterministic smoke tests for the common resource-limit policy.
    */
#include "resource_limits.h"
#include "respawn_policy.h"
#include "worker_measurement.h"
#include "worker_timeouts.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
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

  if (g_failures != 0) {
    std::fprintf(stderr, "resource limits smoke failed: %d pin(s)\n", g_failures);
    return 1;
  }
  std::fprintf(stderr, "resource limits smoke answered all its pins\n");
  return 0;
}