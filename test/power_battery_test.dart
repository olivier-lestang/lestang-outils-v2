/* The battery probes of the lots 246 and 610: the pure parsers of
   the native map, the sysfs, pmset and the WMI outputs, kept for
   the display of the machine panel. No process, everything runs
   on the VM.
    */
import 'dart:convert';
import 'package:flutter_test/flutter_test.dart';
import 'package:lestang_outils/core/power.dart';

void main() {
  group('parseBatteryMap', () {
    test('a well formed map walks', () {
      final b = parseBatteryMap({'level': 45, 'charging': false});
      expect(b, isNotNull);
      expect(b!.level, 45);
      expect(b.charging, isFalse);
    });
    test('a broken map answers null', () {
      expect(parseBatteryMap(null), isNull);
      expect(parseBatteryMap({}), isNull);
      expect(parseBatteryMap({'level': 140, 'charging': true}), isNull);
      expect(parseBatteryMap({'level': '45', 'charging': true}), isNull);
    });
  });

  group('the sysfs capacity', () {
    test('a bare percent walks', () {
      expect(parseSysCapacity('87\n'), 87);
      expect(parseSysCapacity('101'), isNull);
      expect(parseSysCapacity('abc'), isNull);
    });
  });

  group('the pmset percent', () {
    test('the battery line carries its percent', () {
      const out = "Now drawing from 'Battery Power'\n"
          '49% remaining';
      expect(parsePmsetPercent(out), 49);
      expect(parsePmsetPercent('no percent'), isNull);
    });
  });

  group('the WMI charge remaining', () {
    test('the first line walks', () {
      expect(parseWinChargeRemaining('92\nOffline\n'), 92);
      expect(parseWinChargeRemaining('Offline\n'), isNull);
      expect(parseWinChargeRemaining('300'), isNull);
    });
  });

  group('Lot 668: the C++ power parser twins match Dart', () {
    BatteryInfo? batteryMapOf(bool present, int? level, bool? charging) {
      if (!present) return null;
      final map = <String, dynamic>{};
      if (level != null) map['level'] = level;
      if (charging != null) map['charging'] = charging;
      return parseBatteryMap(map);
    }

    var digest = 2166136261;
    var cases = 0;

    void mixByte(int value) {
      digest = ((digest ^ value) * 16777619) & 0xffffffff;
    }

    void mixU64(int value) {
      var remaining = value;
      for (var index = 0; index < 8; index++) {
        mixByte(remaining & 0xff);
        remaining >>= 8;
      }
    }

    void mixString(String value) {
      final bytes = utf8.encode(value);
      mixU64(bytes.length);
      for (final byte in bytes) {
        mixByte(byte);
      }
    }

    void mixOptionalInt(int? value) {
      if (value == null) {
        mixByte(0);
      } else {
        mixByte(1);
        mixByte(value < 0 ? 1 : 0);
        mixU64(value.abs());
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

    void mixSource(PowerSource value) {
      mixByte(value == PowerSource.battery
          ? 1
          : value == PowerSource.mains
              ? 2
              : 3);
    }

    void mixBattery(BatteryInfo? value) {
      if (value == null) {
        mixByte(0);
      } else {
        mixByte(1);
        mixU64(value.level);
        mixByte(value.charging ? 1 : 0);
      }
    }

    const statusLeading = <String>['', ' ', '\t', '\u00a0'];
    const statusCore = <String>[
      '',
      'Discharging',
      'discharging',
      'Charging',
      'Full',
      'Not charging',
      'Discharging ',
      ' Discharging',
    ];
    const statusSuffix = <String>['', '\n', '\r\n', '\ufeff'];
    const pmsetPrefix = <String>[
      '',
      "Now drawing from '",
      'AC Power and ',
      '\u00e9',
    ];
    const pmsetAc = <String>[
      '',
      'AC Power',
      'ac power',
      'XAC PowerY',
      'AC  Power',
    ];
    const pmsetBattery = <String>[
      '',
      'Battery Power',
      'battery power',
      'XBattery PowerY',
      'Battery  Power',
    ];
    const pmsetSuffix = <String>['', '\n'];
    const winLeading = <String>['', ' ', '\t', '\u00a0'];
    const winOnline = <String>[
      '',
      'Online',
      'Offline',
      'Online Offline',
      'online',
    ];
    const winOffline = <String>[
      '',
      'Offline',
      'XOfflineY',
      'Offline Online',
      'offline',
    ];
    const winSuffix = <String>['', '\r\n'];
    const capLeading = <String>['', ' ', '\t', '\u00a0'];
    const capNumber = <String>[
      '',
      '0',
      '00',
      '5',
      '+5',
      '-0',
      '-1',
      '100',
      '101',
      '0x50',
      '0X64',
      '1.0',
    ];
    const capTrailing = <String>['', '\n', ' ', '\ufeff'];
    const capTail = <String>['', 'abc', '%'];
    const percentPrefix = <String>['', 'Battery', '\u00e9', '1'];
    const percentNumber = <String>[
      '',
      '0',
      '5',
      '49',
      '100',
      '101',
      '0005',
      '1f',
      '\uff11\uff12',
      '999999999999999999999',
    ];
    const percentSeparator = <String>['%', ' %', 'x%'];
    const percentSuffix = <String>['', ' remaining', '% 50%'];
    const chargeLeading = <String>['', ' ', '\n', '\u00a0'];
    const chargeFirst = <String>[
      '',
      '0',
      '5',
      '+5',
      '-1',
      '100',
      '101',
      '0x50',
      'abc',
      '1.0',
    ];
    const chargeMiddle = <String>['', '\n', '\r\n', ' '];
    const chargeSecond = <String>['', 'Offline', '60', '\n60'];
    const chargeTrailing = <String>['', '\n', '\ufeff'];
    const presentValues = <bool>[false, true];
    const levelValues = <int?>[
      null,
      -1,
      0,
      1,
      45,
      99,
      100,
      101,
      140,
      -100,
      7,
      50,
      75,
    ];
    const chargingValues = <bool?>[null, false, true];

    test('the portable examples preserve the directed Dart semantics', () {
      expect(parseSysStatus('\u2003Discharging\u2003'), PowerSource.battery);
      expect(parsePmsetBatt('Battery Power + AC Power'), PowerSource.mains);
      expect(parseWinPowerLine('Offline Online'), PowerSource.mains);
      expect(parseSysCapacity('0x50'), 80);
      expect(parseSysCapacity('0X64'), 100);
      expect(parsePmsetPercent('101% then 50%'), isNull);
      expect(parseWinChargeRemaining('\n92\nOffline'), 92);
      final valid = batteryMapOf(true, 45, false)!;
      expect(valid.level, 45);
      expect(valid.charging, isFalse);
      expect(batteryMapOf(true, 101, true), isNull);
    });

    test('the exhaustive native and Dart digest is 0x5ea5582e', () {
      digest = 2166136261;
      cases = 0;
      for (final leading in statusLeading) {
        for (final core in statusCore) {
          for (final suffix in statusSuffix) {
            final value = leading + core + suffix;
            mixByte(1);
            mixString(value);
            mixSource(parseSysStatus(value));
            cases++;
          }
        }
      }
      for (final prefix in pmsetPrefix) {
        for (final ac in pmsetAc) {
          for (final battery in pmsetBattery) {
            for (final suffix in pmsetSuffix) {
              final value = prefix + ac + '|' + battery + suffix;
              mixByte(2);
              mixString(value);
              mixSource(parsePmsetBatt(value));
              cases++;
            }
          }
        }
      }
      for (final leading in winLeading) {
        for (final online in winOnline) {
          for (final offline in winOffline) {
            for (final suffix in winSuffix) {
              final value = leading + online + '|' + offline + suffix;
              mixByte(3);
              mixString(value);
              mixSource(parseWinPowerLine(value));
              cases++;
            }
          }
        }
      }
      for (final leading in capLeading) {
        for (final number in capNumber) {
          for (final trailing in capTrailing) {
            for (final tail in capTail) {
              final value = leading + number + trailing + tail;
              mixByte(4);
              mixString(value);
              mixOptionalInt(parseSysCapacity(value));
              cases++;
            }
          }
        }
      }
      for (final prefix in percentPrefix) {
        for (final number in percentNumber) {
          for (final separator in percentSeparator) {
            for (final suffix in percentSuffix) {
              final value = prefix + number + separator + suffix;
              mixByte(5);
              mixString(value);
              mixOptionalInt(parsePmsetPercent(value));
              cases++;
            }
          }
        }
      }
      for (final leading in chargeLeading) {
        for (final first in chargeFirst) {
          for (final middle in chargeMiddle) {
            for (final second in chargeSecond) {
              for (final trailing in chargeTrailing) {
                final value = leading + first + middle + second + trailing;
                mixByte(6);
                mixString(value);
                mixOptionalInt(parseWinChargeRemaining(value));
                cases++;
              }
            }
          }
        }
      }
      for (final present in presentValues) {
        for (final level in levelValues) {
          for (final charging in chargingValues) {
            mixByte(7);
            mixByte(present ? 1 : 0);
            mixOptionalInt(level);
            mixOptionalBool(charging);
            mixBattery(batteryMapOf(present, level, charging));
            cases++;
          }
        }
      }

      expect(cases, 3462);
      expect(digest, 0x5ea5582e);
    });
  });
}
