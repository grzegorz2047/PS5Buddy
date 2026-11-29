#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Build a complete, fsck_ufs-verified standalone PS5Buddy PPSA83602.ffpkg (and optional
# ProsperoStore PPSA83602.zip) on Linux (Ubuntu 24.04 / GitHub Actions) from pins.env.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
# shellcheck source=../pins.env
. "$root/pins.env"

ps5buddy_runtime=""
output=""
zip_output=""
content_version="01.000.001"
work="$root/.work/standalone-ffpkg"
wine_cache="$root/.work/wine-cache"
llvm_bin=""
jobs=$(nproc 2>/dev/null || echo 4)

while [ $# -gt 0 ]; do
  case "$1" in
    --runtime) ps5buddy_runtime=$2; shift 2 ;;
    --output) output=$2; shift 2 ;;
    --zip-output) zip_output=$2; shift 2 ;;
    --content-version) content_version=$2; shift 2 ;;
    --work) work=$2; shift 2 ;;
    --wine-cache) wine_cache=$2; shift 2 ;;
    --llvm-bin) llvm_bin=$2; shift 2 ;;
    --jobs) jobs=$2; shift 2 ;;
    *) echo "Unknown argument: $1" >&2; exit 2 ;;
  esac
done

[ -n "$ps5buddy_runtime" ] && [ -d "$ps5buddy_runtime" ] || { echo "--runtime directory is required" >&2; exit 2; }
[ -n "$output" ] || { echo "--output path/to/PPSA83602.ffpkg is required" >&2; exit 2; }

if [ -z "$llvm_bin" ]; then
  for candidate in /usr/lib/llvm-18/bin /usr/lib/llvm-19/bin /usr/lib/llvm-20/bin /usr/bin; do
    if [ -x "$candidate/clang" ] && [ -x "$candidate/ld.lld" ]; then
      llvm_bin="$candidate"
      break
    fi
  done
fi
[ -n "$llvm_bin" ] && [ -x "$llvm_bin/clang" ] && [ -x "$llvm_bin/ld.lld" ] || {
  echo "clang + ld.lld not found (install clang-18 lld-18 or pass --llvm-bin)" >&2
  exit 1
}

export PATH="$llvm_bin:$PATH"
mkdir -p "$work" "$wine_cache"
work=$(cd "$work" && pwd)
wine_cache=$(cd "$wine_cache" && pwd)
ps5buddy_runtime=$(cd "$ps5buddy_runtime" && pwd)

download_checked() {
  local url=$1 dest=$2 sha=$3
  if [ ! -f "$dest" ]; then
    echo "==> Downloading $(basename "$dest")"
    curl -fsSL --retry 4 --retry-delay 5 -o "$dest.part" "$url"
    mv "$dest.part" "$dest"
  fi
  echo "$sha  $dest" | sha256sum -c - >/dev/null || {
    echo "SHA-256 mismatch for $dest" >&2
    rm -f "$dest"
    exit 1
  }
}

fetch_commit() {
  local repo=$1 rev=$2 dir=$3
  if [ ! -d "$dir/.git" ]; then
    git init -q "$dir"
    git -C "$dir" remote add origin "$repo"
  fi
  if ! git -C "$dir" cat-file -e "$rev^{commit}" 2>/dev/null; then
    echo "==> Fetching $(basename "$dir") @ ${rev:0:12}"
    git -C "$dir" fetch -q --depth 1 origin "$rev"
  fi
  git -C "$dir" checkout -q --force "$rev"
  git -C "$dir" clean -q -fdx
}

# 1. Verified binary archives (PS5 Payload SDK & prospero-win v0.3.0 release)
sdk_zip="$work/ps5-payload-sdk-${PS5_SDK_TAG}.zip"
download_checked "https://github.com/ps5-payload-dev/sdk/releases/download/${PS5_SDK_TAG}/ps5-payload-sdk.zip" \
  "$sdk_zip" "$PS5_SDK_SHA256"

