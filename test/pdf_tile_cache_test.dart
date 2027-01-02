/* The byte budget LRU of the rendered tiles ( lot 231 ), the test
   suite walks the eviction without a worker: the budget drops the
   oldest tile first, a read refreshes the age, a tile bigger
   than the whole budget never enters.
    */
import 'dart:typed_data';

import 'package:flutter_test/flutter_test.dart';
import 'package:lestang_outils/render_worker/pdf_tile_cache.dart';

Uint8List _tile(int size) => Uint8List.fromList(List.filled(size, 7));

void main() {
  test('the budget evicts the oldest tile first', () {
    final c = TileLru(budgetBytes: 300);
    c.put('a', _tile(100));
    c.put('b', _tile(100));
    c.put('c', _tile(100));
    /* the newcomer d asks its room: a, the oldest, leaves */
    c.put('d', _tile(100));
    expect(c.get('a'), isNull);
    expect(c.get('b'), isNotNull);
    expect(c.get('c'), isNotNull);
    expect(c.get('d'), isNotNull);
    expect(c.totalBytes, 300);
  });

  test('a read refreshes the age of its tile', () {
    final c = TileLru(budgetBytes: 200);
    c.put('a', _tile(100));
    c.put('b', _tile(100));
    /* the scroll reads a again: b owns the age of the exit now */
    expect(c.get('a'), isNotNull);
    c.put('c', _tile(100));
    expect(c.get('b'), isNull);
    expect(c.get('a'), isNotNull);
    expect(c.get('c'), isNotNull);
  });

  test('a tile bigger than the whole budget never enters', () {
    final c = TileLru(budgetBytes: 100);
    c.put('giant', _tile(400));
    expect(c.length, 0);
    expect(c.totalBytes, 0);
    expect(c.get('giant'), isNull);
  });

  test('removeWhere drops a document and pays its bytes back', () {
    final c = TileLru(budgetBytes: 1000);
    c.put('doc1|1|0|false|800|full', _tile(100));
    c.put('doc1|2|0|false|800|full', _tile(100));
    c.put('doc2|1|0|false|800|full', _tile(100));
    c.removeWhere((k) => k.startsWith('doc1|'));
    expect(c.length, 1);
    expect(c.totalBytes, 100);
    expect(c.get('doc2|1|0|false|800|full'), isNotNull);
  });

  test('clear empties everything', () {
    final c = TileLru(budgetBytes: 1000);
    c.put('a', _tile(100));
    c.put('b', _tile(100));
    c.clear();
    expect(c.length, 0);
    expect(c.totalBytes, 0);
  });

  test('trimTo evicts the oldest tiles down to the cap ( lot 244 )', () {
    final c = TileLru(budgetBytes: 1000);
    c.put('a', _tile(100));
    c.put('b', _tile(100));
    c.put('c', _tile(100));
    c.trimTo(150);
    expect(c.totalBytes, 100);
    expect(c.get('a'), isNull);
    expect(c.get('c'), isNotNull);
  });

  group('Lot 659 portable tile cache twin', () {
    int fnv(int hash, int value) {
      var remaining = value;
      var mixed = hash;
      for (var byte = 0; byte < 8; byte++) {
        mixed ^= remaining & 0xff;
        mixed = (mixed * 16777619) & 0xffffffff;
        remaining >>= 8;
      }
      return mixed;
    }

    test('empty, negative and replacement boundaries stay explicit', () {
      final negative = TileLru(budgetBytes: -1);
      negative.put('a', _tile(0));
      expect(negative.length, 0);
      expect(negative.totalBytes, 0);
      expect(negative.get('a'), isNull);

      final zero = TileLru(budgetBytes: 0);
      zero.put('a', _tile(0));
      expect(zero.get('a'), isNotNull);
      expect(zero.get('a')!.lengthInBytes, 0);
      zero.put('b', _tile(1));
      expect(zero.length, 1);
      expect(zero.totalBytes, 0);
      expect(zero.get('b'), isNull);

      final preserved = TileLru(budgetBytes: 2);
      preserved.put('a', _tile(2));
      preserved.put('a', _tile(3));
      expect(preserved.get('a')!.lengthInBytes, 2);
      expect(preserved.length, 1);
      expect(preserved.totalBytes, 2);

      final replacement = TileLru(budgetBytes: 3);
      replacement.put('a', _tile(2));
      replacement.put('b', _tile(1));
      replacement.put('a', _tile(1));
      final keys = <String>[];
      replacement.removeWhere((key) {
        keys.add(key);
        return false;
      });
      expect(keys, ['b', 'a']);
      expect(replacement.length, 2);
      expect(replacement.totalBytes, 2);
      replacement.trimTo(-1);
      expect(replacement.length, 0);
      expect(replacement.totalBytes, 0);
    });

    test('the native and Dart caches share one exhaustive digest', () {
      var digest = 2166136261;
      var cases = 0;
      const budgets = [-1, 0, 2, 3];
      for (var configIndex = 0;
          configIndex < budgets.length;
          configIndex++) {
        for (var length = 0; length <= 4; length++) {
          final combinations = _pow16(length);
          for (var code = 0; code < combinations; code++) {
            var cursor = code;
            final ops = List<int>.generate(length, (_) {
              final op = cursor % 16;
              cursor ~/= 16;
              return op;
            });
            final cache = TileLru(budgetBytes: budgets[configIndex]);
            for (final op in ops) {
              _applyTileOp(cache, op);
            }

            final keys = <String>[];
            cache.removeWhere((key) {
              keys.add(key);
              return false;
            });
            final sizes = [
              _tileSize(cache.get('a')),
              _tileSize(cache.get('b')),
              _tileSize(cache.get('c')),
            ];
            final values = <int>[
              configIndex,
              length,
              code,
              cache.length,
              cache.totalBytes,
              keys.length,
            ];
            for (final key in keys) {
              values.addAll(key.codeUnits);
            }
            values.addAll(sizes);
            values.addAll([cache.length, cache.totalBytes]);
            for (final value in values) {
              digest = fnv(digest, value);
            }
            cases++;
          }
        }
      }
      expect(cases, 279620);
      expect(digest, 0xca330481);
    });
  });
}

int _tileSize(Uint8List? tile) => tile == null ? -1 : tile.lengthInBytes;

void _applyTileOp(TileLru cache, int op) {
  if (op <= 3) {
    const sizes = [0, 1, 2, 4];
    cache.put('a', _tile(sizes[op]));
    return;
  }
  if (op <= 5) {
    cache.put('b', _tile(op == 4 ? 1 : 2));
    return;
  }
  if (op <= 7) {
    cache.put('c', _tile(op == 6 ? 1 : 2));
    return;
  }
  if (op <= 10) {
    const keys = ['a', 'b', 'c'];
    cache.get(keys[op - 8]);
    return;
  }
  if (op <= 13) {
    const caps = [-1, 0, 1];
    cache.trimTo(caps[op - 11]);
    return;
  }
  if (op == 14) {
    cache.removeWhere((key) => key == 'a');
    return;
  }
  cache.clear();
}

int _pow16(int exponent) {
  var value = 1;
  for (var i = 0; i < exponent; i++) {
    value *= 16;
  }
  return value;
}
