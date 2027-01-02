/* The tests of the respawn policy of the sandbox worker ( lot
   218 ): the schedule of the backoff, the sliding window, the
   give up and the clock that never clears on a success. Pure
   Dart, no engine, the VM walks it.
    */
import 'package:flutter_test/flutter_test.dart';
import 'package:lestang_outils/render_worker/respawn_policy.dart';

void main() {
  final t0 = DateTime(2026, 12, 5, 10, 0, 0);

  group('RespawnPolicy', () {
    test('a fresh policy spawns at once', () {
      final p = RespawnPolicy();
      expect(p.gaveUp, isFalse);
      expect(p.waitBeforeNextSpawn(t0), Duration.zero);
      expect(p.incidentCount(t0), 0);
    });

    test('the backoff walks its schedule from the last incident',
        () {
      final p = RespawnPolicy();
      p.recordIncident(t0);
      expect(p.waitBeforeNextSpawn(t0.add(const Duration(milliseconds: 200))),
          const Duration(milliseconds: 800));
      expect(
          p.waitBeforeNextSpawn(t0.add(const Duration(seconds: 1))),
          Duration.zero);
      p.recordIncident(t0.add(const Duration(seconds: 10)));
      expect(p.waitBeforeNextSpawn(t0.add(const Duration(seconds: 11))),
          const Duration(seconds: 1));
      p.recordIncident(t0.add(const Duration(seconds: 20)));
      p.recordIncident(t0.add(const Duration(seconds: 30)));
      p.recordIncident(t0.add(const Duration(seconds: 40)));
      expect(p.waitBeforeNextSpawn(t0.add(const Duration(seconds: 41))),
          const Duration(seconds: 29));
    });

    test('the last step covers every count above', () {
      final p = RespawnPolicy(maxIncidents: 9);
      for (var i = 0; i < 8; i++) {
        p.recordIncident(t0.add(Duration(seconds: i)));
      }
      expect(p.waitBeforeNextSpawn(t0.add(const Duration(seconds: 8))),
          const Duration(seconds: 29));
    });

    test('the window forgets an old incident, the clock decays',
        () {
      final p = RespawnPolicy();
      p.recordIncident(t0);
      /* eleven minutes later: the incident left the window */
      final t1 = t0.add(const Duration(minutes: 11));
      expect(p.incidentCount(t1), 0);
      expect(p.waitBeforeNextSpawn(t1), Duration.zero);
    });

    test('a success never clears the clock, a flapping worker waits',
        () {
      final p = RespawnPolicy();
      p.recordIncident(t0);
      /* the spawn that lands between two incidents walks nothing:
         the clock keeps its incident and the next death waits its
         second step */
      expect(p.waitBeforeNextSpawn(t0.add(const Duration(seconds: 5))),
          Duration.zero);
      p.recordIncident(t0.add(const Duration(minutes: 2)));
      expect(p.waitBeforeNextSpawn(t0.add(const Duration(minutes: 2))),
          const Duration(seconds: 2));
    });

    test('the cap gives up and the wait turns into a year', () {
      final p = RespawnPolicy();
      for (var i = 0; i <= 5; i++) {
        p.recordIncident(t0.add(Duration(seconds: i)));
      }
      expect(p.gaveUp, isTrue);
      expect(p.waitBeforeNextSpawn(t0.add(const Duration(minutes: 1))),
          const Duration(days: 365));
    });

    test('the window prunes before the cap counts, an old flood dies',
        () {
      final p = RespawnPolicy();
      /* five incidents spread over forty minutes: the window of
         ten minutes keeps at most a few of them alive */
      for (var i = 0; i < 5; i++) {
        p.recordIncident(t0.add(Duration(minutes: 10 * i)));
      }
      expect(p.gaveUp, isFalse);
      expect(p.incidentCount(t0.add(const Duration(minutes: 40))), 2);
    });
  });

  group('Lot 658 portable respawn twin', () {
    const micros = 1000000;
    const window = 10 * 60 * micros;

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

    test('the native and Dart models share one exhaustive digest', () {
      var digest = 2166136261;
      var cases = 0;
      const configs = [
        [window, 5],
        [2 * micros, 2],
        [0, 1],
        [-1, 0],
        [window, -1],
      ];
      const queryOffsets = [-1, 0, 1, 2, 10, 11];
      for (var configIndex = 0;
          configIndex < configs.length;
          configIndex++) {
        final config = configs[configIndex];
        for (var length = 0; length <= 6; length++) {
          const base = 3;
          final combinations = _pow(base, length);
          for (var code = 0; code < combinations; code++) {
            var cursor = code;
            final offsets = <int>[];
            for (var i = 0; i < length; i++) {
              offsets.add((cursor % base) - 1);
              cursor ~/= base;
            }
            for (var q1Index = 0;
                q1Index < queryOffsets.length;
                q1Index++) {
              for (var q2Index = 0;
                  q2Index < queryOffsets.length;
                  q2Index++) {
                final q1 = queryOffsets[q1Index];
                final q2 = queryOffsets[q2Index];
                final p = RespawnPolicy(
                  window: Duration(microseconds: config[0]),
                  maxIncidents: config[1],
                );
                for (final offset in offsets) {
                  p.recordIncident(DateTime.fromMicrosecondsSinceEpoch(
                      offset * micros));
                }
                final count1 = p.incidentCount(
                    DateTime.fromMicrosecondsSinceEpoch(q1 * micros));
                final wait = p
                    .waitBeforeNextSpawn(
                        DateTime.fromMicrosecondsSinceEpoch(q2 * micros))
                    .inMicroseconds;
                final count2 = p.incidentCount(
                    DateTime.fromMicrosecondsSinceEpoch(q2 * micros));
                for (final value in [
                  configIndex,
                  length,
                  code,
                  q1Index,
                  q2Index,
                  count1,
                  wait,
                  count2,
                  p.gaveUp ? 1 : 0,
                ]) {
                  digest = fnv(digest, value);
                }
                cases++;
              }
            }
          }
        }
      }
      expect(cases, 196740);
      expect(digest, 0xd7b7080e);
    });

    test('the microsecond boundaries and sticky expiration stay explicit', () {
      final boundary = RespawnPolicy(
          window: const Duration(microseconds: window), maxIncidents: 5);
      boundary.recordIncident(t0);
      final atWindow = t0.add(const Duration(microseconds: window));
      expect(boundary.incidentCount(atWindow), 1);
      expect(
          boundary.incidentCount(
              atWindow.add(const Duration(microseconds: 1))),
          0);

      final backoff = RespawnPolicy();
      backoff.recordIncident(t0);
      expect(
          backoff.waitBeforeNextSpawn(
              t0.add(const Duration(microseconds: 999999))),
          const Duration(microseconds: 1));
      expect(
          backoff.waitBeforeNextSpawn(
              t0.add(const Duration(microseconds: 1000000))),
          Duration.zero);
      expect(
          backoff.waitBeforeNextSpawn(
              t0.add(const Duration(microseconds: 1000001))),
          Duration.zero);

      final sticky = RespawnPolicy(maxIncidents: 0);
      sticky.recordIncident(t0);
      final later = t0.add(const Duration(days: 366));
      expect(sticky.incidentCount(later), 0);
      expect(sticky.gaveUp, isTrue);
      expect(sticky.waitBeforeNextSpawn(later), const Duration(days: 365));
    });

    test('out-of-order timestamps keep their insertion order', () {
      final p = RespawnPolicy(window: const Duration(seconds: 10));
      p.recordIncident(t0.add(const Duration(seconds: 10)));
      p.recordIncident(t0);
      final at = t0.add(const Duration(seconds: 20));
      expect(p.incidentCount(at), 2);
      expect(p.incidentCount(at.add(const Duration(microseconds: 1))), 0);
    });

    test('negative configurations never revive', () {
      final p = RespawnPolicy(
          window: const Duration(microseconds: -1), maxIncidents: 0);
      p.recordIncident(t0);
      expect(p.gaveUp, isTrue);
      expect(p.incidentCount(t0), 0);
      expect(p.waitBeforeNextSpawn(t0), const Duration(days: 365));
    });
  });
}

int _pow(int base, int exponent) {
  var result = 1;
  for (var i = 0; i < exponent; i++) {
    result *= base;
  }
  return result;
}
