/* Lot 582: the worker family walks one file. Every original
   file keeps its header, its tests and its assertions
   verbatim below; its top-level declarations walk the
   top level of this file ( the lesson of the lot 581: a
   const demoted to a local of a closure reddens the
   analyze ), a colliding name walks the prefix of the
   original lot of its file. The ceiling pin of the
   living comment walks here too (2 sources, 311-582).
    */

import 'dart:convert';
import 'dart:io';
import 'package:flutter_test/flutter_test.dart';
import 'package:lestang_outils/core/worker_death.dart';
import 'package:lestang_outils/render_worker/worker_timeouts.dart';

String _renderClientSource() => [
      'pdf_render_client.dart',
      'pdf_render_shard.dart',
      'pdf_render_facade.dart',
      'pdf_render_reads.dart',
      'pdf_render_tile_queue.dart',
    ]
        .map((name) => File('lib/render_worker/$name').readAsStringSync())
        .join();

void main() {
  group('worker death', () {
    // original file: worker_death_test.dart
    /* Lot 493: the death report of a worker, decoded and evidenced. */
    test('the usual Windows codes keep their number and gain a name', () {
      expect(describeExitCode(0xC0000409),
          contains('STATUS_STACK_BUFFER_OVERRUN'));
      expect(describeExitCode(0xC0000409), contains('0xC0000409'));
      /* the same code, signed, as the channel sometimes delivers it */
      expect(describeExitCode(-1073740791),
          contains('STATUS_STACK_BUFFER_OVERRUN'));
      expect(describeExitCode(0xC0000005), contains('STATUS_ACCESS_VIOLATION'));
      expect(describeExitCode(0xE06D7363), contains('C++'));
    });

    test('an unknown code keeps its raw number', () {
      expect(describeExitCode(42), contains('exit 42 (0x0000002A)'));
      expect(describeExitCode(-1), contains('0xFFFFFFFF'));
    });

    test('readLogTail answers empty when the file is absent', () {
      expect(readLogTail('/nonexistent/dir/log.txt'), '');
    });

    test('readLogTail keeps the last lines and caps the length', () async {
      final dir = await Directory.systemTemp.createTemp('worker_death');
      try {
        final f = File('${dir.path}/design-debug.log');
        final b = StringBuffer();
        for (var i = 0; i < 30; i++) {
          b.writeln('line $i');
        }
        await f.writeAsString(b.toString());
        final tail = readLogTail(f.path, maxLines: 5);
        expect(tail, contains('line 29'));
        expect(tail, contains('line 25'));
        expect(tail, isNot(contains('line 24')));
        final short = readLogTail(f.path, maxLines: 30, maxChars: 40);
        expect(short.length, 40);
        expect(short, contains('line 29'));
      } finally {
        dir.deleteSync(recursive: true);
      }
    });

    test('the two clients decode the code and read the bundle log', () {
      final ocr = File('lib/pdf_editor/ocr/ocr_client.dart').readAsStringSync();
      final ren = _renderClientSource();
      expect(ocr, contains('describeExitCode(exit)'));
      expect(ocr, contains('bundleLogTail()'));
      expect(ren, contains('bundleLogTail()'));
    });
  });

  group('worker timeouts', () {
    // original file: worker_timeouts_test.dart
    test('the render requests keep the default seventy seconds', () {
      expect(requestTimeoutOf('render'), const Duration(seconds: 70));
      expect(requestTimeoutOf('ping'), const Duration(seconds: 70));
      expect(requestTimeoutOf(''), const Duration(seconds: 70));
    });

    test('the open rides the seventy seconds floor', () {
      expect(requestTimeoutOf('open'), const Duration(seconds: 70));
      expect(requestTimeoutOf('open', fileBytes: 0), const Duration(seconds: 70));
      expect(requestTimeoutOf('open', fileBytes: -5), const Duration(seconds: 70));
    });

    test('a megabyte buys one second ( lot 464 )', () {
      expect(
        requestTimeoutOf('open', fileBytes: 1024 * 1024),
        const Duration(seconds: 71),
      );
      expect(
        requestTimeoutOf('open', fileBytes: 100 * 1024 * 1024),
        const Duration(seconds: 170),
      );
      /* the document of the 17/12: 173 MB, cleared slower than 85 s in a
         debug build, the old ceiling of 87 s killed it */
      expect(
        requestTimeoutOf('open', fileBytes: 173 * 1024 * 1024),
        const Duration(seconds: 243),
      );
    });

    test('five gigabytes stay under the cap', () {
      expect(
        requestTimeoutOf('open', fileBytes: 5 * 1024 * 1024 * 1024),
        const Duration(minutes: 10),
      );
    });

    test('the cap wins on the huge documents', () {
      expect(
        requestTimeoutOf('open', fileBytes: 6 * 1024 * 1024 * 1024),
        const Duration(minutes: 10),
      );
      expect(
        requestTimeoutOf('open', fileBytes: 100 * 1024 * 1024 * 1024),
        const Duration(minutes: 10),
      );
    });

    test('the native twin keeps every clock boundary ( lot 656 )', () {
      const mib = 1024 * 1024;
      expect(requestTimeoutOf('Open', fileBytes: mib),
          const Duration(seconds: 70));
      expect(requestTimeoutOf('open ', fileBytes: mib),
          const Duration(seconds: 70));
      expect(requestTimeoutOf('open', fileBytes: mib - 1),
          const Duration(seconds: 70));
      expect(requestTimeoutOf('open', fileBytes: mib + 1),
          const Duration(seconds: 71));
      expect(requestTimeoutOf('open', fileBytes: 2 * mib - 1),
          const Duration(seconds: 71));
      expect(requestTimeoutOf('open', fileBytes: 2 * mib),
          const Duration(seconds: 72));
      expect(requestTimeoutOf('open', fileBytes: 529 * mib),
          const Duration(seconds: 599));
      expect(requestTimeoutOf('open', fileBytes: 530 * mib),
          const Duration(minutes: 10));
      expect(requestTimeoutOf('open', fileBytes: 531 * mib),
          const Duration(minutes: 10));
    });
  });

  group('Lot 661 portable worker death twin', () {
    int mixByte(int hash, int value) {
      return ((hash ^ value) * 16777619) & 0xffffffff;
    }

    int mixInt(int hash, int value) {
      var remaining = value;
      var mixed = hash;
      for (var byte = 0; byte < 8; byte++) {
        mixed = mixByte(mixed, remaining & 0xff);
        remaining >>= 8;
      }
      return mixed;
    }

    test('the native twin keeps the exact named and raw reports', () {
      expect(describeExitCode(0xC0000409),
          'exit 3221226505 (0xC0000409, STATUS_STACK_BUFFER_OVERRUN)');
      expect(describeExitCode(-1073740791),
          'exit -1073740791 (0xC0000409, STATUS_STACK_BUFFER_OVERRUN)');
      expect(describeExitCode(42), 'exit 42 (0x0000002A)');
      expect(describeExitCode(-1), 'exit -1 (0xFFFFFFFF)');
    });

    test('the native and Dart models share one exhaustive digest', () {
      var digest = 2166136261;
      var cases = 0;

      void mixReport(int raw) {
        digest = mixInt(digest, raw);
        for (final byte in utf8.encode(describeExitCode(raw))) {
          digest = mixByte(digest, byte);
        }
        digest = mixByte(digest, 0);
        cases++;
      }

      const word = 0x100000000;
      for (var code = 0; code < 65536; code++) {
        mixReport(code);
        mixReport(code - word);
        mixReport(code + word);
      }
      const namedBases = [
        0xC0000409,
        0xC0000005,
        0xE06D7363,
        0xC00000FD,
        0xC0000017,
        0xC0000135,
        0xC0000142,
        0x80000003,
        0x80000000,
        0xFFFFFFFF,
        0x7FFFFFFF,
      ];
      for (final base in namedBases) {
        mixReport(base);
        mixReport(base - word);
        mixReport(base + word);
      }
      const extremes = [
        -0x7FFFFFFFFFFFFFFF - 1,
        -0x100000001,
        -0x100000000,
        -1,
        0,
        1,
        0xFFFFFFFF,
        0x100000000,
        0x100000001,
        0x7FFFFFFFFFFFFFFF,
      ];
      for (final raw in extremes) {
        mixReport(raw);
      }

      expect(cases, 196651);
      expect(digest, 0x76a12d80);
    });
  });
}
