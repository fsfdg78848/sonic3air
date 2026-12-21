#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PROJECT="$ROOT/Oxygen/sonic3air"
CMAKE_SOURCE="$PROJECT/build/_cmake"
CMAKE_BUILD="$CMAKE_SOURCE/build"
TEMPLATE="$PROJECT/_master_image_template"
ASSETS="$PROJECT/build/_android/app/src/main/assets"

fail() {
  echo "ERROR: $*" >&2
  exit 1
}

for command in cmake xvfb-run; do
  command -v "$command" >/dev/null 2>&1 || fail "Required command not found: $command"
done

for path in \
  "$CMAKE_SOURCE/CMakeLists.txt" \
  "$PROJECT/oxygenproject.json" \
  "$PROJECT/config.json" \
  "$TEMPLATE/config.json" \
  "$PROJECT/source/sonic3air/helper/PackageBuilder.cpp" \
  "$PROJECT/data" \
  "$PROJECT/scripts" \
  "$ROOT/Oxygen/oxygenengine/data"; do
  [[ -e "$path" ]] || fail "Required source path is missing: $path"
done

mkdir -p "$TEMPLATE/data"

# Build the native Linux helper used by the repository's own mastering scripts.
PARALLEL="$(printenv CMAKE_BUILD_PARALLEL_LEVEL || true)"
[[ -n "$PARALLEL" ]] || PARALLEL=2

cmake -S "$CMAKE_SOURCE" -B "$CMAKE_BUILD" \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_OXYGEN_ENGINEAPP=OFF \
  -DBUILD_OXYGEN_SERVER=OFF \
  -DUSE_DISCORD=OFF
cmake --build "$CMAKE_BUILD" --target Sonic3AIR --parallel "$PARALLEL"

PACKER="$PROJECT/sonic3air_linux"
[[ -x "$PACKER" ]] || fail "CMake did not produce the expected Linux packer: $PACKER"

(
  cd "$PROJECT"

  # First pack creates data/metadata.json, which the normal engine startup checks.
  "./sonic3air_linux" -pack

  # The official mastering flow generates the compiled script package before
  # copying packages into the Android project's assets directory.
  xvfb-run -a env \
    LIBGL_ALWAYS_SOFTWARE=1 \
    SDL_AUDIODRIVER=dummy \
    "./sonic3air_linux" -dumpcppdefinitions -nativize
)

# Fail rather than producing an APK containing incomplete or empty game data.
for package in enginedata.bin gamedata.bin audiodata.bin; do
  source_file="$PROJECT/$package"
  [[ -s "$source_file" ]] || fail "Package generation did not produce $source_file"
  cp -f "$source_file" "$TEMPLATE/data/$package"
done

for source_file in \
  "$PROJECT/saves/scripts.bin" \
  "$PROJECT/data/metadata.json"; do
  [[ -s "$source_file" ]] || fail "Required generated file is missing or empty: $source_file"
done
cp -f "$PROJECT/saves/scripts.bin" "$TEMPLATE/data/scripts.bin"
cp -f "$PROJECT/data/metadata.json" "$TEMPLATE/data/metadata.json"

# Match the repository's official mastering_android.bat staging layout:
# assets/config.json and assets/data/*.bin. Remastered audio is intentionally
# omitted because the Android app can download it internally.
rm -rf "$ASSETS"
mkdir -p "$ASSETS/data"
cp -f "$TEMPLATE/config.json" "$ASSETS/config.json"
cp -f \
  "$TEMPLATE/data/enginedata.bin" \
  "$TEMPLATE/data/gamedata.bin" \
  "$TEMPLATE/data/audiodata.bin" \
  "$TEMPLATE/data/scripts.bin" \
  "$TEMPLATE/data/metadata.json" \
  "$ASSETS/data/"
rm -f "$ASSETS/data/audioremaster.bin"

for relative_path in \
  config.json \
  data/enginedata.bin \
  data/gamedata.bin \
  data/audiodata.bin \
  data/scripts.bin \
  data/metadata.json; do
  [[ -s "$ASSETS/$relative_path" ]] || fail "Staged Android asset is missing or empty: $relative_path"
done

printf '\nAndroid runtime assets staged successfully:\n'
find "$ASSETS" -type f -printf '%P  %s bytes\n' | sort
