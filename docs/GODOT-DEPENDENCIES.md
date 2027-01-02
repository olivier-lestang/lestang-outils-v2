# Inventaire des dépendances, licences et cibles OS de la migration Godot

> Cadrage initialement préparé pour le lot 654, finalisé au lot 668
> ( lot 0 du canvas ). Inventaire figé à partir de
> `pubspec.lock`, `.dart_tool/package_graph.json` et les notices
> `build/flutter_assets/NOTICES.Z`, relu contre le cahier des charges
> « Lestang Outils : cible Godot 4.7.2 et migration Flutter ». Les
> versions citées sont les versions verrouillées, pas les dernières
> publiées. Les statuts sont des cibles de migration, pas des
> suppressions déjà faites dans le dépôt.

## Légende

**Conservé** : cœur ou bibliothèque native utile. **Supprimé** :
dépendance Flutter/Dart qui disparaît avec la migration. **Remplacé** :
fonction reprise par Godot, C++ ou une API OS. **Différé** : module des
lots tardifs. **Ajouté** : absent du graphe Flutter actuel.

## Dépendances directes Flutter/Dart ( sorties à la bascule, lot 11 )

| Dépendance verrouillée | Statut cible | Licence | Reprise par |
| --- | --- | --- | --- |
| `flutter` SDK | Supprimé avec Flutter | BSD-3-Clause | Godot 4.7.2 Standard ( MIT ) |
| `pdfrx 3.9.0`, `pdf 3.14.0` | Supprimées du chemin de production | MIT / Apache-2.0 | cœur PDFium et worker PDF C++ |
| `ffi 2.2.0` | Supprimé | BSD-3-Clause | GDExtension |
| `window_manager 0.7.2`, `screen_retriever 0.4.2` | Remplacés | MIT | API fenêtre Godot + adaptateur C++ |
| `file_selector 1.1.0`, `path_provider 2.1.7`, `path 1.9.1` | Remplacés | BSD-3-Clause | adaptateurs `platform` C++ / API Godot |
| `shared_preferences 2.5.6` (+ interface) | Remplacé | BSD-3-Clause | service de préférences C++ simple, sans SQLite par défaut |
| `flutter_secure_storage 11.2.0` | Remplacé | BSD-3-Clause | DPAPI Windows, Keychain macOS, Secret Service/libsecret Linux |
| `http 1.7.0` | Remplacé ou simplifié | BSD-3-Clause | client HTTP C++ existant ou `HTTPRequest` Godot |
| `url_launcher 6.3.3` | Remplacé | BSD-3-Clause | `OS.shell_open` ou adaptateur natif |
| `crypto 3.0.8`, `convert 3.1.2` | Supprimés si les cœurs C++ couvrent | BSD-3-Clause | `native/pdf_crypt` et cœurs existants |
| `image 4.13.1` | Supprimé si `native/image_convert` couvre | MIT ( notices du build ) | cœur image C++ |
| `sqlite3 3.9.5` | Hors simples réglages | MIT / public domain | besoin relationnel documenté uniquement |
| `timezone 0.11.2` | Simplifié | BSD-2-Clause | temps UTC en C++, fuseau local pour l affichage |
| `reorderable_grid 1.0.13`, `flutter_svg 2.6.0` | Remplacés / simplifiés | MIT | Godot natif ou assets pré-rendus |
| `printing 6.0.0` | Différé ( lot 8 ) | Apache-2.0 | nouveau module C++ `native/print` |
| `flutter_tts 4.2.5` | Différé ( lot 9 ) | MIT | `native/tts` ou suppression honnête |
| `share_plus 13.3.1`, `local_notifier 0.1.6` | Différés ( lot 10 ) | BSD-3-Clause / MIT | `native/share`, `native/notifications` |
| Dépendances transitives et implémentations de plugins | Supprimées avec Flutter | BSD-3-Clause / MIT / Apache-2.0 ( notices du build ) | cf. cahier des charges § 4.13 |

## Dépendances natives : conservées, ajoutées, dépréciées