sdk="$work/ps5-payload-sdk"
if [ ! -x "$sdk/bin/prospero-clang" ]; then
  rm -rf "$sdk"
  unzip -q "$sdk_zip" -d "$work"
  chmod +x "$sdk"/bin/*
fi
export PS5_PAYLOAD_SDK="$sdk"

pw_zip="$work/prospero-win-${PROSPERO_WIN_TAG}.zip"
download_checked "https://github.com/mpereiraesaa/prospero-win/releases/download/${PROSPERO_WIN_TAG}/prospero-win-${PROSPERO_WIN_TAG}.zip" \
  "$pw_zip" "$PROSPERO_WIN_ZIP_SHA256"

# 2. Ensure speech.dll is present in runtime stage (auto-download pinned speech.cpp if omitted)
runtime_stage="$work/ps5buddy-runtime-stage"
rm -rf "$runtime_stage"
cp -a "$ps5buddy_runtime" "$runtime_stage"
if [ ! -f "$runtime_stage/speech.dll" ]; then
  speech_zip="$wine_cache/${SPEECH_CPP_WIN_ZIP}"
  download_checked "https://github.com/nyosegawa/speech.cpp/releases/download/v${SPEECH_CPP_VERSION}/${SPEECH_CPP_WIN_ZIP}" \
    "$speech_zip" "$SPEECH_CPP_WIN_SHA256"
  speech_ext="$work/speech-extract"
  rm -rf "$speech_ext"
  unzip -q "$speech_zip" -d "$speech_ext"
  found_dll=$(find "$speech_ext" -name 'speech.dll' -type f | head -n 1)
  [ -n "$found_dll" ] || { echo "speech.dll not found inside ${SPEECH_CPP_WIN_ZIP}" >&2; exit 1; }
  cp "$found_dll" "$runtime_stage/speech.dll"
  found_lic=$(find "$speech_ext" -iname 'LICENSE*' -type f | head -n 1 || true)
  if [ -n "$found_lic" ]; then
    mkdir -p "$runtime_stage/licenses"
    cp "$found_lic" "$runtime_stage/licenses/speech.cpp-LICENSE.txt"
  fi
fi

# 2b. Bundle pinned llama.cpp Vulkan DLLs for local Cascade LLM (Bielik / Qwen3 / Gemma 3)
if [ ! -f "$runtime_stage/llama.dll" ]; then
  llama_zip="$wine_cache/${LLAMA_CPP_WIN_ZIP}"
  download_checked "https://github.com/ggml-org/llama.cpp/releases/download/${LLAMA_CPP_TAG}/${LLAMA_CPP_WIN_ZIP}" \
    "$llama_zip" "$LLAMA_CPP_WIN_SHA256"
  llama_ext="$work/llama-extract"
  rm -rf "$llama_ext"
  unzip -q "$llama_zip" -d "$llama_ext"
  for dll in llama.dll ggml.dll ggml-base.dll ggml-vulkan.dll ggml-cpu-haswell.dll ggml-cpu-x64.dll libomp.dll; do
    found=$(find "$llama_ext" -name "$dll" -type f | head -n 1 || true)
    [ -n "$found" ] || { echo "$dll not found inside ${LLAMA_CPP_WIN_ZIP}" >&2; exit 1; }
    cp "$found" "$runtime_stage/$dll"
  done
  llama_lic=$(find "$llama_ext" -iname 'LICENSE*' -type f | head -n 1 || true)
  if [ -n "$llama_lic" ]; then
    mkdir -p "$runtime_stage/licenses"
    cp "$llama_lic" "$runtime_stage/licenses/llama.cpp-LICENSE.txt"
  fi
fi

# 2c. Bundle pinned sherpa-onnx v1.13.8 MT DLLs + espeak-ng-data for local Polish/EN Piper ONNX TTS
if [ ! -f "$runtime_stage/sherpa-onnx-c-api.dll" ]; then
  sherpa_tar="$wine_cache/${SHERPA_ONNX_WIN_TAR}"
  download_checked "https://github.com/k2-fsa/sherpa-onnx/releases/download/${SHERPA_ONNX_TAG}/${SHERPA_ONNX_WIN_TAR}" \
    "$sherpa_tar" "$SHERPA_ONNX_WIN_SHA256"
  sherpa_ext="$work/sherpa-extract"
  rm -rf "$sherpa_ext"
  mkdir -p "$sherpa_ext"
  tar -xjf "$sherpa_tar" -C "$sherpa_ext"
  for dll in sherpa-onnx-c-api.dll onnxruntime.dll; do
    found=$(find "$sherpa_ext" -name "$dll" -type f | head -n 1 || true)
    [ -n "$found" ] || { echo "$dll not found inside ${SHERPA_ONNX_WIN_TAR}" >&2; exit 1; }
    cp "$found" "$runtime_stage/$dll"
  done
fi
if [ ! -d "$runtime_stage/espeak-ng-data" ]; then
  espeak_zip="$wine_cache/${ESPEAK_NG_DATA_ZIP}"
  download_checked "https://github.com/k2-fsa/sherpa-onnx/releases/download/tts-models/${ESPEAK_NG_DATA_ZIP}" \
    "$espeak_zip" "$ESPEAK_NG_DATA_SHA256"
  espeak_ext="$work/espeak-extract"
  rm -rf "$espeak_ext"
  unzip -q "$espeak_zip" -d "$espeak_ext"
  found_espeak=$(find "$espeak_ext" -type d -name 'espeak-ng-data' | head -n 1 || true)
  [ -n "$found_espeak" ] || { echo "espeak-ng-data directory not found inside ${ESPEAK_NG_DATA_ZIP}" >&2; exit 1; }
  cp -a "$found_espeak" "$runtime_stage/espeak-ng-data"
fi

# 3. Native app boilerplate (app CRT + high-base ps5-native-tool) and PRX foundation
foundation="$work/foundation"
fetch_commit "$BOILERPLATE_REPO" "$BOILERPLATE_REV" "$foundation"

prx_foundation="$work/prx-foundation"
fetch_commit "$BOILERPLATE_REPO" "$BOILERPLATE_PRX_REV" "$prx_foundation"

mkdir -p "$foundation/build/host" "$prx_foundation/build/host"
app_native_tool="$foundation/build/host/ps5-native-tool"
if [ ! -x "$app_native_tool" ]; then
  echo "==> Building app ps5-native-tool"
  "$llvm_bin/clang++" -std=c++20 -O2 \
    "$foundation/tooling/native/native_app_builder.cpp" \
    "$foundation/tooling/native/self_container.cpp" \
    "$foundation/tooling/native/elf_object.cpp" \
    "$foundation/tooling/native/sce_module_writer.cpp" \
    -lz -o "$app_native_tool"
fi
prx_native_tool="$prx_foundation/build/host/ps5-native-tool"
if [ ! -x "$prx_native_tool" ]; then
  echo "==> Building PRX ps5-native-tool"
  "$llvm_bin/clang++" -std=c++20 -O2 \
    "$prx_foundation/tooling/native/native_app_builder.cpp" \
    "$prx_foundation/tooling/native/self_container.cpp" \
    "$prx_foundation/tooling/native/elf_object.cpp" \
    "$prx_foundation/tooling/native/sce_module_writer.cpp" \
    -lz -o "$prx_native_tool"
fi

# 4. UFS2Tool (.NET 8)
ufs2_src="$work/UFS2Tool"
ufs2_dll="$ufs2_src/bin/Release/net8.0/UFS2Tool.dll"
if [ ! -f "$ufs2_dll" ]; then
  fetch_commit "$UFS2TOOL_REPO" "$UFS2TOOL_REV" "$ufs2_src"
  echo "==> Building UFS2Tool"
  dotnet build "$ufs2_src/UFS2Tool.csproj" -c Release -v minimal
fi

# 5. Patched prospero-win source (HEAD stays at PROSPERO_WIN_REV for build_runner.py verification)
pw_src="$work/prospero-win"
fetch_commit "$PROSPERO_WIN_REPO" "$PROSPERO_WIN_REV" "$pw_src"
bash "$root/tools/apply-prospero-win.sh" "$pw_src"

# 6. Patched wineserver.prx + ntdll.prx + report.json (cached in wine_cache)
cached_wine="$wine_cache/wine-build"
if [ ! -f "$cached_wine/prx/sce_module/wineserver.prx" ] || [ ! -f "$cached_wine/prx/sce_module/ntdll.prx" ] || [ ! -f "$cached_wine/report.json" ]; then
  echo "==> Building PS5 wineserver.prx & ntdll.prx (Wine ${WINE_REV:0:12})"
  wine_src="$work/wine-source"
  fetch_commit "$WINE_REPO" "$WINE_REV" "$wine_src"

  host_build="$work/wine-host-tools"
  mkdir -p "$host_build"
  if [ ! -x "$host_build/tools/winebuild/winebuild" ]; then
    (
      cd "$host_build"
      "$wine_src/configure" --enable-archs=i386,x86_64 --disable-tests \
        --without-x --without-freetype --without-wayland --without-gstreamer >/dev/null
      make -j"$jobs" tools/winebuild/winebuild tools/widl/widl tools/winegcc/winegcc tools/wrc/wrc tools/wmc/wmc >/dev/null
    )
  fi

  wine_ps5_work="$work/wine-ps5"
  rm -rf "$wine_ps5_work"
  bash "$pw_src/tools/build_wine_ps5.sh" \
    --work "$wine_ps5_work" \
    --source "$wine_src" \
    --host-tools "$host_build" \
    --sdk "$sdk" \
    --foundation "$prx_foundation" \
    --prx-foundation "$prx_foundation" \
    --jobs "$jobs"

  rm -rf "$cached_wine"
  mkdir -p "$cached_wine/prx/sce_module"
  cp "$wine_ps5_work/prx/sce_module/wineserver.prx" "$cached_wine/prx/sce_module/wineserver.prx"
  cp "$wine_ps5_work/prx/sce_module/ntdll.prx" "$cached_wine/prx/sce_module/ntdll.prx"
  cp "$wine_ps5_work/report.json" "$cached_wine/report.json"
fi

# 7. Clean PS5 console prefix seed (cached in wine_cache)
cached_prefix="$wine_cache/prefix-seed"
if [ ! -f "$cached_prefix/system.reg" ] || [ ! -f "$cached_prefix/dosdevices/.pw-symlinks" ]; then
  echo "==> Initializing clean PS5 console Wine prefix seed"
  rm -rf "$cached_prefix"
  PYTHONPATH="$root" python3 -m standalone.native.build_prefix_seed \
    --release-zip "$pw_zip" \
    --output "$cached_prefix"
fi

# 8. Bundled MIT lapy.elf one-shot helper for PPSA83602
lapy_src="$work/PS5-Lapy-JB-Daemon"
fetch_commit "$LAPY_REPO" "$LAPY_REV" "$lapy_src"
echo "==> Building lapy.elf for PPSA83602"
python3 "$lapy_src/tools/build_owned_daemon.py" \
  --sdk "$sdk" \
  --logging-client "$pw_src/native/ps5log" \
  --elf-helper \
  --title PPSA83602
lapy_elf="$lapy_src/build/owned_root_helper-PPSA83602/lapy.elf"
[ -f "$lapy_elf" ] || { echo "Missing built lapy.elf" >&2; exit 1; }

# 9. MIT native launcher (eboot.bin)
launcher_bin="$work/eboot-mit.bin"
rm -f "$launcher_bin"
echo "==> Building MIT native launcher (eboot.bin)"
PYTHONPATH="$root" python3 -m standalone.native.build_launcher \
  --sdk "$sdk" \
  --llvm-bin "$llvm_bin" \
  --native-tool "$app_native_tool" \
  --output "$launcher_bin" \
  --with-seed

# 10. Patched PS5 Wine runner (pw_runner.bin + win/wine modules + lapy.elf)
runner_dir="$work/runner-standalone"
rm -rf "$runner_dir"
echo "==> Building patched PS5Buddy runner (PPSA83602)"
PYTHONPATH="$root" python3 -m standalone.native.build_runner \
  "$pw_src" "$foundation" "$sdk" "$llvm_bin" "$app_native_tool" "$pw_zip" "$runner_dir" \
  --wine-build "$cached_wine" \
  --lapy-elf "$lapy_elf"

# 11. Stage PPSA83602 data seed (prefix + profiles + PS5Buddy runtime)
data_seed="$work/PPSA83602-seed"
rm -rf "$data_seed"
echo "==> Staging PPSA83602 data seed"
PYTHONPATH="$root" python3 -m standalone.stage "$data_seed" \
  --runtime "$runtime_stage" \
  --prefix-seed "$cached_prefix"

# 12. Assemble and fsck_ufs-verify PPSA83602.ffpkg (and optional ProsperoStore PPSA83602.zip)
rm -f "$output"
mkdir -p "$(dirname "$output")"
zip_args=()
if [ -n "$zip_output" ]; then
  rm -f "$zip_output"
  mkdir -p "$(dirname "$zip_output")"
  zip_args=(--zip-output "$zip_output")
fi
echo "==> Building UFS2 image ($content_version) -> $output"
PYTHONPATH="$root" python3 -m standalone.image \
  "$runner_dir" "$output" \
  --launcher "$launcher_bin" \
  --data-seed "$data_seed" \
  --content-version "$content_version" \
  --ufs2tool "$ufs2_dll" \
  "${zip_args[@]}"
