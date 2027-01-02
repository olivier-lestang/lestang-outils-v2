#!/usr/bin/env bash
# Lot 673: provision the pinned CMake used by the house macOS runner.
# The official Kitware archive and its SHA-256 are verified before installation.
set -euo pipefail

readonly CMAKE_VERSION="4.5.2"
readonly ARCHIVE_ROOT="cmake-${CMAKE_VERSION}-macos-universal"
readonly ARCHIVE_NAME="${ARCHIVE_ROOT}.tar.gz"
readonly ARCHIVE_SHA256="55d0cc30ab949dfa074a84cce5b90b45554ed035e032cd6470bc8dae09e86778"
readonly ARCHIVE_URL="https://github.com/Kitware/CMake/releases/download/v${CMAKE_VERSION}/${ARCHIVE_NAME}"
readonly INSTALL_ROOT="${LESTANG_CMAKE_ROOT:-${HOME}/tools/cmake-${CMAKE_VERSION}}"

work_dir=""
staging_dir=""
cleanup() {
  if [ -n "$staging_dir" ] && [ -d "$staging_dir" ]; then
    rm -rf "$staging_dir"
  fi
  if [ -n "$work_dir" ] && [ -d "$work_dir" ]; then
    rm -rf "$work_dir"
  fi
}
trap cleanup EXIT

located=""
locate_tool() {
  local tool="$1"
  local candidate
  located=""
  if candidate=$(command -v "$tool" 2>/dev/null); then
    located="$candidate"
    return 0
  fi
  for candidate in \
    "/opt/homebrew/bin/$tool" \
    "/usr/local/bin/$tool" \
    "/usr/bin/$tool" \
    "/bin/$tool" \
    "/Applications/CMake.app/Contents/bin/$tool"
  do
    if [ -x "$candidate" ]; then
      located="$candidate"
      return 0
    fi
  done
  return 1
}

tool_version() {
  "$1" --version | awk 'NR == 1 { print $3 }'
}

cmake_bin="$INSTALL_ROOT/$ARCHIVE_ROOT/CMake.app/Contents/bin/cmake"
ctest_bin="$(dirname "$cmake_bin")/ctest"

if [ -x "$cmake_bin" ]; then
  echo "The pinned CMake $CMAKE_VERSION is already available at $cmake_bin"
elif [ -e "$INSTALL_ROOT" ]; then
  echo "::error::The pinned CMake root $INSTALL_ROOT exists but is incomplete. Move it aside before retrying; this script will not delete it."
  exit 1
elif locate_tool cmake; then
  cmake_bin="$located"
  ctest_bin="$(dirname "$cmake_bin")/ctest"
  existing_version=$(tool_version "$cmake_bin")
  if [ "$existing_version" != "$CMAKE_VERSION" ]; then
    echo "::error::CMake $existing_version is installed at $cmake_bin, but lot 673 pins $CMAKE_VERSION. Refusing an implicit CMake upgrade."
    exit 1
  fi
  echo "The pinned CMake $CMAKE_VERSION is already available at $cmake_bin"
else
  if [ "$(uname -s)" != "Darwin" ]; then
    echo "::error::The pinned macOS archive can only be installed on Darwin."
    exit 1
  fi
  case "$(uname -m)" in
    arm64|x86_64) ;;
    *)
      echo "::error::The pinned universal archive does not support $(uname -m)."
      exit 1
      ;;
  esac

  install_parent="$(dirname "$INSTALL_ROOT")"
  work_parent="${RUNNER_TEMP:-${TMPDIR:-/tmp}}"
  mkdir -p "$install_parent" "$work_parent"
  work_dir=$(mktemp -d "$work_parent/lestang-cmake-${CMAKE_VERSION}.XXXXXX")
  archive="$work_dir/$ARCHIVE_NAME"

  echo "Downloading the official Kitware CMake $CMAKE_VERSION macOS universal archive"
  curl --fail --silent --show-error --location --retry 3 --retry-delay 5 --retry-connrefused "$ARCHIVE_URL" --output "$archive"
  printf '%s  %s\n' "$ARCHIVE_SHA256" "$archive" | shasum -a 256 -c

  staging_dir=$(mktemp -d "$install_parent/.cmake-${CMAKE_VERSION}.XXXXXX")
  tar -xzf "$archive" -C "$staging_dir"
  staged_bin="$staging_dir/$ARCHIVE_ROOT/CMake.app/Contents/bin"
  if [ ! -x "$staged_bin/cmake" ] || [ ! -x "$staged_bin/ctest" ]; then
    echo "::error::The pinned archive did not contain the expected CMake.app executables."
    exit 1
  fi
  if [ -e "$INSTALL_ROOT" ]; then
    echo "::error::The pinned CMake root $INSTALL_ROOT appeared during installation. Refusing to replace it."
    exit 1
  fi
  mv "$staging_dir" "$INSTALL_ROOT"
  staging_dir=""
  cmake_bin="$INSTALL_ROOT/$ARCHIVE_ROOT/CMake.app/Contents/bin/cmake"
  ctest_bin="$(dirname "$cmake_bin")/ctest"
  echo "Installed the pinned CMake $CMAKE_VERSION at $cmake_bin"
fi

actual_version=$(tool_version "$cmake_bin")
if [ "$actual_version" != "$CMAKE_VERSION" ]; then
  echo "::error::CMake $actual_version answered at $cmake_bin instead of the pinned $CMAKE_VERSION."
  exit 1
fi

if [ ! -x "$ctest_bin" ]; then
  if locate_tool ctest; then
    ctest_bin="$located"
  else
    echo "::error::CTest was not found beside the pinned CMake."
    exit 1
  fi
fi

actual_ctest_version=$(tool_version "$ctest_bin")
if [ "$actual_ctest_version" != "$CMAKE_VERSION" ]; then
  echo "::error::CTest $actual_ctest_version answered at $ctest_bin instead of the pinned $CMAKE_VERSION."
  exit 1
fi

export CMAKE_BIN="$cmake_bin"
export CTEST_BIN="$ctest_bin"
export PATH="$(dirname "$cmake_bin"):$(dirname "$ctest_bin"):$PATH"
if [ -n "${GITHUB_ENV:-}" ]; then
  {
    echo "CMAKE_BIN=$cmake_bin"
    echo "CTEST_BIN=$ctest_bin"
    echo "PATH=$PATH"
  } >> "$GITHUB_ENV"
fi

printf 'Pinned CMake: %s\nPinned CTest: %s\n' "$cmake_bin" "$ctest_bin"
"$cmake_bin" --version
"$ctest_bin" --version
