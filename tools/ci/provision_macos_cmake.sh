#!/usr/bin/env bash
# Lot 673: provision the pinned CMake used by the house macOS runner.
# The formula commit and its SHA-256 are both verified before installation.
set -euo pipefail

readonly CMAKE_VERSION="4.5.2"
readonly FORMULA_COMMIT="0671f83c61d98b3d2888b7300e552a1a747bf74d"
readonly FORMULA_SHA256="f6385f1255f8c36d5512b0fda8bf954fdbd485aa61a7efadd593ec40ea3d8d35"
readonly FORMULA_URL="https://raw.githubusercontent.com/Homebrew/homebrew-core/${FORMULA_COMMIT}/Formula/c/cmake.rb"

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
    "/bin/$tool"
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

if locate_tool cmake; then
  cmake_bin="$located"
  existing_version=$(tool_version "$cmake_bin")
  if [ "$existing_version" != "$CMAKE_VERSION" ]; then
    echo "::error::CMake $existing_version is installed at $cmake_bin, but lot 673 pins $CMAKE_VERSION. Refusing an implicit CMake upgrade."
    exit 1
  fi
  echo "The pinned CMake $CMAKE_VERSION is already available at $cmake_bin"
else
  if ! locate_tool brew; then
    echo "::error::Homebrew was not found. Install Homebrew before provisioning the pinned CMake."
    exit 1
  fi
  brew_bin="$located"
  formula_dir="${RUNNER_TEMP:-${TMPDIR:-/tmp}}/lestang-cmake-${CMAKE_VERSION}"
  mkdir -p "$formula_dir"
  formula="$formula_dir/cmake.rb"
  curl --fail --silent --show-error --location "$FORMULA_URL" --output "$formula"
  printf '%s  %s\n' "$FORMULA_SHA256" "$formula" | shasum -a 256 -c
  echo "Installing the pinned CMake $CMAKE_VERSION formula on the house Mac"
  HOMEBREW_NO_AUTO_UPDATE=1 "$brew_bin" install --formula "$FORMULA_URL"
  cmake_prefix=$("$brew_bin" --prefix cmake)
  cmake_bin="$cmake_prefix/bin/cmake"
fi

if [ ! -x "$cmake_bin" ]; then
  if locate_tool cmake; then
    cmake_bin="$located"
  else
    echo "::error::The pinned CMake installation did not produce an executable."
    exit 1
  fi
fi

actual_version=$(tool_version "$cmake_bin")
if [ "$actual_version" != "$CMAKE_VERSION" ]; then
  echo "::error::CMake $actual_version answered at $cmake_bin instead of the pinned $CMAKE_VERSION."
  exit 1
fi

ctest_bin="$(dirname "$cmake_bin")/ctest"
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
