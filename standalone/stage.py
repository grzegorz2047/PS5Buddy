# SPDX-License-Identifier: MIT
"""Stage the standalone PS5Buddy (PPSA83602) data seed or complete app folder."""

import argparse
from hashlib import file_digest, sha256
import json
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory


ROOT = Path(__file__).resolve().parent.parent
TITLE_ID = "PPSA83602"
TITLE_NAME = "PS5Buddy"
APP_PROFILE_ID = "ps5buddy-haru"
APP_PROFILE = f"{APP_PROFILE_ID}.profile"
APP_EXE = "ps5buddy.exe"
APP_ARGS = "ps5buddy.args"
APP_SUBDIR = "prefix/drive_c/PS5Buddy"
RUNNER_EXECUTABLE = "runtime/pw_runner.bin"
CORE_RUNTIME_FILES = (
    "ps5buddy.exe",
    "speech.dll",
)
OPENSSL_DLL_PAIRS = (
    ("libssl-3-x64.dll", "libcrypto-3-x64.dll"),
    ("libssl-4-x64.dll", "libcrypto-4-x64.dll"),
)
OPTIONAL_CASCADE_DLLS = (
    "llama.dll",
    "ggml.dll",
    "ggml-base.dll",
    "ggml-vulkan.dll",
    "ggml-cpu-haswell.dll",
    "ggml-cpu-x64.dll",
    "libomp.dll",
    "sherpa-onnx-c-api.dll",
    "onnxruntime.dll",
)
RUNTIME_FILES = (
    *CORE_RUNTIME_FILES,
    "libssl-3-x64.dll",
    "libcrypto-3-x64.dll",
)


def resolve_runtime_files(runtime: Path) -> tuple[str, ...]:
    require_files(runtime, CORE_RUNTIME_FILES)
    found_pair = None
    for ssl_dll, crypto_dll in OPENSSL_DLL_PAIRS:
        if (runtime / ssl_dll).is_file() and (runtime / crypto_dll).is_file():
            found_pair = (ssl_dll, crypto_dll)
            break
    if found_pair is None:
        raise ValueError(
            f"Missing OpenSSL DLL pair in {runtime} (expected libssl-3-x64.dll + libcrypto-3-x64.dll "
            "or libssl-4-x64.dll + libcrypto-4-x64.dll)"
        )
    extras = tuple(name for name in OPTIONAL_CASCADE_DLLS if (runtime / name).is_file())
    return (*CORE_RUNTIME_FILES, *found_pair, *extras)


def require_files(root: Path, names: tuple[str, ...]) -> None:
    for name in names:
        file = root / name
        if not file.is_file() or file.stat().st_size == 0:
            raise ValueError(f"Missing or empty input: {file}")


def safe_tree(source: Path) -> None:
    """Pack normal files only. Console prefix links belong in .pw-symlinks tables."""
    if not source.is_dir() or source.is_symlink() or source.is_junction():
        raise ValueError(f"Expected a real directory: {source}")
    for directory, subdirs, files in source.walk(follow_symlinks=False):
        for name in subdirs + files:
            item = directory / name
            if item.is_symlink() or item.is_junction() or not (item.is_dir() or item.is_file()):
                raise ValueError(f"Unsupported package entry: {item}")


def verify_runner(runner: Path) -> None:
    safe_tree(runner)
    require_files(runner, (
        "eboot.bin", "sce_sys/param.json", "sce_sys/icon0.png", "sce_module/libc.prx",
        "win/wine/lib/wine/x86_64-unix/ntdll.prx",
        "win/wine/lib/wine/x86_64-unix/wineps5.prx", "SOURCES.txt",
    ))
    metadata = json.loads((runner / "sce_sys/param.json").read_text(encoding="utf-8-sig"))
    if not isinstance(metadata, dict) or metadata.get("titleId") != TITLE_ID:
        raise ValueError(f"Runner must already be built for {TITLE_ID}")
    writable = {"profiles", "prefix", "prefixes", "logs", "saves", "cache"}
    if any(entry.name.casefold() in writable for entry in runner.iterdir()):
        raise ValueError("Use a clean runner release folder without writable title data")


