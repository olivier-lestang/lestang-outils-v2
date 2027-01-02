# ADR 0021: the presentation of the house walks to Godot 4.7.2 Standard with C++

- Date: 2027-01-01
- Status: accepted
- Scope: the cadrage of the Godot migration ( canvas lot 0 )
- History: drafted as Git lot 654, completed as Git lot 668 after the lot number was skipped

## Context

Flutter 3.50.4 carried the house for years, and the C++ cores never
depended on it: PDF, OCR, images, cryptography, layout, the sandboxed
workers and the OS adapters live in `native/` and speak to Dart only
through narrow bridges. The question of the UI framework was settled on
01/01/2027: the presentation layer migrates to Godot, every C++ core
stays, and Flutter leaves only after the Release parity is proven.

The socle already answers ( Git lot 653 ): godot-cpp is pinned by
FetchContent, the `lestang_extension` GDExtension builds in Debug and
Release, and the CI proves the service call from a Godot scene on the
Windows band of the house.

## Decision

1. Godot 4.7.2 **Standard** is the presentation framework of the
   house: scenes, controls, assets and the desktop export. The editor
   and the export templates pinned on the runners are Standard; the
   .NET editor is out.
2. The application services, the domain, the workers and the OS
   adapters stay in C++ and answer Godot through the GDExtension.
   `godot-cpp` stays pinned at commit
   `7d69bf214ce5f4bd2a75ce9047f606bdd536e679` ( tag 10.0.1-stable )
   with `GODOTCPP_API_VERSION "4.7"`.
3. GDScript carries the UI glue and the light orchestration only.
   C#/.NET is rejected: no .NET runtime ships in the packages.
4. The sandbox doctrine does not move: untrusted content is treated by
   the sandboxed C++ workers, fail-closed, and no unsandboxed fallback
   appears on the Godot path.
5. The scope is frozen: desktop Windows, Linux and macOS. Android,
   iOS and web are out of the Godot target.
6. Flutter 3.50.4 remains the oracle until the switchover lot ( canvas
   lot 11 ). Nothing of Flutter is uninstalled before the Release
   parity, and the runners keep both toolchains until then.

## Alternatives rejected

- **C#/.NET**: a second language for the services and a .NET runtime
  in every package, against the definition of done of the house.
- **A full GDScript application**: the services would drift out of
  the C++ cores that the tests and the sandbox already pin.
- **A Qt or GTK4 port**: the Linux dependency question is closed by
  the inventory ( `docs/GODOT-DEPENDENCIES.md` ); the Flutter runner
  leaves with Flutter and nothing is ported to GTK4.

## Linux dependencies named deprecated, outside the GTK3 of the Flutter runner

- **GLib/GIO** ( LGPL-2.1-or-later ): only the Flutter GTK3 runner
  needs them on the Linux path of the house; no native core or worker
  links them.
- **pkg-config / pkgconf**: build tooling only, kept while a native
  build queries `.pc` files; it is not a runtime dependency of the
  target.

The Dart transitives `xdg_directories` and `posix` leave with Flutter.
Nothing else in the native Linux path is deprecated: the threads and
the loading libraries of the workers stay. The precise inventory,
licences and per-OS reading live in `docs/GODOT-DEPENDENCIES.md`.

## Consequences

- The canvas lots walk one by one, each on its branch, squashed on
  main without `[skip ci]`, with the ceiling of the pins walking with
  them. The rollback procedure is documented in
  `docs/GODOT-ROLLBACK.md`.
- The CI keeps its band: `godot-socle` is law since Git lot 653, and
  every Godot lot proves itself there before the squash.
