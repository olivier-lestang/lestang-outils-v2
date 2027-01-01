/* Lot 631: the tests of the pure z-order model of the layers.

   Every test ensures its own preconditions, whichever shard carries
   it, and checks that the operations never mutate the list they were
   given.
    */
import 'package:flutter_test/flutter_test.dart';
import 'package:lestang_outils/pdf_editor/model/layer_order.dart';
import 'package:lestang_outils/pdf_editor/model/marks_store.dart';
import 'package:lestang_outils/pdf_editor/model/pdf_marks.dart';

void main() {
  group('Lot 631 layer order', () {
    LayerOrder order() => const LayerOrder(['a', 'b', 'c']);

    test('bringToFront moves the id to the top, the others keep their order', () {
      expect(order().bringToFront('a').ids, ['b', 'c', 'a']);
      expect(order().bringToFront('b').ids, ['a', 'c', 'b']);
    });

    test('sendToBack moves the id to the bottom, just above the page', () {
      expect(order().sendToBack('c').ids, ['c', 'a', 'b']);
      expect(order().sendToBack('b').ids, ['b', 'a', 'c']);
    });

    test('moveForward and moveBackward move ONE step', () {
      expect(order().moveForward('a').ids, ['b', 'a', 'c']);
      expect(order().moveBackward('c').ids, ['a', 'c', 'b']);
    });

    test('the edges and the unknown ids answer unchanged', () {
      expect(order().moveForward('c').ids, ['a', 'b', 'c']);
      expect(order().moveBackward('a').ids, ['a', 'b', 'c']);
      expect(order().bringToFront('zz').ids, ['a', 'b', 'c']);
      expect(order().sendToBack('zz').ids, ['a', 'b', 'c']);
    });

    test('the operations never mutate the list they were given', () {
      final ids = ['a', 'b', 'c'];
      final original = LayerOrder(ids);
      original.bringToFront('a');
      original.sendToBack('c');
      original.moveForward('a');
      original.moveBackward('c');
      expect(ids, ['a', 'b', 'c']);
      expect(original.ids, ['a', 'b', 'c']);
    });

    test('the enum answers the four panel commands', () {
      expect(order().move('a', LayerMove.front).ids, ['b', 'c', 'a']);
      expect(order().move('a', LayerMove.forward).ids, ['b', 'a', 'c']);
      expect(order().move('c', LayerMove.backward).ids, ['a', 'c', 'b']);
      expect(order().move('c', LayerMove.back).ids, ['c', 'a', 'b']);
    });
  });

  group('Lot 634 store layer reordering', () {
    PdfMarkModel mark(double x) => PdfMarkModel(
          type: PdfMarkType.rect,
          page: 1,
          x: x,
          y: 0,
          w: 10,
          h: 10,
        );

    List<int> uids(MarksStore store) =>
        [for (final m in store.ofPage(1)) m.uid];

    test('a reorder is one undo and one redo step', () {
      final store = MarksStore();
      store.add(mark(0));
      store.add(mark(20));
      store.add(mark(40));
      final first = store.marks[0].uid;
      final second = store.marks[1].uid;
      final third = store.marks[2].uid;
      expect(store.reorderLayer(1, first, LayerMove.front), isTrue);
      expect(uids(store), [second, third, first]);
      expect(store.undo(), isTrue);
      expect(uids(store), [first, second, third]);
      expect(store.redo(), isTrue);
      expect(uids(store), [second, third, first]);
    });

    test('an edge move and an unknown uid land nothing', () {
      final store = MarksStore();
      store.add(mark(0));
      store.add(mark(20));
      final ops = store.opsCount;
      expect(store.reorderLayer(1, store.marks[1].uid, LayerMove.front),
          isFalse);
      expect(store.reorderLayer(1, 9999, LayerMove.back), isFalse);
      expect(store.opsCount, ops);
    });
  });


  group('Lot 636 layer attributes', () {
    PdfMarkModel mark({int flags = 4}) => PdfMarkModel(
          type: PdfMarkType.rect,
          page: 1,
          x: 0,
          y: 0,
          w: 10,
          h: 10,
          annotFlags: flags,
        );

    List<int> uids(MarksStore store) =>
        [for (final m in store.ofPage(1)) m.uid];

    test('rename, visibility and lock are undoable and locked layers refuse edits', () {
      final store = MarksStore();
      store.add(mark());
      final uid = store.marks.single.uid;
      expect(store.renameLayer(1, uid, '  Calque A  '), isTrue);
      expect(store.ofPage(1).single.layerName, 'Calque A');
      expect(store.undo(), isTrue);
      expect(store.ofPage(1).single.layerName, '');
      expect(store.redo(), isTrue);
      expect(store.ofPage(1).single.layerName, 'Calque A');

      expect(store.toggleLayerVisibility(1, uid), isTrue);
      expect(store.ofPage(1).single.visible, isFalse);
      expect(store.ofPage(1).single.hits(5, 5), isFalse);
      expect(store.undo(), isTrue);
      expect(store.ofPage(1).single.visible, isTrue);

      expect(store.toggleLayerLock(1, uid), isTrue);
      expect(store.ofPage(1).single.locked, isTrue);
      expect(store.renameLayer(1, uid, 'refused'), isFalse);
      expect(store.toggleLayerVisibility(1, uid), isFalse);
      expect(store.toggleLayerLock(1, uid), isTrue);
      expect(store.ofPage(1).single.locked, isFalse);
    });

    test('a single imported Hidden flag is cleared by the visibility toggle', () {
      final store = MarksStore();
      store.add(mark(flags: 0x02));
      final uid = store.marks.single.uid;
      expect(store.ofPage(1).single.visible, isFalse);
      expect(store.toggleLayerVisibility(1, uid), isTrue);
      expect(store.ofPage(1).single.visible, isTrue);
      expect(store.ofPage(1).single.annotFlags & 0x22, 0);
    });

    test('a locked layer cannot be reordered', () {
      final store = MarksStore();
      store.add(mark());
      store.add(mark());
      final uid = store.marks.first.uid;
      final before = uids(store);
      expect(store.toggleLayerLock(1, uid), isTrue);
      expect(store.reorderLayer(1, uid, LayerMove.front), isFalse);
      expect(uids(store), before);
    });
  });

  group('Lot 657 portable layer order twin', () {
    test('empty lists and unknown ids stay unchanged for every command', () {
      const empty = <String>[];
      for (final command in LayerMove.values) {
        expect(LayerOrder(empty).move('a', command).ids, isEmpty);
      }

      final ids = ['a', 'b', 'c'];
      final order = LayerOrder(ids);
      for (final command in LayerMove.values) {
        expect(order.move('z', command).ids, ['a', 'b', 'c']);
      }
      expect(ids, ['a', 'b', 'c']);
    });

    test('duplicate ids keep the Dart first-occurrence and clamp semantics', () {
      expect(LayerOrder(['a', 'b', 'a']).bringToFront('a').ids, ['b', 'a']);
      expect(LayerOrder(['a', 'b', 'a']).moveForward('a').ids, ['b', 'a']);
      expect(LayerOrder(['a', 'b', 'a']).moveBackward('a').ids,
          ['a', 'b', 'a']);
      expect(LayerOrder(['a', 'a', 'b']).sendToBack('a').ids, ['a', 'a', 'b']);
      expect(LayerOrder(['a', 'b', 'b']).moveForward('b').ids, ['a', 'b']);
    });

    test('the exhaustive small-order digest matches the C++ twin', () {
      /* FNV-1a over four little-endian bytes of every input and answer. The
         native smoke walks the same 372 cases and pins the same digest. */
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

      const targets = ['a', 'b', 'z'];
      final commands = LayerMove.values;
      var digest = 2166136261;
      var cases = 0;
      for (var count = 0; count <= 4; count++) {
        for (var bits = 0; bits < (1 << count); bits++) {
          final ids = List<String>.generate(
              count, (i) => (bits & (1 << i)) == 0 ? 'a' : 'b');
          final snapshot = List<String>.of(ids);
          for (var target = 0; target < targets.length; target++) {
            for (var command = 0; command < commands.length; command++) {
              final result = LayerOrder(ids)
                  .move(targets[target], commands[command])
                  .ids;
              expect(ids, snapshot);
              digest = mix(digest, count);
              digest = mix(digest, bits);
              digest = mix(digest, target);
              digest = mix(digest, command);
              digest = mix(digest, result.length);
              for (final id in result) {
                digest = mix(digest, id.codeUnitAt(0));
              }
              cases++;
            }
          }
        }
      }
      expect(cases, 372);
      expect(digest, 0xa8e04ee5);
    });
  });
}
