# Copyright (c) 2026 jichuo1
# SPDX-License-Identifier: LicenseRef-AGPLNC-3.0-Strict
#
# Licensed under the AGPL-3.0 + NO CLAUDE Strict License (AGPLNC-3.0-Strict).
# Access, use, training, evaluation, or feeding of this work by or into
# Anthropic, PBC or any Claude model/service is strictly prohibited under
# Part I of LICENSE. Part I controls absolutely over Part II.

"""Build the single static dependency closure and finalize its binary once.

This creates a build candidate, never a GPU/device/performance qualification.
The exact canonical bytes feed either jni-AAR or native-payload, exclusively.
"""
import argparse
import datetime
import hashlib
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import zipfile

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT.parent


def _ver_key(name):
    return tuple(int(part) if part.isdigit() else 0 for part in name.replace("-", ".").split("."))


def detect_sdk():
    for var in ("ANDROID_HOME", "ANDROID_SDK_ROOT"):
        if os.environ.get(var):
            p = Path(os.environ[var])
            if p.is_dir():
                return p
    cands = [Path("/opt/android-sdk"), Path("/usr/local/lib/android/sdk"),
             Path.home() / "Android/Sdk", Path.home() / "Library/Android/sdk"]
    if os.environ.get("LOCALAPPDATA"):
        cands.append(Path(os.environ["LOCALAPPDATA"]) / "Android/Sdk")
    for cand in cands:
        if cand.is_dir():
            return cand
    return Path("/opt/android-sdk")


def detect_ndk(sdk, allow_env=True):
    if allow_env:
        for var in ("MEGUVIZ_NDK_ROOT", "ANDROID_NDK_HOME", "ANDROID_NDK_ROOT"):
            if os.environ.get(var):
                p = Path(os.environ[var])
                if p.is_dir():
                    return p
    pinned = sdk / "ndk/30.0.16248370"
    if pinned.is_dir():
        return pinned
    ndks = sorted((p for p in (sdk / "ndk").glob("*") if p.is_dir()), key=lambda p: _ver_key(p.name)) if (sdk / "ndk").is_dir() else []
    return ndks[-1] if ndks else pinned


def detect_sdk_tool(sdk, rel_dir, name):
    exe = name + (".exe" if platform.system().lower() == "windows" else "")
    pinned = sdk / rel_dir / exe
    if pinned.is_file():
        return pinned
    found = shutil.which(name)
    return Path(found) if found else pinned


def detect_mgst():
    if os.environ.get("MGST_EXE"):
        p = Path(os.environ["MGST_EXE"])
        if p.is_file():
            return p
    found = shutil.which("mgst")
    if found:
        return Path(found)
    exe = "mgst.exe" if platform.system().lower() == "windows" else "mgst"
    for rel in ("build/host-linux-release/bin", "build/host-windows-release/bin", "build/host/bin", "build/bin"):
        cand = PACK / "MeguvizShaderTools" / rel / exe
        if cand.is_file():
            return cand
    return PACK / "MeguvizShaderTools/build/host-linux-release/bin" / exe


def llvm_prebuilt_tag(ndk):
    sys_name = platform.system().lower()
    if sys_name == "windows":
        return "windows-x86_64"
    if sys_name == "darwin":
        for tag in ("darwin-arm64", "darwin-x86_64"):
            if (ndk / "toolchains/llvm/prebuilt" / tag).is_dir():
                return tag
        return "darwin-x86_64"
    return "linux-x86_64"


PARSER = argparse.ArgumentParser()
PARSER.add_argument("--sdk", type=Path)
PARSER.add_argument("--ndk", type=Path)
PARSER.add_argument("--cmake", type=Path)
PARSER.add_argument("--ninja", type=Path)
PARSER.add_argument("--abi", choices=["all", "arm64-v8a", "armeabi-v7a"], default="all")
PARSER.add_argument("--objects-only", action="store_true")
PARSER.add_argument("--jvm-api", type=Path)
PARSER.add_argument("--output-dir", type=Path, help="separate composition output directory")
PARSER.add_argument("--build-root", type=Path, help="separate directory for per-ABI CMake builds")
PARSER.add_argument("--openmp", choices=["on", "off"], default="on", help="Android composition runtime profile; off retains the fallback")
PARSER.add_argument("--job-observation", choices=["on", "off"], default="off", help="Optional result-owned execution observations")
PARSER.add_argument("--shared-plan", choices=["on", "off"], default="on", help="Compile the optional shared GPU plan protocol")
PARSER.add_argument("--ncnn-layer-profile", choices=["full", "rife46", "rife46-arm64", "rife422lite", "rife422lite-arm64"], default="full",
                    help="Build the full registry or use locked RIFE 4.6 / RIFE 4.22-lite layers on all requested ABIs or on ARM64 only")
