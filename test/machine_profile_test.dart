/* The tests of the machine profile and the power probes ( lot
   242 ): the tiers, the budgets and the pure parsers. No process,
   no preference, everything runs on the VM.
    */
import 'dart:typed_data';
import 'package:flutter_test/flutter_test.dart';
import 'package:lestang_outils/core/machine_profile.dart';
import 'package:lestang_outils/core/power.dart';

void main() {
  group('machineTierOf', () {
    test('a small ram or two cores walk low', () {
      expect(machineTierOf(2048, 8), MachineTier.low);
      expect(machineTierOf(8192, 2), MachineTier.low);
      expect(machineTierOf(1024, 1), MachineTier.low);
    });
    test('a big ram or eight cores walk high', () {
      expect(machineTierOf(32768, 4), MachineTier.high);
      expect(machineTierOf(8192, 16), MachineTier.high);
    });
    test('the middle walks standard, a null ram never decides low', () {
      expect(machineTierOf(8192, 4), MachineTier.standard);
      expect(machineTierOf(null, 4), MachineTier.standard);
      expect(machineTierOf(null, 2), MachineTier.low);
    });
  });

  group('tileBudgetFor keeps the lot 231 road', () {
    test('the thresholds walk the ram', () {
      expect(tileBudgetFor(null), 96 * 1024 * 1024);
      expect(tileBudgetFor(16 * 1024), 256 * 1024 * 1024);
      expect(tileBudgetFor(8 * 1024), 128 * 1024 * 1024);
      expect(tileBudgetFor(4 * 1024), 64 * 1024 * 1024);
    });
  });

  group('budgetsFor', () {
    test('lot 610: the tier alone decides, no branch walks lighter', () {
      expect(budgetsFor(MachineTier.high, 32 * 1024, 3).poolSize, 3);
      expect(budgetsFor(MachineTier.high, 32 * 1024, 3).prefetch, isTrue);
      expect(budgetsFor(MachineTier.high, 32 * 1024, 3).tileBudgetBytes,
          256 * 1024 * 1024);
      expect(budgetsFor(MachineTier.low, 2 * 1024, 3).poolSize, 2);
    });
    test('the low tier keeps two shards and skips the prefetch', () {
      final b = budgetsFor(MachineTier.low, 2 * 1024, 3);
      expect(b.poolSize, 2);
      expect(b.prefetch, isFalse);
      expect(b.tileBudgetBytes, 64 * 1024 * 1024);
    });
    test('the standard and high tiers walk the lot 230 road', () {
      expect(budgetsFor(MachineTier.standard, 8 * 1024, 3).poolSize, 3);
      expect(budgetsFor(MachineTier.high, 32 * 1024, 4).prefetch, isTrue);
      expect(budgetsFor(MachineTier.standard, null, 2).poolSize, 2);
    });
    test('copyWith changes one field alone', () {
      final b = budgetsFor(MachineTier.high, null, 3);
      final c = b.copyWith(prefetch: false);
      expect(c.prefetch, isFalse);
      expect(c.poolSize, b.poolSize);
      expect(c.tileBudgetBytes, b.tileBudgetBytes);
    });
  });

  group('the power parsers', () {
    test('the sysfs status', () {
      expect(parseSysStatus('Discharging\n'), PowerSource.battery);
      expect(parseSysStatus('Charging\n'), PowerSource.mains);
      expect(parseSysStatus('Full\n'), PowerSource.mains);
    });
    test('the pmset line', () {
      expect(parsePmsetBatt('Now drawing from AC Power'),
          PowerSource.mains);
      expect(parsePmsetBatt('Now drawing from Battery Power'),
          PowerSource.battery);
      expect(parsePmsetBatt(''), PowerSource.unknown);
    });
    test('the windows power line', () {
      expect(parseWinPowerLine('Online\n'), PowerSource.mains);
      expect(parseWinPowerLine('Offline\r\n'), PowerSource.battery);
      expect(parseWinPowerLine('255'), PowerSource.unknown);
    });
  });

  group('tileBudgetUnderPressure ( lot 244 )', () {
    test('under one free gigabyte the cache keeps 32 mo at most', () {
      const gib = 1024 * 1024 * 1024;
      expect(tileBudgetUnderPressure(256 * 1024 * 1024, gib ~/ 2, 8 * gib),
          32 * 1024 * 1024);
      expect(tileBudgetUnderPressure(16 * 1024 * 1024, gib ~/ 2, 8 * gib),
          16 * 1024 * 1024);
    });
    test('above ninety percent of use the budget halves', () {
      const gib = 1024 * 1024 * 1024;
      expect(tileBudgetUnderPressure(200 * 1024 * 1024, gib, 16 * gib),
          100 * 1024 * 1024);
    });
    test('a calm machine or a silent one keeps its budget', () {
      const gib = 1024 * 1024 * 1024;
      expect(tileBudgetUnderPressure(200 * 1024 * 1024, 8 * gib, 16 * gib),
          200 * 1024 * 1024);
      expect(tileBudgetUnderPressure(200 * 1024 * 1024, null, null),
          200 * 1024 * 1024);
    });
  });

  // lot 609: the fit scale of a whole-page overview ask ( ADR 0017 ):
  // the lot 232 math walks as the CALLER'S OWN choice now, the same
  // expectations the protocol tests pinned before the ceiling left
  // the protocol.
  group('overviewScaleOf ( lot 609 )', () {
    test('a giant page fits its pixel budget', () {
      const budget = 16 * 1024 * 1024;
      final s = overviewScaleOf(20000, 20000, 1.0, budget);
      expect(s < 1.0, isTrue);
      expect(s, closeTo(0.2048, 0.0005));
      expect(20000 * 20000 * s * s <= budget + 1, isTrue);
    });
    test('a small page keeps its scale untouched', () {
      expect(overviewScaleOf(595, 842, 2.0, kOverviewTilePixels), 2.0);
      expect(overviewScaleOf(0, 842, 2.0, kOverviewTilePixels), 2.0);
      expect(overviewScaleOf(595, 842, 0.0, kOverviewTilePixels), 0.0);
    });
    test('the overview budget of the overview road answers four megapixels',
        () {
      expect(kOverviewTilePixels, 4 * 1024 * 1024);
    });
  });
  group('Lot 665: the C++ machine profile twin matches Dart', () {
    const mib = 1024 * 1024;
    const gib = 1024 * mib;
    const ramValues = <int?>[null, -1, 4095, 4096, 16383, 16384, 6144, 12288];
    const tileValues = <int?>[null, -1, 6143, 6144, 12287, 12288, 16383, 16384];
    const coreValues = <int>[-2, 0, 1, 2, 3, 7, 8, 16];
    const poolValues = <int>[-2, 0, 1, 2, 3, 4, 8];
    const tiers = <MachineTier>[
      MachineTier.low,
      MachineTier.standard,
      MachineTier.high,
    ];
    const copyOperations = <List<Object?>>[
      <Object?>[null, null, null],
      <Object?>[-7, null, null],
      <Object?>[null, 123, null],
      <Object?>[null, null, false],
      <Object?>[9, 456, true],
    ];
    const pressureBudgets = <int>[
      -3,
      -1,
      0,
      1,
      32 * mib - 1,
      32 * mib,
      32 * mib + 1,
      200 * mib,
      9223372036854775807,
    ];
    const pressureAvailable = <int?>[
      null,
      -1,
      0,
      gib - 1,
      gib,
      gib + 1,
      2 * gib,
      8 * gib,
      9223372036854775807,
    ];
    const pressureTotal = <int?>[
      null,
      -1,
      0,
      1,
      16 * gib,
      9223372036854775807,
    ];
    const directedPressure = <List<int>>[
      <int>[1717986917, 16 * gib],
      <int>[1717986918, 16 * gib],
      <int>[1717986919, 16 * gib],
      <int>[gib, 10 * gib],
      <int>[gib, 10 * gib + 1],
      <int>[gib, 10 * gib - 1],
    ];
    const directedBudgets = <int>[200 * mib, 200 * mib + 1];
    final dimValues = <double>[
      double.negativeInfinity,
      -1.0,
      -0.0,
      0.0,
      1.0,
      595.0,
      20000.0,
      double.infinity,
      double.nan,
    ];
    final scaleValues = <double>[
      double.negativeInfinity,
      -1.0,
      -0.0,
      0.0,
      0.5,
      1.0,
      2.0,
      double.infinity,
      double.nan,
    ];
    const overviewBudgets = <int>[-1, 0, 1, 4 * mib, 16 * mib, 1024 * mib];

    var digest = 2166136261;
    var cases = 0;

    void mixByte(int value) {
      digest = ((digest ^ value) * 16777619) & 0xffffffff;
    }

    void mixI64(int value) {
      final bytes = ByteData(8);
      bytes.setInt64(0, value, Endian.little);
      for (var index = 0; index < 8; index++) {
        mixByte(bytes.getUint8(index));
      }
    }

    void mixDouble(double value) {
      if (value.isNaN) {
        mixByte(0);
        return;
      }
      if (value == double.infinity) {
        mixByte(1);
        return;
      }
      if (value == double.negativeInfinity) {
        mixByte(2);
        return;
      }
      mixByte(3);
      final bytes = ByteData(8);
      bytes.setFloat64(0, value, Endian.little);
      for (var index = 0; index < 8; index++) {
        mixByte(bytes.getUint8(index));
      }
    }

    void mixOptionalI64(int? value) {
      if (value == null) {
        mixByte(0);
      } else {
        mixByte(1);
        mixI64(value);
      }
    }

    void mixOptionalBool(bool? value) {
      if (value == null) {
        mixByte(0);
      } else {
        mixByte(1);
        mixByte(value ? 1 : 0);
      }
    }

    void mixBudgets(PowerBudgets value) {
      mixI64(value.poolSize);
      mixI64(value.tileBudgetBytes);
      mixByte(value.prefetch ? 1 : 0);
    }

    test('the portable examples preserve the profile boundaries', () {
      expect(machineTierOf(4095, 8), MachineTier.low);
      expect(machineTierOf(null, 2), MachineTier.low);
      expect(machineTierOf(8192, 4), MachineTier.standard);
      expect(machineTierOf(16384, 4), MachineTier.high);
      expect(tileBudgetFor(6143), 64 * mib);
      expect(tileBudgetFor(6144), 128 * mib);
      expect(tileBudgetFor(null), 96 * mib);

      final low = budgetsFor(MachineTier.low, 2048, 3);
      expect(low.poolSize, 2);
      expect(low.tileBudgetBytes, 64 * mib);
      expect(low.prefetch, isFalse);
      final copied = low.copyWith(tileBudgetBytes: 123);
      expect(copied.poolSize, 2);
      expect(copied.tileBudgetBytes, 123);
      expect(copied.prefetch, isFalse);
      expect(low.tileBudgetBytes, 64 * mib);

      expect(overviewScaleOf(595, 842, 2.0, kOverviewTilePixels), 2.0);
      expect(tileBudgetUnderPressure(200 * mib, gib, 10 * gib), 200 * mib);
      expect(tileBudgetUnderPressure(200 * mib + 1, gib, 10 * gib + 1),
          100 * mib);
    });

    test('the exhaustive native and Dart digest is 0xda4ff092', () {
      digest = 2166136261;
      cases = 0;
      for (final ram in ramValues) {
        for (final cores in coreValues) {
          final output = machineTierOf(ram, cores);
          mixByte(1);
          mixOptionalI64(ram);
          mixI64(cores);
          mixByte(output.index);
          cases++;
        }
      }
      for (final ram in tileValues) {
        final output = tileBudgetFor(ram);
        mixByte(2);
        mixOptionalI64(ram);
        mixI64(output);
        cases++;
      }
      for (final tier in tiers) {
        for (final ram in ramValues) {
          for (final pool in poolValues) {
            final base = budgetsFor(tier, ram, pool);
            mixByte(3);
            mixByte(tier.index);
            mixOptionalI64(ram);
            mixI64(pool);
            mixBudgets(base);
            cases++;
            for (final operation in copyOperations) {
              final output = base.copyWith(
                poolSize: operation[0] as int?,
                tileBudgetBytes: operation[1] as int?,
                prefetch: operation[2] as bool?,
              );
              mixByte(4);
              mixBudgets(base);
              mixOptionalI64(operation[0] as int?);
              mixOptionalI64(operation[1] as int?);
              mixOptionalBool(operation[2] as bool?);
              mixBudgets(output);
              cases++;
            }
          }
        }
      }
      for (final budget in pressureBudgets) {
        for (final available in pressureAvailable) {
          for (final total in pressureTotal) {
            final output = tileBudgetUnderPressure(budget, available, total);
            mixByte(5);
            mixI64(budget);
            mixOptionalI64(available);
            mixOptionalI64(total);
            mixI64(output);
            cases++;
          }
        }
      }
      for (final budget in directedBudgets) {
        for (final pair in directedPressure) {
          final output = tileBudgetUnderPressure(budget, pair[0], pair[1]);
          mixByte(5);
          mixI64(budget);
          mixOptionalI64(pair[0]);
          mixOptionalI64(pair[1]);
          mixI64(output);
          cases++;
        }
      }
      for (final width in dimValues) {
        for (final height in dimValues) {
          for (final scale in scaleValues) {
            for (final budget in overviewBudgets) {
              final output = overviewScaleOf(width, height, scale, budget);
              mixByte(6);
              mixDouble(width);
              mixDouble(height);
              mixDouble(scale);
              mixI64(budget);
              mixDouble(output);
              cases++;
            }
          }
        }
      }

      expect(cases, 5952);
      expect(digest, 0xda4ff092);
    });
  });
}