| Bibliothèque ou outil | Statut | Licence |
| --- | --- | --- |
| Cœurs `native/` ( PDFium, OCR, images, crypt, workers, sandbox ) | Conservés | BSD-3-Clause ( PDFium ), MIT ( ONNX Runtime ), etc. |
| Codecs vendored ( libaom, libavif, libjxl, libwebp, libyuv, miniz, stb, Brotli, Highway, skcms ) | Conservés | BSD-2-Clause / BSD-3-Clause / MIT / Apache-2.0 |
| ICU | Conservé optionnel | Unicode License V3 ( licence vendored à archiver ) |
| ONNX Runtime + WinML/DirectML ( option Windows ) | Conservés | MIT / composant Microsoft ( licence du package à archiver ) |
| CMake, CTest, CPack | Conservés / étendus | BSD-3-Clause |
| Godot 4.7.2 Standard | Ajouté | MIT |
| `godot-cpp` ( commit `7d69bf21` , tag 10.0.1-stable, api 4.7 ) | Ajouté | MIT |
| DPAPI ( Win ), Keychain ( macOS ), libsecret/Secret Service ( Linux ) | Ajoutés pour les secrets | APIs OS propriétaires / LGPL-2.1-or-later ( libsecret ) |
| `native/print`, `native/tts`, `native/share`, `native/notifications` | Ajoutés aux lots tardifs | APIs OS, aucune tierce retenue |

## Dépendances Linux dépréciées, hors GTK3 du runner Flutter

Question ouverte du cahier des charges, close par cet inventaire :

1. **GLib/GIO** ( LGPL-2.1-or-later ) : nécessaires au seul runner
   Flutter GTK3 ; aucun cœur natif ni worker ne les lie. Elles partent
   avec le runner à la bascule ( lot 11 ), sans remplacement.
2. **pkg-config / pkgconf** ( GPL-2.0-or-later / ISC ) : outillage de
   build uniquement, conservé tant qu un build natif interroge des
   fichiers `.pc` ; ce n est pas une dépendance d exécution de la
   cible.

Les transitifs Dart `xdg_directories` et `posix` partent avec
`path_provider` et `archive`. Rien d autre dans le chemin natif Linux
n est déprécié : les threads et les bibliothèques de chargement des
workers restent. Aucun port vers GTK4, et le display server ( X11 par
défaut, Wayland optionnel avec repli ) se valide au lot 2 avant toute
décision.

## Lecture par OS

| OS | Actuel | Cible Godot |
| --- | --- | --- |
| Windows | Flutter/Dart, `win32`, PDFium, ONNX Runtime, ICU optionnel, codecs vendored, WinML optionnel | Godot + `godot-cpp` + cœurs C++ + DPAPI ; impression, TTS, partage et notifications en dernier |
| Linux | Runner Flutter GTK3, GLib/GIO, PkgConfig, threads, PDFium, plugins Linux, `xdg_directories` | Godot + cœurs C++ + libsecret/Secret Service ; X11 par défaut, Wayland optionnel avec repli ; aucun runner GTK3 |
| macOS | Flutter/CocoaPods, implémentations Foundation, PDFium, plugins Darwin | Godot + `godot-cpp` + cœurs C++ + Keychain ; CMake/Xcode natif, CocoaPods non requis |
| Android, iOS, web | Transitifs des plugins | Hors cible, disparaissent avec Flutter |

## Points à verrouiller avant une release

- Relever la version exacte de la licence GTK3 du runner Flutter
  distribué ( partira au lot 11 ).
- Identifier si les runners Linux utilisent `pkg-config` ou `pkgconf`.
- Archiver la licence ICU vendored et celle du package Windows ML.
- Contrôler les notices des binaires PDFium et ONNX Runtime réellement
  livrés dans les paquets Release.

## Règle de versions

Double règle de la maison : plages de compatibilité dans `pubspec.yaml`,
versions exactes verrouillées dans `pubspec.lock` ( vérifiées par
`tools/ci/pub_get.sh` ), et épinglage natif pour Godot, `godot-cpp`,
PDFium, ONNX Runtime et les codecs. Les paquets Dart qui disparaissent
ne sont pas mis à jour pendant la migration.