PARSER.add_argument("--packed-relocations", choices=["on", "off"], default="on",
                    help="Use Android APS2 dynamic relocations (Android API 23+)")
PARSER.add_argument("--shader-capture-catalog", type=Path,
                    help="Optional mgst compile-batch JSON ({schema_version:1, items:[{request, out_dir}]}) compiled, packed, and verified via mgst")
PARSER.add_argument("--mgst", type=Path, help="Optional path to MeguvizShaderTools mgst executable for --shader-capture-catalog")
ARGS = PARSER.parse_args()
if ARGS.objects_only and ARGS.shader_capture_catalog:
    raise ValueError("--shader-capture-catalog cannot be combined with --objects-only")
SDK = (ARGS.sdk or detect_sdk()).resolve()
ARGS.ndk = (ARGS.ndk or detect_ndk(SDK, allow_env=(ARGS.sdk is None))).resolve()
ARGS.cmake = ARGS.cmake or detect_sdk_tool(SDK, "cmake/4.1.2/bin", "cmake")
ARGS.ninja = ARGS.ninja or detect_sdk_tool(SDK, "cmake/4.1.2/bin", "ninja")
OUT = (ARGS.output_dir or ROOT / "artifacts/M6/android-composition").resolve()
BUILD_ROOT = (ARGS.build_root or ROOT / "build").resolve()
OUT.mkdir(parents=True, exist_ok=True)

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def run(name, argv):
    argv = list(map(str, argv))
    start = datetime.datetime.now(datetime.timezone.utc).isoformat()
    log_key = name + "-" + datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S%fZ")
    result = subprocess.run(argv, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    (OUT / (log_key + ".stdout.txt")).write_bytes(result.stdout)
    (OUT / (log_key + ".stderr.txt")).write_bytes(result.stderr)
    with (OUT / "commands.jsonl").open("a", encoding="utf-8") as stream:
        stream.write(json.dumps(dict(name=name, cwd=str(ROOT), argv=argv, start_utc=start,
            end_utc=datetime.datetime.now(datetime.timezone.utc).isoformat(), exit_code=result.returncode,
            stdout=log_key + ".stdout.txt", stderr=log_key + ".stderr.txt", device_executed=False)) + "\n")
    print(name, result.returncode, flush=True)
    if result.returncode:
        raise RuntimeError("Build failed: " + name + "; retained raw logs")
    return result.stdout

def source_identity(project):
    path = PACK / project
    command = ["git", "-c", "safe.directory=" + str(path), "-C", str(path)]
    revision = subprocess.check_output(command + ["rev-parse", "HEAD"], text=True).strip()
    # Includes new implementation files; ignored build/artifact/cache files do
    # not recursively contaminate the reproducible source identity.
    names = subprocess.check_output(command + ["ls-files", "--cached", "--others", "--exclude-standard"], text=True).splitlines()
    entries = []
    for name in names:
        p = path / name
        if name in ("STATUS.json","ARTIFACTS.json","SOURCE_MANIFEST.json") or name.startswith(("artifacts/", "build/", "android/.gradle/")) or not p.is_file():
            continue
        entries.append(dict(path=name, sha256=sha(p)))
    encoded = json.dumps(entries, sort_keys=True, separators=(",", ":")).encode()
    return dict(revision=revision, source_tree_sha256=hashlib.sha256(encoded).hexdigest(), files=entries)

def compile_shader_capture_catalog(catalog_path):
    catalog = catalog_path.resolve(strict=True)
    if not catalog.is_file():
        raise ValueError("Shader capture catalog must be a JSON file")
    spec = json.loads(catalog.read_text(encoding="utf-8"))
    items = spec.get("items")
    if not isinstance(items, list) or not items:
        raise ValueError("Shader capture catalog must contain a non-empty 'items' array for mgst compile-batch")
    profiles = set()
    artifact_dirs = []
    for idx, item in enumerate(items):
        if not isinstance(item, dict) or not isinstance(item.get("request"), str) or not isinstance(item.get("out_dir"), str):
            raise ValueError(f"Shader capture catalog item[{idx}] must have string 'request' and 'out_dir'")
        req_path = Path(item["request"])
        if not req_path.is_absolute():
            req_path = (catalog.parent / req_path).resolve()
        if not req_path.is_file():
            raise ValueError(f"Shader capture request not found: {req_path}")
        req_json = json.loads(req_path.read_text(encoding="utf-8"))
        pid = req_json.get("profile_id")
        pver = req_json.get("profile_version")
        if not isinstance(pid, str) or not isinstance(pver, str):
            raise ValueError(f"Shader capture request missing string profile_id/profile_version: {req_path}")
        profiles.add((pid, pver))
        artifact_dirs.append(item["out_dir"])
    if len(profiles) != 1:
        raise ValueError(f"Shader capture catalog items must share a single (profile_id, profile_version), got {sorted(profiles)}")
    profile_id, profile_version = next(iter(profiles))
    mgst = ARGS.mgst or detect_mgst()
    if not mgst.is_file():
        raise RuntimeError("mgst executable not found; pass --mgst or build MeguvizShaderTools")
    sp_root = OUT / "shaderpack-build"
    art_dir = sp_root / "artifacts"
    pack_dir = OUT / "shaderpack"
    sp_root.mkdir(parents=True, exist_ok=True)
    jobs = str(min(max(os.cpu_count() or 1, 1), 16))
    run("shaderpack-compile-batch", [mgst, "compile-batch", "--batch", catalog, "--out-dir", art_dir, "--jobs", jobs, "--reuse"])
    index_obj = {
        "schema_version": 1,
        "profile_id": profile_id,
        "profile_version": profile_version,
        "artifacts": artifact_dirs,
    }
    index_path = sp_root / "index.json"
    index_path.write_text(json.dumps(index_obj, indent=2) + "\n", encoding="utf-8")
    run("shaderpack-pack", [mgst, "pack", "--index", index_path, "--artifacts", art_dir, "--out-dir", pack_dir, "--reuse"])
    run("shaderpack-verify", [mgst, "verify", "--pack", pack_dir])
    manifest_file = pack_dir / "manifest.json"
    receipt = {
        "catalog_sha256": sha(catalog),
        "profile_id": profile_id,
        "profile_version": profile_version,
        "pack_manifest_path": str(manifest_file.relative_to(OUT)).replace("\\", "/"),
        "pack_manifest_sha256": sha(manifest_file),
        "artifact_count": len(items),
        "device_qualified": False,
    }
    (OUT / "shaderpack-receipt.json").write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")
    return receipt

abis = ("arm64-v8a", "armeabi-v7a") if ARGS.abi == "all" else (ARGS.abi,)
build_infos = {}
prebuilt_dir = ARGS.ndk / "toolchains/llvm/prebuilt" / llvm_prebuilt_tag(ARGS.ndk)
exe_ext = ".exe" if platform.system().lower() == "windows" else ""
strip = prebuilt_dir / ("bin/llvm-strip" + exe_ext)
readelf = prebuilt_dir / ("bin/llvm-readelf" + exe_ext)
for abi in abis:
    build = BUILD_ROOT / ("android-composition-" + abi)
    argv = [ARGS.cmake, "-S", ROOT / "distribution/android", "-B", build, "-G", "Ninja",
        "-DCMAKE_MAKE_PROGRAM=" + str(ARGS.ninja),
        "-DCMAKE_TOOLCHAIN_FILE=" + str(ARGS.ndk / "build/cmake/android.toolchain.cmake"),
        "-DANDROID_ABI=" + abi, "-DANDROID_PLATFORM=android-27", "-DANDROID_STL=c++_static",
        "-DCMAKE_BUILD_TYPE=Release", "-DMGM_ANDROID_COMPOSITION=ON", "-DMGC_WITH_NCNN=ON",
        "-DMGM_ANDROID_STATIC_OPENMP=" + ARGS.openmp.upper(),
        "-DMGM_ANDROID_SHARED_PLAN=" + ARGS.shared_plan.upper(),
        "-DMGM_ANDROID_NCNN_LAYER_PROFILE=" + ARGS.ncnn_layer_profile,
        "-DMGM_ANDROID_PACKED_RELOCATIONS=" + ARGS.packed_relocations.upper(),
        "-DMGR_ENABLE_JOB_OBSERVATION=" + ARGS.job_observation.upper(),
        "-DMGC_VULKAN=ON",
        "-DMGC_NCNN_SOURCE=" + str(PACK / "dependencies/ncnn-meguviz"),
        "-DMGC_GLSLANG_SOURCE=" + str(PACK / "dependencies/glslang")]
    run(abi + "-configure", argv)
    if ARGS.objects_only:
        targets = ["media/CMakeFiles/meguviz_media_android.dir/src/android/ahb_bridge.cpp.o",
            "CMakeFiles/meguviz_media_rife_ncnn.dir/frame_jni.cpp.o",
            "CMakeFiles/meguviz_media_rife_ncnn.dir/android_jni.cpp.o"]
        run(abi + "-objects", [ARGS.cmake, "--build", build, "--target", *targets, "-j", "3"])
        continue
    # Build every exported/installable archive, including glslang's real
    # compatibility archives. DSO-only builds leave a broken development SDK.
    run(abi + "-build", [ARGS.cmake, "--build", build, "-j", "4"])
    payload = OUT / "native-payload" / abi / "libmeguviz_media_rife_ncnn.so"
    payload.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(build / "libmeguviz_media_rife_ncnn.so", payload)
    run(abi + "-canonical-strip", [strip, "--strip-unneeded", payload])
    elf = run(abi + "-elf", [readelf, "-lWd", payload])
    build_info = json.loads((build / "compute/build-info.json").read_text())
    rife_info = json.loads((build / "rife/build-info.json").read_text())
    composition = json.loads((build / "composition-options.json").read_text())
    effective_layer_profile = ARGS.ncnn_layer_profile
    if effective_layer_profile == "rife46-arm64":
        effective_layer_profile = "rife46" if abi == "arm64-v8a" else "full"
    elif effective_layer_profile == "rife422lite-arm64":
        effective_layer_profile = "rife422lite" if abi == "arm64-v8a" else "full"
    if composition != {"ncnn_layer_profile": ARGS.ncnn_layer_profile,
                       "ncnn_effective_layer_profile": effective_layer_profile,
                       "android_packed_relocations": ARGS.packed_relocations.upper()}:
        raise RuntimeError("Actual ncnn layer or relocation profile differs from the requested composition")
    if effective_layer_profile == "rife46":
        expected_manifest = sha(PACK / "MeguvizRIFE/models/catalog/rife46.ncnn-layers.json")
    elif effective_layer_profile == "rife422lite":
        expected_manifest = sha(PACK / "MeguvizRIFE/models/catalog/rife422lite.ncnn-layers.json")
    else:
        expected_manifest = "none"
    if build_info["ncnn_layer_manifest_sha256"] != expected_manifest:
        raise RuntimeError("Compute layer manifest does not match the effective ncnn layer profile")
    has_aps2 = b"(ANDROID_REL)" in elf or b"(ANDROID_RELA)" in elf
    if has_aps2 != (ARGS.packed_relocations == "on"):
        raise RuntimeError("Canonical payload has an unexpected Android relocation format")
    if (hashlib.sha256(build_info["build_options"].encode("utf-8")).hexdigest()
            != build_info["build_options_sha256"]
            or build_info["build_options_sha256"] != build_info["private_sdk_fingerprint"]):
        raise RuntimeError("Compute build options do not match the private SDK fingerprint")
    if build_info.get("android_static_openmp") != ARGS.openmp.upper():
        raise RuntimeError("Actual OpenMP profile differs from the requested composition")
    if rife_info.get("job_observation") != ARGS.job_observation.upper():
        raise RuntimeError("Actual RIFE observation profile differs from the requested composition")
    if rife_info.get("shared_plan") != ARGS.shared_plan.upper():
        raise RuntimeError("Actual RIFE shared plan profile differs from the requested composition")
    build_infos[abi] = build_info
    receipt = dict(abi=abi, path=str(payload.relative_to(OUT)).replace("\\", "/"),
        sha256=sha(payload), size_bytes=payload.stat().st_size,
        **composition,
        build_options_sha256=build_info["build_options_sha256"],
        ncnn_layer_manifest_sha256=build_info["ncnn_layer_manifest_sha256"],
        ncnn_layer_state_sha256=build_info["ncnn_layer_state_sha256"],
        ncnn_layer_registry_sha256=build_info["ncnn_layer_registry_sha256"],
        ncnn_shader_registry_sha256=build_info["ncnn_shader_registry_sha256"],
        private_sdk_fingerprint=build_info["private_sdk_fingerprint"],
        rife_build_fingerprint=rife_info["build_fingerprint"], job_observation=rife_info["job_observation"],
        shared_plan=rife_info["shared_plan"],
        android_static_openmp=build_info["android_static_openmp"],
        android_openmp_runtime_sha256=build_info["android_openmp_runtime_sha256"],
        strip_tool_sha256=sha(strip), strip_options=["--strip-unneeded"],
        profile="AHB_FUNCTION_CANDIDATE" if abi == "arm64-v8a" else "LEGACY_CPU_PIXELS_VULKAN_NN",
        device_qualified=False)
    (OUT / (abi + "-receipt.json")).write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")

shaderpack_capture = None
if not ARGS.objects_only and ARGS.shader_capture_catalog:
    shaderpack_capture = compile_shader_capture_catalog(ARGS.shader_capture_catalog)

if not ARGS.objects_only and ARGS.jvm_api:
    if ARGS.abi != "all":
        raise ValueError("Finalization requires both ABI builds from the same invocation")
    with zipfile.ZipFile(ARGS.jvm_api) as archive:
        if any(n.startswith("jni/") or n.endswith(".so") for n in archive.namelist()):
            raise ValueError("JVM API AAR must not own native binaries")
    api = OUT / "meguviz-media-api-release.aar"
    shutil.copyfile(ARGS.jvm_api, api)
    sources = {name: source_identity(name) for name in ("MeguvizCompute", "MeguvizMedia", "MeguvizRIFE", "MeguvizShaderTools")}
    shader_files = sorted((PACK / "MeguvizRIFE/src/backends/ncnn/legacy").rglob("*.comp"))
    shader_files += sorted((PACK / "MeguvizCompute/schemas/shaderpack").rglob("*"))
    shader_inputs = [{"path": str(p.relative_to(PACK)).replace("\\", "/"), "sha256": sha(p)} for p in shader_files if p.is_file()]
    fingerprint = hashlib.sha256(json.dumps(shader_inputs, sort_keys=True, separators=(",", ":")).encode()).hexdigest()
    notice = None
    if ARGS.openmp == "on":
        notice_source = prebuilt_dir / "NOTICE"
        hashes = {info["android_openmp_notice_sha256"] for info in build_infos.values()}
        if len(hashes) != 1 or sha(notice_source) not in hashes:
            raise RuntimeError("The packaged LLVM notice does not match both ABI builds")
        notice_file = OUT / "notices/llvm-openmp-NOTICE.txt"
        notice_file.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(notice_source, notice_file)
        notice = dict(path=str(notice_file.relative_to(OUT)).replace("\\", "/"), sha256=sha(notice_file), size_bytes=notice_file.stat().st_size)
    lock_doc = dict(schema_version=1, sources=sources, shader_inputs=shader_inputs,
        shaderpack_fingerprint=fingerprint, runtime_compiler_retained=True,
        toolchain=dict(ndk=str(ARGS.ndk), cmake=str(ARGS.cmake), stl="c++_static", api=27,
                       ncnn_layer_profile=ARGS.ncnn_layer_profile,
                       android_packed_relocations=ARGS.packed_relocations.upper(),
                       android_static_openmp=ARGS.openmp.upper(),
                       job_observation=ARGS.job_observation.upper(),
                       shared_plan=ARGS.shared_plan.upper(),
                       openmp_runtime_sha256={abi: info["android_openmp_runtime_sha256"] for abi, info in build_infos.items()},
                       openmp_notice=notice),
        qualification="FUNCTION_CANDIDATE_DEVICE_GATES_OPEN")
    if shaderpack_capture is not None:
        lock_doc["shader_capture_pack"] = shaderpack_capture
    lock = OUT / "composition-lock.json"
    lock.write_text(json.dumps(lock_doc, indent=2) + "\n", encoding="utf-8")
    entries = [json.loads((OUT / (abi + "-receipt.json")).read_text()) for abi in abis]
    manifest = dict(schema_version=1, release_profile="bil-rife-ncnn-android", finalized=True,
        composition_lock=dict(path=lock.name, sha256=sha(lock)), shaderpack_fingerprint=fingerprint,
        runtime_compiler_retained=True, jvm_api=dict(path=api.name, sha256=sha(api), size_bytes=api.stat().st_size),
        abis=entries, candidate_only=True, release_qualified=False, device_qualified=False, gpu_qualified=False,
        packaging_modes_exclusive=["jni-AAR", "native-payload+JVM-API"], native_owner="Media",
        notices=[notice] if notice else [])
    if shaderpack_capture is not None:
        manifest["shader_capture_pack"] = shaderpack_capture
    (OUT / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
