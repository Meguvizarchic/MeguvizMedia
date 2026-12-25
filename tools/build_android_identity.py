# Copyright (c) 2026 jichuo1
# SPDX-License-Identifier: LicenseRef-AGPLNC-3.0-Strict
#
# Licensed under the AGPL-3.0 + NO CLAUDE Strict License (AGPLNC-3.0-Strict).
# Access, use, training, evaluation, or feeding of this work by or into
# Anthropic, PBC or any Claude model/service is strictly prohibited under
# Part I of LICENSE. Part I controls absolutely over Part II.

"""Build the current pure-core identity JNI profile, including timing facades.
Historic M1 receipts are not overwritten. No RIFE/ncnn production dependency.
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

ROOT=Path(__file__).resolve().parents[1]
def _ver_key(name):
    return tuple(int(part) if part.isdigit() else 0 for part in name.replace("-",".").split("."))
def detect_sdk():
    for var in ("ANDROID_HOME","ANDROID_SDK_ROOT"):
        if os.environ.get(var) and Path(os.environ[var]).is_dir():return Path(os.environ[var])
    cands=[Path("/opt/android-sdk"),Path("/usr/local/lib/android/sdk"),Path.home()/"Android/Sdk",Path.home()/"Library/Android/sdk"]
    if os.environ.get("LOCALAPPDATA"):cands.append(Path(os.environ["LOCALAPPDATA"])/"Android/Sdk")
    for cand in cands:
        if cand.is_dir():return cand
    return Path("/opt/android-sdk")
def detect_ndk(sdk,allow_env=True):
    if allow_env:
        for var in ("MEGUVIZ_NDK_ROOT","ANDROID_NDK_HOME","ANDROID_NDK_ROOT"):
            if os.environ.get(var) and Path(os.environ[var]).is_dir():return Path(os.environ[var])
    pinned=sdk/"ndk/30.0.16248370"
    if pinned.is_dir():return pinned
    ndks=sorted((p for p in (sdk/"ndk").glob("*") if p.is_dir()),key=lambda p:_ver_key(p.name)) if (sdk/"ndk").is_dir() else []
    return ndks[-1] if ndks else pinned
def detect_tool(sdk,name):
    exe=name+(".exe" if platform.system().lower()=="windows" else "")
    pinned=sdk/"cmake/4.1.2/bin"/exe
    if pinned.is_file():return pinned
    found=shutil.which(name)
    return Path(found) if found else pinned
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("--sdk",type=Path)
parser.add_argument("--ndk",type=Path)
parser.add_argument("--cmake",type=Path)
parser.add_argument("--ninja",type=Path)
parser.add_argument("--out-dir",type=Path,default=ROOT/"artifacts/M6/identity-sdk")
args=parser.parse_args()
SDK=(args.sdk or detect_sdk()).resolve();NDK=(args.ndk or detect_ndk(SDK,allow_env=(args.sdk is None))).resolve()
CMAKE=args.cmake or detect_tool(SDK,"cmake");NINJA=args.ninja or detect_tool(SDK,"ninja")
OUT=args.out_dir.resolve();OUT.mkdir(parents=True,exist_ok=True)
def run(label,argv):
    argv=list(map(str,argv));stamp=datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S%fZ");key=label+"-"+stamp
    p=subprocess.run(argv,cwd=ROOT,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
    (OUT/(key+".stdout.txt")).write_bytes(p.stdout);(OUT/(key+".stderr.txt")).write_bytes(p.stderr)
    with (OUT/"commands.jsonl").open("a",encoding="utf-8") as stream:stream.write(json.dumps(dict(cwd=str(ROOT),argv=argv,exit_code=p.returncode,started_utc=stamp,stdout=key+".stdout.txt",stderr=key+".stderr.txt",device_executed=False))+"\n")
    print(label,p.returncode,flush=True)
    if p.returncode:raise RuntimeError(label+" failed; raw output retained")
files=[]
for abi in ("arm64-v8a","armeabi-v7a"):
    build=ROOT/"build"/("identity-sdk-"+abi);prefix=OUT/("android-"+abi)/"install";jni=ROOT/"build"/("identity-jni-"+abi)
    common=["-G","Ninja","-DCMAKE_MAKE_PROGRAM="+str(NINJA),"-DCMAKE_TOOLCHAIN_FILE="+str(NDK/"build/cmake/android.toolchain.cmake"),"-DANDROID_ABI="+abi,"-DANDROID_PLATFORM=android-27","-DANDROID_STL=c++_static","-DCMAKE_BUILD_TYPE=Release"]
    run(abi+"-core-configure",[CMAKE,"-S",ROOT,"-B",build,*common,"-DMGM_BUILD_TESTS=OFF","-DMGM_WITH_RIFE=OFF","-DMGC_WITH_NCNN=OFF","-DMGC_VULKAN=OFF","-DMGM_COMPUTE_SOURCE="+str(ROOT.parent/"MeguvizCompute")])
    run(abi+"-core-build",[CMAKE,"--build",build,"-j","2"])
    run(abi+"-core-install",[CMAKE,"--install",build,"--prefix",prefix])
    run(abi+"-jni-configure",[CMAKE,"-S",ROOT/"distribution/android","-B",jni,*common,"-DMGM_ANDROID_COMPOSITION=OFF","-DMGM_IDENTITY_SDK_PREFIX="+str(prefix)])
    run(abi+"-jni-build",[CMAKE,"--build",jni,"-j","2"])
    library=jni/"libmeguviz_media_identity.so"
    files.append(dict(abi=abi,path=str(library.relative_to(ROOT)).replace("\\","/"),size_bytes=library.stat().st_size,sha256=hashlib.sha256(library.read_bytes()).hexdigest()))
(OUT/"manifest.json").write_text(json.dumps(dict(schema_version=1,scope="PURE_CORE_IDENTITY_AND_TIMING_FACADES_BUILD_ONLY",device_executed=False,rife=False,ncnn=False,abis=files),indent=2)+"\n",encoding="utf-8")
