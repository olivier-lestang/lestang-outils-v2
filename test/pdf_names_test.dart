/* Lot 662: exhaustive Dart/C++ parity for the pure PDF file-name rule.
   The production helper in lib/core/pdf_names.dart remains unchanged.
   SPDX-License-Identifier: MIT. */
import 'dart:convert';

import 'package:flutter_test/flutter_test.dart';
import 'package:lestang_outils/core/pdf_names.dart';

void main() {
  group('Lot 662 portable PDF file names twin', () {
    int mixByte(int hash, int value) {
      return ((hash ^ value) * 16777619) & 0xffffffff;
    }

    test('the portable twin keeps the exact base-name examples', () {
      expect(pdfFileBaseName('a.pdf.pdf'), 'a.pdf');
      expect(pdfFileBaseName('dir/a.pdf'), 'a');
      expect(pdfFileBaseName('dir\\a.PDF'), 'a');
      expect(pdfFileBaseName('.pdf'), '');
      expect(pdfFileBaseName('dir/'), '');
      expect(pdfFileBaseName('dir\\'), '');
      expect(pdfFileBaseName('é.pdf'), 'é');
      expect(pdfFileBaseName('📄.PDF'), '📄');
      expect(pdfFileBaseName('a.pdf '), 'a.pdf ');
      expect(pdfFileBaseName('a.pdf.bak'), 'a.pdf.bak');
    });

    test('the native and Dart suites pin the same exhaustive digest', () {
      var digest = 2166136261;
      var cases = 0;

      void mixReport(String raw) {
        for (final byte in utf8.encode(raw)) {
          digest = mixByte(digest, byte);
        }
        digest = mixByte(digest, 0);
        for (final byte in utf8.encode(pdfFileBaseName(raw))) {
          digest = mixByte(digest, byte);
        }
        digest = mixByte(digest, 0);
        cases++;
      }

      const fixed = [
        '',
        'a',
        'a.pdf',
        'a.PDF',
        'a.PdF',
        'a.pdf.pdf',
        '.pdf',
        '.PDF',
        'pdf',
        'a.pdf.bak',
        'a.pdfpdf',
        'dir/a.pdf',
        'dir\\a.PDF',
        'dir/',
        'dir\\',
        '/a.pdf',
        '\\a.pdf',
        'é.pdf',
        '📄.PDF',
        'dir/é.PdF',
        'a.pDf ',
        'a.pdf ',
        ' a.pdf',
      ];
      for (final raw in fixed) {
        mixReport(raw);
      }

      const alphabet = ['a', '.', 'p', 'd', 'f', '/', '\\'];
      void walk(String prefix, int remaining) {
        mixReport(prefix);
        if (remaining == 0) return;
        for (final char in alphabet) {
          walk(prefix + char, remaining - 1);
        }
      }

      walk('', 6);
      expect(cases, 137280);
      expect(digest, 0x308802e7);
    });
  });
}
