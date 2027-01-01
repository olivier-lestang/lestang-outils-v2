/* The pure policy of the pool of the render workers ( lot 230 ),
   the test suite walks every decision without a process: the size
   of the pool answers the cores of the machine, the routing keeps
   the page on stage on the front shard and spreads the rail on
   the calmest shard that holds the document.
   Lot 418: a shard that does not hold the document yet serves when
   the lazy flag says it can open it on demand.
   Lot 475: one document, one shard: the holder walks first, and the
   front opens a document no shard holds yet.
    */
import 'package:flutter_test/flutter_test.dart';
import 'package:lestang_outils/render_worker/pdf_pool_policy.dart';

void main() {
  test('the size of the pool follows the cores of the machine', () {
    expect(poolSizeFor(0), 2);
    expect(poolSizeFor(1), 2);
    expect(poolSizeFor(2), 2);
    expect(poolSizeFor(3), 2);
    expect(poolSizeFor(4), 3);
    expect(poolSizeFor(16), 3);
  });

  test('the page on stage walks the front shard', () {
    /* the stage never queues behind the rail: the front answers
       the page the user looks at even when it carries work */
    final pick = pickShard(
        front: 0,
        pri: 0,
        hasDoc: [true, true, true],
        dead: [false, false, false],
        pending: [4, 0, 0]);
    expect(pick, 0);
  });

  test('the neighbour of the implicit scrolling walks the front '
      'shard too', () {
    final pick = pickShard(
        front: 0,
        pri: 1,
        hasDoc: [true, true, true],
        dead: [false, false, false],
        pending: [2, 0, 0]);
    expect(pick, 0);
  });

  test('the rail walks the calmest shard that holds the document',
      () {
    final pick = pickShard(
        front: 0,
        pri: 2,
        hasDoc: [true, true, true],
        dead: [false, false, false],
        pending: [5, 1, 3]);
    expect(pick, 1);
  });

  test('the rail prefers a shard behind the front on a tie ( lot 429 )',
      () {
    /* the front walks first in the loop: with an idle front the
       equality of the pending count handed it the thumbnail, and the
       rail never filled behind ( the log of the 15/12 counts zero
       render at pri 2 ) */
    final pick = pickShard(
        front: 0,
        pri: 2,
        hasDoc: [true, true, true],
        dead: [false, false, false],
        pending: [0, 0, 0]);
    expect(pick, 1);
  });

  test('the rail walks the front when the shards behind are gone '
      '( lot 429 )', () {
    final pick = pickShard(
        front: 0,
        pri: 2,
        hasDoc: [true, true, true],
        dead: [false, true, true],
        pending: [0, 0, 0]);
    expect(pick, 0);
  });

  test('a dead shard or a shard without the document never serves',
      () {
    final pick = pickShard(
        front: 0,
        pri: 2,
        hasDoc: [true, false, true],
        dead: [true, false, false],
        pending: [0, 0, 2]);
    expect(pick, 2);
  });

  test('the rail rides on the holder of the document ( lot 475 )', () {
    /* lot 418 opened the document on a calm shard behind, and the pool
       held three copies of it; lot 475 keeps one: the private copy of
       the front serves the thumbnail, behind the page of the stage */
    final pick = pickShard(
        front: 0,
        pri: 2,
        hasDoc: [true, false, false],
        dead: [false, false, false],
        pending: [6, 0, 2],
        able: [true, true, true]);
    expect(pick, 0);
  });

  test('a cold pool opens the document on the front alone ( lot 475 )',
      () {
    final pick = pickShard(
        front: 0,
        pri: 2,
        hasDoc: [false, false, false],
        dead: [false, false, false],
        pending: [0, 0, 0],
        able: [true, true, true]);
    expect(pick, 0);
  });

  test('a holder behind walks before a colder front ( lot 475 )', () {
    final pick = pickShard(
        front: 0,
        pri: 2,
        hasDoc: [false, true, false],
        dead: [false, false, false],
        pending: [0, 4, 0],
        able: [true, true, true]);
    expect(pick, 1);
  });

  test('a front that cannot open leaves the copy to a shard behind '
      '( lot 475 )', () {
    final pick = pickShard(
        front: 0,
        pri: 2,
        hasDoc: [false, false, false],
        dead: [false, false, false],
        pending: [0, 3, 1],
        able: [false, true, true]);
    expect(pick, 2);
  });

  test('without the lazy flag a cold shard still never serves '
      '( lot 418 )', () {
    final pick = pickShard(
        front: 0,
        pri: 2,
        hasDoc: [true, false, false],
        dead: [false, false, false],
        pending: [6, 0, 2]);
    expect(pick, 0);
  });

  test('a shard that died never serves, even with the lazy flag '
      '( lot 418 )', () {
    final pick = pickShard(
        front: 0,
        pri: 2,
        hasDoc: [true, false],
        dead: [false, true],
        pending: [0, 0],
        able: [true, true]);
    expect(pick, 0);
  });

  test('a pool without an eligible shard answers the front', () {
    /* the front shard of the stage may itself be dead: the caller
       lets its render fail at once, the retries of the tile road
       cover the gap of the respawn */
    final pick = pickShard(
        front: 0,
        pri: 0,
        hasDoc: [true, true],
        dead: [true, true],
        pending: [0, 0]);
    expect(pick, -1);
  });

  test('the prefetch walks the neighbours of the stage', () {
    /* lot 415: the pages are 1..pageCount. Page 0 used to cross the
       channel ( the worker answered a RangeError on it ) and the
       last page used to be excluded as if it were pageCount + 1. */
    expect(prefetchNeighbours(1, 1), isEmpty);
    expect(prefetchNeighbours(1, 5), [2]);
    expect(prefetchNeighbours(1, 2), [2]);
    expect(prefetchNeighbours(5, 5), [4]);
    expect(prefetchNeighbours(2, 5), [3, 1]);
    expect(prefetchNeighbours(0, 5), isEmpty);
    /* lot 655: the native twin preserves the current upper-bound behavior
       too; a synchronized policy fix belongs to a later lot. */
    expect(prefetchNeighbours(6, 5), [5]);
    expect(prefetchNeighbours(7, 5), [6]);
  });

  test('the idle sleep walks after the timeout alone ( lot 245 )', () {
    final now = DateTime(2026, 12, 7, 12, 0, 0);
    expect(idleSleepDue(anyOpen: true, lastActivity: now, now: now),
        isFalse);
    expect(idleSleepDue(anyOpen: false, lastActivity: now, now: now),
        isFalse);
    expect(
        idleSleepDue(
            anyOpen: false,
            lastActivity: now.subtract(const Duration(minutes: 6)),
            now: now),
        isTrue);
    expect(
        idleSleepDue(
            anyOpen: false,
            lastActivity: now.subtract(const Duration(minutes: 6)),
            now: now,
            timeout: const Duration(minutes: 10)),
        isFalse);
    expect(
        idleSleepDue(
            anyOpen: false,
            lastActivity: now.subtract(const Duration(minutes: 5)),
            now: now),
        isTrue);
  });

  test('the queue of the tiles keeps the stage in front ( lot 463 )', () {
    expect(queueIndexFor(const [], 0), 0);
    expect(queueIndexFor(const [2, 2], 0), 0);
    expect(queueIndexFor(const [0, 1], 2), 2);
    expect(queueIndexFor(const [0, 2], 1), 1);
    expect(queueIndexFor(const [1, 1, 1], 1), 3);
  });

  test('the exhaustive small-pool digest matches the C++ twin ( lot 655 )',
      () {
    /* FNV-1a over four little-endian bytes of every input and answer. The
       native smoke walks the same 242256 cases and pins the same digest. */
    int mix(int hash, int value) {
      var remaining = value & 0xffffffff;
      var mixed = hash;
      for (var byte = 0; byte < 4; byte++) {
        mixed ^= remaining & 0xff;
        mixed = (mixed * 16777619) & 0xffffffff;
        remaining >>= 8;
      }
      return mixed;
    }

    var digest = 2166136261;
    var cases = 0;
    for (var count = 0; count <= 3; count++) {
      for (var front = -1; front <= count; front++) {
        for (var pri = 0; pri <= 2; pri++) {
          for (var hasBits = 0; hasBits < (1 << count); hasBits++) {
            final hasDoc = List<bool>.generate(
                count, (i) => (hasBits & (1 << i)) != 0);
            for (var deadBits = 0;
                deadBits < (1 << count);
                deadBits++) {
              final dead = List<bool>.generate(
                  count, (i) => (deadBits & (1 << i)) != 0);
              for (var pendingCode = 0;
                  pendingCode < _pow3(count);
                  pendingCode++) {
                var remainingCode = pendingCode;
                final pending = List<int>.generate(count, (_) {
                  final value = remainingCode % 3;
                  remainingCode ~/= 3;
                  return value;
                });
                for (var ableCode = -1;
                    ableCode < (1 << count);
                    ableCode++) {
                  final List<bool>? able = ableCode < 0
                      ? null
                      : List<bool>.generate(count,
                          (i) => (ableCode & (1 << i)) != 0);
                  final result = pickShard(
                      front: front,
                      pri: pri,
                      hasDoc: hasDoc,
                      dead: dead,
                      pending: pending,
                      able: able);
                  digest = mix(digest, count);
                  digest = mix(digest, front);
                  digest = mix(digest, pri);
                  digest = mix(digest, hasBits);
                  digest = mix(digest, deadBits);
                  digest = mix(digest, pendingCode);
                  digest = mix(digest, ableCode);
                  digest = mix(digest, result);
                  cases++;
                }
              }
            }
          }
        }
      }
    }
    expect(cases, 242256);
    expect(digest, 0xaa8f77b5);
  });
}

int _pow3(int exponent) {
  var value = 1;
  for (var i = 0; i < exponent; i++) {
    value *= 3;
  }
  return value;
}