def verify_launcher(runner: Path, launcher: Path) -> None:
    require_files(launcher.parent, (launcher.name,))
    if launcher.is_symlink():
        raise ValueError("Use a regular file for the PS5Buddy launcher executable")
    code = launcher.read_bytes()
    if not code.startswith((b"\x7fELF", b"\x4f\x15\x3d\x1d")):
        raise ValueError("Use a native ELF or SELF launcher executable")
    if code == (runner / "eboot.bin").read_bytes():
        raise ValueError("Supply the independently built PS5Buddy launcher executable")
    if (runner / RUNNER_EXECUTABLE).exists():
        raise ValueError(f"The supplied runner already contains {RUNNER_EXECUTABLE}")


def copy_title(
    runner: Path, destination: Path, launcher: Path | None, *, content_version: str | None = None,
) -> None:
    shutil.copytree(runner, destination)
    if launcher is None:
        return

    eboot = destination / "eboot.bin"
    secondary = destination / RUNNER_EXECUTABLE
    secondary.parent.mkdir(exist_ok=True)
    eboot.rename(secondary)
    shutil.copy2(launcher, eboot)

    param = destination / "sce_sys/param.json"
    metadata = json.loads(param.read_text(encoding="utf-8-sig"))
    metadata["titleId"] = TITLE_ID
    metadata["conceptId"] = TITLE_ID[4:]
    metadata["contentId"] = f"UP9000-{TITLE_ID}_00-PS5BUDDYVOICE001"
    if content_version is not None:
        metadata["contentVersion"] = content_version
    locales = metadata.setdefault("localizedParameters", {})
    if not isinstance(locales, dict):
        raise ValueError("Invalid localizedParameters in runner metadata")
    default_language = locales.setdefault("defaultLanguage", "en-US")
    if not isinstance(default_language, str) or default_language in {"", "defaultLanguage"}:
        raise ValueError("Invalid defaultLanguage in runner metadata")
    locales.setdefault(default_language, {})
    for language, fields in locales.items():
        if language != "defaultLanguage":
            if not isinstance(fields, dict):
                raise ValueError(f"Invalid {language} locale in runner metadata")
            fields["titleName"] = TITLE_NAME
    param.write_text(json.dumps(metadata, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    shutil.copy2(ROOT / "standalone/assets/icon0.png", destination / "sce_sys/icon0.png")

    license_path = destination / "licenses/PS5Buddy-native-launcher.txt"
    license_path.parent.mkdir(exist_ok=True)
    with license_path.open("xb") as license_file:
        license_file.write((ROOT / "standalone/LICENSE").read_bytes())


def verify_prefix_seed(seed: Path) -> None:
    safe_tree(seed)
    require_files(seed, (
        "system.reg", "user.reg", "userdef.reg",
        "dosdevices/.pw-symlinks",
        "drive_c/windows/system32/cryptbase.dll",
    ))
    links = (seed / "dosdevices/.pw-symlinks").read_text(encoding="utf-8").splitlines()
    if "c:\t../drive_c" not in links or not (seed / "drive_c/windows").is_dir():
        raise ValueError("Prefix seed is missing the console C: drive mapping or Windows folder")
    if (seed / "drive_c/PS5Buddy").exists():
        raise ValueError("Use a clean prefix seed without pre-installed PS5Buddy files")


def verify_pe_binary(path: Path) -> None:
    with path.open("rb") as stream:
        if stream.read(2) != b"MZ":
            raise ValueError(f"Expected Windows PE binary (MZ header): {path}")


def stage(
    runtime: Path,
    output: Path,
    *,
    runner: Path | None = None,
    seed: Path | None = None,
    launcher: Path | None = None,
    profile_path: Path | None = None,
    args_path: Path | None = None,
) -> None:
    runtime_files = resolve_runtime_files(runtime)
    require_files(runtime, runtime_files)
    for name in runtime_files:
        verify_pe_binary(runtime / name)

    src_profile = profile_path or (ROOT / "ps5" / APP_PROFILE)
    src_args = args_path or (ROOT / "ps5" / APP_ARGS)
    require_files(src_profile.parent, (src_profile.name,))
    require_files(src_args.parent, (src_args.name,))

    if runner is not None and seed is None:
        raise ValueError("Supply --prefix-seed to stage a complete app")
    if seed is not None:
        verify_prefix_seed(seed)
    if launcher is not None and runner is None:
        raise ValueError("--launcher requires --runner and --prefix-seed")
    if runner is not None and seed is not None:
        verify_runner(runner)
        if launcher is not None:
            verify_launcher(runner, launcher)
        if output.name != TITLE_ID:
            raise ValueError(f"The complete app directory must be named {TITLE_ID}")

    for source in (runtime, runner, seed):
        if source is not None and output.resolve().is_relative_to(source.resolve()):
            raise ValueError(f"Output must be outside the input folder: {source}")
    if output.exists() or output.is_symlink():
        raise FileExistsError(f"Output already exists: {output}")

    output.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=output.parent, prefix="ps5buddy-stage-") as scratch:
        tree = Path(scratch) / TITLE_ID
        tree.mkdir(parents=True, exist_ok=True)
        if runner is not None and seed is not None:
            copy_title(runner, tree, launcher)
        if seed is not None:
            shutil.copytree(seed, tree / "prefix")

        app_dir = tree / APP_SUBDIR
        app_dir.mkdir(parents=True, exist_ok=True)
        for name in runtime_files:
            shutil.copy2(runtime / name, app_dir / name)
        shutil.copy2(src_args, app_dir / APP_ARGS)
        if (runtime / "espeak-ng-data").is_dir():
            safe_tree(runtime / "espeak-ng-data")
            shutil.copytree(runtime / "espeak-ng-data", app_dir / "espeak-ng-data", dirs_exist_ok=True)

        hashes = {}
        for item in sorted(app_dir.iterdir()):
            if item.is_file():
                with item.open("rb") as stream:
                    hashes[item.name] = file_digest(stream, "sha256").hexdigest()
        stamp = sha256()
        for name in sorted(hashes):
            stamp.update(f"{name}:{hashes[name]}\n".encode("ascii"))
        (app_dir / "runtime-stamp.txt").write_text(f"{stamp.hexdigest()}\n", encoding="ascii", newline="\n")

        lic_dst = app_dir / "licenses"
        lic_dst.mkdir(exist_ok=True)
        if (runtime / "licenses").is_dir():
            safe_tree(runtime / "licenses")
            shutil.copytree(runtime / "licenses", lic_dst, dirs_exist_ok=True)
        shutil.copy2(ROOT / "standalone/LICENSE", lic_dst / "PS5Buddy-MIT.txt")

        profiles = tree / "profiles"
        profiles.mkdir(exist_ok=True)
        shutil.copy2(src_profile, profiles / APP_PROFILE)
        (profiles / "profiles.lst").write_text(f"{APP_PROFILE}\n", encoding="ascii", newline="\n")

        record = {
            "title_id": TITLE_ID,
            "title_name": TITLE_NAME,
            "profile": APP_PROFILE,
            "contains_native_runner_and_prefix_seed": runner is not None,
            "ps5buddy_runtime_sha256": hashes,
        }
        (tree / "PS5BUDDY-BUILD.json").write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")

        if output.exists() or output.is_symlink():
            raise FileExistsError(f"Output already exists: {output}")
        tree.rename(output)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="Output directory for staged data seed or complete app")
    parser.add_argument("--runtime", type=Path, required=True,
                        help="Directory containing ps5buddy.exe, speech.dll, libssl-3-x64.dll, libcrypto-3-x64.dll")
    parser.add_argument("--runner", type=Path, help="Already packaged prospero-win runner for PPSA83602")
    parser.add_argument("--prefix-seed", type=Path, help="Clean PS5 console Wine64 prefix seed")
    parser.add_argument("--launcher", type=Path, help="Native MIT PS5Buddy eboot built from standalone/native/launcher.c")
    args = parser.parse_args()
    try:
        stage(
            args.runtime, args.output,
            runner=args.runner, seed=args.prefix_seed, launcher=args.launcher,
        )
    except (OSError, ValueError, KeyError) as error:
        parser.exit(1, f"stage: {error}\n")
    print(f"Staged PS5Buddy ({TITLE_ID}): {args.output.resolve()}")


if __name__ == "__main__":
    main()
