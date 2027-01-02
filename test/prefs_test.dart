/* Lot 582: the prefs family walks one file. Every original
   file keeps its header, its tests and its assertions
   verbatim below; its top-level declarations walk the
   top level of this file ( the lesson of the lot 581: a
   const demoted to a local of a closure reddens the
   analyze ), a colliding name walks the prefix of the
   original lot of its file. The ceiling pin of the
   living comment walks here too (2 sources, 311-582).
    */

import 'dart:typed_data';

import 'package:flutter_test/flutter_test.dart';
import 'package:lestang_outils/core/prefs_migration.dart';
import 'package:lestang_outils/core/prefs_union.dart';

void main() {
  group('prefs migration', () {
    // original file: prefs_migration_test.dart
    /* The pure half of the lot 264 and its repair of the lot 266: the
       keys the old identity carries, the walk of the prefixed names,
       the merge of the lists.  */
    test('a key the store owns keeps its own value', () {
      final moved = legacyKeysToMove({
        'langue',
        'raccourcis',
      }, {
        'flutter.langue': 'fr',
        'flutter.raccourcis': <String>['a'],
      });
      expect(moved, isEmpty);
    });

    test('a legacy file without keys moves nothing', () {
      final moved = legacyKeysToMove(<String>{}, <String, Object?>{});
      expect(moved, isEmpty);
    });

    test('the walk strips the prefix of the plugin', () {
      final moved = legacyKeysToMove(<String>{}, {
        'flutter.raccourcis': <String>['a'],
      });
      expect(moved.keys, ['raccourcis']);
    });

    test('a merged list walks the legacy twins in once', () {
      final merged = mergedStringList(
          <String>['a', 'b'], <String>['b', 'c']);
      expect(merged, ['a', 'b', 'c']);
    });

    test('the sweep names the keys that still wear the prefix', () {
      expect(
          phantomPrefixedKeys(
              <String>['raccourcis', 'flutter.raccourcis']),
          ['flutter.raccourcis']);
    });
  });

  group('prefs union', () {
    // original file: prefs_union_test.dart
    /* The pure half of the union store ( lot 267 ).
        */
    test('a change keeps every key of the disk', () {
      final out = applyUnionChange(
          {'flutter.a': 'x', 'flutter.b': true}, 'flutter.c', 3);
      expect(out.keys.toSet(), {'flutter.a', 'flutter.b', 'flutter.c'});
      expect(out['flutter.c'], 3);
    });

    test('a null change removes its key alone', () {
      final out = applyUnionChange(
          {'flutter.a': 'x', 'flutter.b': true}, 'flutter.b', null);
      expect(out.containsKey('flutter.b'), isFalse);
      expect(out['flutter.a'], 'x');
    });

    test('the disk map never hears the change', () {
      final disk = {'flutter.a': 'x'};
      applyUnionChange(disk, 'flutter.b', 1);
      expect(disk, {'flutter.a': 'x'});
    });

    test('the clear keeps the keys outside the prefix', () {
      final out = applyUnionClear({'flutter.a': 'x', 'other': 1});
      expect(out, {'other': 1});
    });
  });

  group('Lot 664: the C++ prefs union twin matches Dart', () {
    const keys = <String>['flutter.a', 'flutter.b', 'other', '', 'flutter.'];
    const operationKeys = <String>[
      'flutter.a',
      'flutter.b',
      'other',
      '',
      'flutter.',
      'flutter.c',
    ];

    Object? valueOf(int code) => const <Object?>[null, 0, 1, -1][code];

    var digest = 2166136261;
    var cases = 0;

    void mixByte(int value) {
      digest = ((digest ^ value) * 16777619) & 0xffffffff;
    }

    void mixInt(int value) {
      final bytes = ByteData(4);
      bytes.setInt32(0, value, Endian.little);
      for (var index = 0; index < 4; index++) {
        mixByte(bytes.getUint8(index));
      }
    }

    void mixString(String value) {
      // Every generated key is ASCII: code units and UTF-8 bytes are identical.
      for (final codeUnit in value.codeUnits) {
        mixByte(codeUnit);
      }
      mixByte(0);
    }

    void mixValue(Object? value) {
      if (value == null) {
        mixByte(0);
      } else {
        mixByte(1);
        mixInt(value as int);
      }
    }

    void mixMap(List<MapEntry<String, Object?>> entries) {
      mixByte(entries.length);
      for (final entry in entries) {
        mixString(entry.key);
        mixValue(entry.value);
      }
    }

    void reportChange(
        List<MapEntry<String, Object?>> before,
        String key,
        Object? operation,
        Map<String, Object?> output,
        Map<String, Object?> after) {
      mixByte(0);
      mixMap(before);
      mixString(key);
      if (operation == null) {
        mixByte(0);
      } else {
        mixByte(1);
        mixValue(operation);
      }
      mixMap(output.entries.toList());
      mixMap(after.entries.toList());
      mixByte(0);
      cases++;
    }

    void reportClear(List<MapEntry<String, Object?>> before,
        Map<String, Object?> output, Map<String, Object?> after) {
      mixByte(1);
      mixMap(before);
      mixMap(output.entries.toList());
      mixMap(after.entries.toList());
      mixByte(0);
      cases++;
    }

    void walkDisk(List<MapEntry<String, Object?>> entries) {
      final disk = Map<String, Object?>.fromEntries(entries);
      for (final key in operationKeys) {
        for (var code = 0; code < 4; code++) {
          final operation = valueOf(code);
          final output = applyUnionChange(disk, key, operation);
          reportChange(entries, key, operation, output, disk);
        }
      }
      final output = applyUnionClear(disk);
      reportClear(entries, output, disk);
    }

    test('the portable examples preserve order, nulls and the input map', () {
      final disk = <String, Object?>{'flutter.a': 1, 'other': null};
      final replaced = applyUnionChange(disk, 'flutter.a', 3);
      expect(replaced, <String, Object?>{'flutter.a': 3, 'other': null});
      expect(replaced.keys.toList(), <String>['flutter.a', 'other']);

      final appended = applyUnionChange(disk, 'flutter.c', 3);
      expect(appended.keys.toList(),
          <String>['flutter.a', 'other', 'flutter.c']);
      expect(appended['flutter.c'], 3);

      final removed = applyUnionChange(disk, 'flutter.a', null);
      expect(removed, <String, Object?>{'other': null});
      expect(removed.containsKey('other'), isTrue);

      final cleared = applyUnionClear(<String, Object?>{
        'flutter.': 1,
        'www.flutter.a': 2,
        '': 3,
        'other': null,
      });
      expect(cleared, <String, Object?>{
        'www.flutter.a': 2,
        '': 3,
        'other': null,
      });
      expect(cleared.keys.toList(), <String>['www.flutter.a', '', 'other']);
      expect(disk, <String, Object?>{'flutter.a': 1, 'other': null});
    });

    test('the exhaustive native and Dart digest is 0x40beab6e', () {
      digest = 2166136261;
      cases = 0;
      walkDisk(<MapEntry<String, Object?>>[]);
      for (var first = 0; first < keys.length; first++) {
        for (var firstValue = 0; firstValue < 4; firstValue++) {
          walkDisk(<MapEntry<String, Object?>>[
            MapEntry(keys[first], valueOf(firstValue)),
          ]);
        }
      }
      for (var first = 0; first < keys.length; first++) {
        for (var second = 0; second < keys.length; second++) {
          if (second == first) continue;
          for (var code = 0; code < 16; code++) {
            walkDisk(<MapEntry<String, Object?>>[
              MapEntry(keys[first], valueOf(code % 4)),
              MapEntry(keys[second], valueOf((code ~/ 4) % 4)),
            ]);
          }
        }
      }

      expect(cases, 8525);
      expect(digest, 0x40beab6e);
    });
  });

}
