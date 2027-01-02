/* The tests of the security log ( lot 218 ): the path per
   platform and the rotation of the file. The paths answer pure
   functions, the rotation walks the file system of the machine
   that runs the tests ( the temporary folder of the system ).
    */
import 'dart:convert';
import 'dart:io';
import 'package:flutter_test/flutter_test.dart';
import 'package:lestang_outils/core/security_log.dart';

void main() {
  group('securityLogPathOf', () {
    test('windows answers the roaming folder of the app', () {
      expect(
          securityLogPathOf(
              {'APPDATA': r'C:\Users\olivl\AppData\Roaming'},
              'windows'),
          r'C:\Users\olivl\AppData\Roaming\Lestang Outils\security.log');
    });

    test('windows without APPDATA answers null', () {
      expect(securityLogPathOf({}, 'windows'), isNull);
      expect(
          securityLogPathOf({'APPDATA': ''}, 'windows'), isNull);
    });

    test('macos answers the application support folder', () {
      expect(
          securityLogPathOf({'HOME': '/Users/olivl'}, 'macos'),
          '/Users/olivl/Library/Application Support/'
          'Lestang Outils/security.log');
      expect(securityLogPathOf({}, 'macos'), isNull);
    });

    test('linux answers XDG_STATE_HOME first, the home fallback '
        'second', () {
      expect(
          securityLogPathOf({
            'XDG_STATE_HOME': '/home/user/.local/state',
            'HOME': '/home/user'
          }, 'linux'),
          '/home/user/.local/state/lestang/security.log');
      expect(securityLogPathOf({'HOME': '/home/user'}, 'linux'),
          '/home/user/.local/state/lestang/security.log');
      expect(securityLogPathOf({}, 'linux'), isNull);
    });

    test('android and ios answer null, the call stays a no-op', () {
      expect(
          securityLogPathOf({'HOME': '/data'}, 'android'), isNull);
      expect(securityLogPathOf({'HOME': '/data'}, 'ios'), isNull);
    });
  });

  group('appendSecurityLogLine', () {
    late Directory dir;
    late String path;

    setUp(() {
      dir = Directory.systemTemp.createTempSync('lestang-seclog-');
      path = '${dir.path}${Platform.pathSeparator}security.log';
    });

    tearDown(() {
      dir.deleteSync(recursive: true);
    });

    test('the first line creates the folder and stamps the time',
        () {
      final now = DateTime(2026, 12, 5, 10, 0, 0);
      appendSecurityLogLine(path, now, 'worker died, respawn');
      final lines = File(path).readAsLinesSync();
      expect(lines, hasLength(1));
      expect(lines.single,
          '${now.toIso8601String()} worker died, respawn');
    });

    test('the second line lands under the first', () {
      final now = DateTime(2026, 12, 5, 10, 0, 0);
      appendSecurityLogLine(path, now, 'first');
      appendSecurityLogLine(path, now, 'second');
      final lines = File(path).readAsLinesSync();
      expect(lines, hasLength(2));
      expect(lines.last.endsWith('second'), isTrue);
    });

    test('the cap rotates, the old generation keeps its place',
        () {
      final now = DateTime(2026, 12, 5, 10, 0, 0);
      const big = kSecurityLogMaxBytes + 4096;
      File(path)
        ..createSync(recursive: true)
        ..writeAsBytesSync(List.filled(big, 0x61));
      appendSecurityLogLine(path, now, 'the rotate runs');
      expect(File('$path.old').existsSync(), isTrue);
      expect(File('$path.old').lengthSync(), big);
      final lines = File(path).readAsLinesSync();
      expect(lines.single, '${now.toIso8601String()} the rotate runs');
    });

    test('a broken path stays silent, the app never breaks', () {
      /* a file sits where the folder of the log should live: the
         creation of the parent refuses, the writer swallows */
      final blocker = File('${dir.path}${Platform.pathSeparator}blocker')
        ..writeAsStringSync('a file, not a folder');
      appendSecurityLogLine(
          '${blocker.path}/security.log',
          DateTime(2026, 12, 5, 10, 0, 0),
          'nothing happens');
    });
  });
  group('Lot 667: the C++ security log path twin matches Dart', () {
    String? pathOf(String platform, String? appdata, String? home,
        String? state) {
      final env = <String, String>{};
      if (appdata != null) env['APPDATA'] = appdata;
      if (home != null) env['HOME'] = home;
      if (state != null) env['XDG_STATE_HOME'] = state;
      return securityLogPathOf(env, platform);
    }

    const platforms = <String>[
      'windows',
      'macos',
      'linux',
      'android',
      'ios',
      '',
      'Windows',
      ' linux ',
      'unknown',
    ];
    const appdataValues = <String?>[
      null,
      '',
      'C:\\Users\\olivl\\AppData\\Roaming',
      'C:\\',
      'relative',
      '\u00e9',
      'A B',
      'X',
    ];
    const homeValues = <String?>[
      null,
      '',
      '/Users/olivl',
      '/home/user',
      '/',
      'relative',
      '\u00e9',
      'A B',
    ];
    const stateValues = <String?>[
      null,
      '',
      '/home/user/.local/state',
      '/tmp/state',
      '/',
      'relative',
      '\u00e9',
      'A B',
    ];
    const directed = <List<Object?>>[
      <Object?>['windows', 'C:\\', null, null],
      <Object?>['windows', '\u00e9', null, null],
      <Object?>['macos', null, '/', null],
      <Object?>['macos', null, '\u00e9', null],
      <Object?>['linux', null, '/ignored', '/'],
      <Object?>['linux', null, '/', ''],
      <Object?>['linux', null, 'relative', 'relative'],
      <Object?>['linux', 'C:\\ignored', '/home/user', null],
      <Object?>['android', 'X', '/data', '/state'],
      <Object?>['', 'X', '/data', '/state'],
      <Object?>['Windows', 'X', '/data', '/state'],
      <Object?>[' linux ', 'X', '/data', '/state'],
    ];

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

    void mixOptionalString(String? value) {
      if (value == null) {
        mixByte(0);
      } else {
        mixByte(1);
        mixString(value);
      }
    }

    void mixCase(String platform, String? appdata, String? home, String? state,
        String? output) {
      mixString(platform);
      mixOptionalString(appdata);
      mixOptionalString(home);
      mixOptionalString(state);
      mixOptionalString(output);
    }

    test('the portable examples preserve paths and UTF-8', () {
      expect(
          pathOf('windows', 'C:\\Users\\olivl\\AppData\\Roaming', null, null),
          'C:\\Users\\olivl\\AppData\\Roaming\\Lestang Outils\\security.log');
      expect(pathOf('linux', null, '/home/user', '/tmp/state'),
          '/tmp/state/lestang/security.log');
      expect(pathOf('linux', null, '/', ''),
          '//.local/state/lestang/security.log');
      expect(pathOf('windows', '\u00e9', null, null),
          '\u00e9\\Lestang Outils\\security.log');
      expect(pathOf('android', 'X', '/data', '/state'), isNull);
    });

    test('the exhaustive native and Dart digest is 0x185c4f20', () {
      digest = 2166136261;
      cases = 0;
      for (final platform in platforms) {
        for (final appdata in appdataValues) {
          for (final home in homeValues) {
            for (final state in stateValues) {
              final output = pathOf(platform, appdata, home, state);
              mixByte(1);
              mixCase(platform, appdata, home, state, output);
              cases++;
            }
          }
        }
      }
      for (final test in directed) {
        final platform = test[0] as String;
        final appdata = test[1] as String?;
        final home = test[2] as String?;
        final state = test[3] as String?;
        final output = pathOf(platform, appdata, home, state);
        mixByte(2);
        mixCase(platform, appdata, home, state, output);
        cases++;
      }

      expect(cases, 4620);
      expect(digest, 0x185c4f20);
    });
  });
}
