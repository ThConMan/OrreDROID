#!/usr/bin/env python3
"""Build a locally signed OrreDROID APK from the Android native libraries."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
from zipfile import ZIP_DEFLATED, ZIP_STORED, ZipFile


ROOT = Path(__file__).resolve().parents[1]
# Mesa's Turnip driver as built by K11MCH1: https://github.com/K11MCH1/AdrenoToolsDrivers/releases/tag/v26.0.0-rc08
TURNIP = ("vulkan.ad07xx.so", "e634db0f929e2205e95511c769071817d0390180ec72c8e690bc76375e813715")


def run(tool, *args):
    subprocess.run([str(tool), *map(str, args)], check=True)


def executable(folder, filename):
    suffixes = (".exe", ".bat", "") if os.name == "nt" else ("",)
    for suffix in suffixes:
        path = folder / (filename + suffix)
        if path.is_file():
            return path
    raise SystemExit(f"{filename} was not found under {folder}")


def android_launcher_main(source):
    original = """  const heroVehiclesMade = supports('playAs') && !battle ? makeVehicles(rom, chosen.id) : null;
  const heroFields = supports('playAs') && !battle ? await makeFieldModels(rom, chosen.id) : null;"""
    replacement = """  const androidHero = chosen.id === 'xd' && !battle ? chosenStoryHero(chosen.id) || saveHero() : null;
  const prepareHero = supports('playAs') && !battle &&
    (chosen.id !== 'xd' || (androidHero && androidHero !== 'michael'));
  const heroVehiclesMade = prepareHero ? makeVehicles(rom, chosen.id) : null;
  const heroFields = prepareHero ? await makeFieldModels(rom, chosen.id) : null;"""
    if source.count(original) != 1:
        raise SystemExit("The launcher version does not match the Android hero preparation hook")
    return source.replace(original, replacement)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, required=True)
    parser.add_argument("--sdl", type=Path, required=True)
    parser.add_argument("--native", type=Path, required=True, help="Android CMake output folder")
    parser.add_argument("--strip", type=Path, help="NDK llvm-strip, used on copies before packaging")
    parser.add_argument("--node", type=Path, required=True, help="Node Mobile's Android arm64 libnode.so")
    parser.add_argument("--libcxx", type=Path, required=True, help="NDK arm64 libc++_shared.so")
    parser.add_argument("--launcher-assets", type=Path, required=True, help="Output of tools/ios_launcher.py")
    parser.add_argument("--turnip", type=Path, help="Turnip_v26.0.0_R8.zip, the graphics driver offered on Adreno devices")
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    build_tools = args.sdk / "build-tools" / "35.0.0"
    android_jar = args.sdk / "platforms" / "android-35" / "android.jar"
    java_home = Path(os.environ["JAVA_HOME"]) / "bin" if "JAVA_HOME" in os.environ else None
    def java(name):
        if java_home:
            return executable(java_home, name)
        path = shutil.which(name)
        if not path:
            raise SystemExit(f"{name} requires a JDK on PATH or JAVA_HOME")
        return path

    work = ROOT / "build/android-package"
    classes = work / "classes"
    if classes.is_dir():
        shutil.rmtree(classes)
    classes.mkdir(parents=True)

    sdl_java = args.sdl / "android-project/app/src/main/java/org/libsdl/app"
    sources = sorted((ROOT / "android/java").rglob("*.java")) + sorted(sdl_java.glob("*.java"))
    if not (sdl_java / "SDLActivity.java").is_file():
        raise SystemExit(f"SDL2 Java sources were not found at {sdl_java}")
    run(java("javac"), "--release", "8", "-encoding", "UTF-8", "-cp", android_jar, "-d", classes, *sources)
    bytecode = work / "classes.jar"
    with ZipFile(bytecode, "w") as jar:
        for compiled in sorted(classes.rglob("*.class")):
            jar.write(compiled, compiled.relative_to(classes).as_posix())
    run(executable(build_tools, "d8"), "--lib", android_jar, "--min-api", 33, "--output", work, bytecode)

    unsigned = work / "unsigned.apk"
    icon = work / "res/drawable-nodpi/ic_launcher.png"
    icon.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(ROOT / "ios/icons/AppIcon60x60@3x.png", icon)
    shutil.copytree(ROOT / "android/res", work / "res", dirs_exist_ok=True)
    resources = work / "resources.zip"
    aapt = executable(build_tools, "aapt2")
    run(aapt, "compile", "--dir", work / "res", "-o", resources)
    run(aapt, "link", "-I", android_jar, "--manifest", ROOT / "android/AndroidManifest.xml",
        "--version-code", 36, "--version-name", "0.5.18", "-o", unsigned, "--auto-add-overlay", "-R", resources)
    launcher = work / "orre-launcher.zip"
    games = json.loads((args.launcher_assets / "games/games.json").read_text(encoding="utf-8"))
    for name, game in games["games"].items():
        game["binary"] = f"liborre_{name}.so"
    with ZipFile(launcher, "w", compression=ZIP_DEFLATED) as assets:
        assets.writestr("games/games.json", json.dumps(games))
        for folder in ("launcher", "games"):
            for file in sorted((args.launcher_assets / folder).rglob("*")):
                if not file.is_file():
                    continue
                name = file.relative_to(args.launcher_assets).as_posix()
                if name == "launcher/src/main.js":
                    assets.writestr(name, android_launcher_main(file.read_text(encoding="utf-8")))
                elif name != "games/games.json":
                    assets.write(file, name)
        for file in sorted((ROOT / "ios/launcher").glob("*")):
            if file.is_file() and file.name != "package-lock.json":
                dest = f"phone/{file.name}"
                assets.writestr(dest, file.read_text(encoding="utf-8").replace("OrreiOS", "OrreDROID"))
        assets.write(ROOT / "whats-new.json", "phone/whats-new.json")
        assets.write(ROOT / "android/bootstrap.cjs", "phone/bootstrap.cjs")
        for dependency in ("jpeg-js", "ws"):
            module = args.launcher_assets / "phone/node_modules" / dependency
            if not (module / "package.json").is_file():
                raise SystemExit(f"Missing launcher dependency {module}")
            for file in sorted(module.rglob("*")):
                if file.is_file():
                    assets.write(file, file.relative_to(args.launcher_assets).as_posix())
    with ZipFile(unsigned, "a", compression=ZIP_STORED) as apk:
        apk.write(work / "classes.dex", "classes.dex")
        apk.write(launcher, "assets/orre-launcher.zip")
        apk.write(args.node, "lib/arm64-v8a/libnode.so", compress_type=ZIP_DEFLATED)
        apk.write(args.libcxx, "lib/arm64-v8a/libc++_shared.so", compress_type=ZIP_DEFLATED)
        for name in ("libSDL2.so", "liborre_colosseum.so", "liborre_xd.so", "liborre_launcher.so",
                     "liborre_driver.so", "libhook_impl.so", "libmain_hook.so"):
            library = args.native / "jni" / name
            if args.strip:
                run(args.strip, "--strip-debug", "-o", work / name, library)
                library = work / name
            apk.write(library, f"lib/arm64-v8a/{name}")
        if args.turnip:
            if hashlib.sha256(args.turnip.read_bytes()).hexdigest() != TURNIP[1]:
                raise SystemExit(f"{args.turnip} is not the Turnip build this was made for")
            with ZipFile(args.turnip) as driver:
                apk.writestr("lib/arm64-v8a/libvulkan_turnip.so", driver.read(TURNIP[0]), compress_type=ZIP_DEFLATED)
        for notice in sorted((ROOT / "android/licenses").glob("*.txt")):
            apk.write(notice, f"assets/licenses/{notice.name}")

    aligned = work / "aligned.apk"
    zipalign = executable(build_tools, "zipalign")
    run(zipalign, "-f", "-P", 16, 4, unsigned, aligned)
    key = work / "orredroid-development.p12"
    kept = Path.home() / ".orre-signing-keys" / key.name   # phones refuse an update signed with any other key
    if not key.is_file() and kept.is_file():
        shutil.copyfile(kept, key)
    if not key.is_file():
        run(java("keytool"), "-genkeypair", "-storetype", "PKCS12", "-keystore", key,
            "-storepass", "android", "-alias", "orredroid-development", "-dname", "CN=OrreDROID Development",
            "-keyalg", "RSA", "-keysize", 2048, "-validity", 10000)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    signer = executable(build_tools, "apksigner")
    run(signer, "sign", "--ks", key, "--ks-pass", "pass:android", "--v4-signing-enabled", "false",
        "--out", args.out, aligned)
    run(signer, "verify", "--verbose", args.out)
    run(zipalign, "-c", "-P", 16, 4, args.out)


if __name__ == "__main__":
    main()
