# ADR 0022: the Godot socle integrates desktop build presets

- Date: 2027-01-02
- Status: accepted
- Scope: Git lot 673, integration and compilation only

## Context

The Windows socle already builds the pinned GDExtension in Debug and
Release and exports the Windows Release scene. The migration needs the
same build entry points on Linux and macOS without turning a successful
compile into a claim of physical platform validation.

## Decision

1. CMakePresets.json provides Debug and Release configure, build and test
   presets for Windows, Linux and macOS. Windows keeps the proven Ninja
   trees build/godot-socle/debug and build/godot-socle/release. Linux and
   macOS use separate single-config Makefiles trees below
   build/godot-socle/linux and build/godot-socle/macos.
2. The extension keeps its exact Windows names. Linux uses
   liblestang_extension.linux.template_<config>.x86_64.so and macOS uses
   liblestang_extension.macos.template_<config>.dylib. CMake supplies the
   platform suffix; the descriptor carries the matching feature entries.
3. CTest builds and runs the existing resource-limits and PDF-render
   contract smokes. The headless Godot check is opt-in through
   LESTANG_GODOT_EXE and requires staged extension binaries and warm import
   caches; it is not registered by the compile-only CI jobs.
4. The export preset file gains Linux and macOS entries. Linux pins
   x86_64. The macOS entry leaves binary_format/architecture at the Godot
   default in this integration lot; the physical macOS target lot must
   align that choice with the extension architecture and export template.
5. Dedicated CI jobs compile and test both configurations on the Linux x64
   and macOS bands. They do not install a Godot SDK, export an application,
   or claim a GUI run.
6. The house macOS runner provisions CMake 4.5.2 through
   tools/ci/provision_macos_cmake.sh. The script downloads the official
   Kitware macOS universal archive, verifies its pinned SHA-256 before
   extraction, and installs it side-by-side below ~/tools/cmake-4.5.2.
   It refuses an implicit upgrade, preserves an incomplete existing root,
   and publishes CMAKE_BIN and CTEST_BIN. The GitHub-hosted fallback uses
   its preinstalled build tools.

## Validation boundary

Compilation is not physical validation. Lot 673 proves configuration,
native compilation and portable smoke execution only. It does not prove
text rendering, DPI scaling, ClearType, 100/150/200 percent scaling,
multi-monitor behavior, Linux or macOS exports, or X11/Wayland behavior.
Lot 674 owns the Windows text/DPI/multi-monitor probe and its physical
protocol. Lot 675 owns the Release-export comparison of X11 and Wayland,
including the documented X11 fallback. No macOS ARM64 or universal export
is claimed here; macOS compilation remains host-default.

## Commands

Run CMake from the appropriate desktop toolchain. On Windows, use the
proven x64 Developer PowerShell and keep the existing build script or use:

    cmake --preset windows-debug
    cmake --build --preset windows-debug
    ctest --preset windows-debug
    cmake --preset windows-release
    cmake --build --preset windows-release
    ctest --preset windows-release

Linux and macOS use the corresponding linux-* and macos-* preset names.
The build presets build the extension and the native smoke executables.
