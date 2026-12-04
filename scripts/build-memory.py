#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 GXDE OS Team
# SPDX-License-Identifier: GPL-3.0-or-later
"""Package the original Java memory program, never an alternative backend."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import shlex
import struct
import subprocess
import tarfile
import tempfile
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT / "bin/memory_management"
GRAAL_VERSION = "25.6.5.1"
GRAAL_SHA256 = {
    "x86_64": "d792848db26f1602f0a5cf2cd9279d9a652d32ab450d891ce616c9ca67e359d0",
    "aarch64": "d8e6edf0009bb5d70c6a670eb030d36aa804795427306434c0f7f63c01435307",
}
JNI_SHA256 = "37dc8dea6764b55d7614b298d40fcf75aa188f32920767fc004f3b28d644ccd8"
SQLITE_SHA256 = "9ad6d16cbc1df7cd55c8b55127c82a9bca5e9f287818de6dc87e04e73599d754"


def normalize_arch(arch):
    return {"amd64": "x86_64", "x64": "x86_64", "arm64": "aarch64", "loong64": "loongarch64",
            "i686": "x86", "i586": "x86", "i386": "x86"}.get(arch, arch)


def run(args, **kwargs):
    print("+", " ".join(map(str, args)), flush=True)
    return subprocess.run(list(map(str, args)), check=True, **kwargs)


def gradle_environment(home, arch):
    env = dict(os.environ, JAVA_HOME=str(home))
    compiler = env.get("GXDE_MEMORY_PROTOC")
    if arch in ("loongarch64", "riscv64") and not compiler:
        compiler = shutil.which("protoc")
        if not compiler:
            raise RuntimeError(f"{arch} builds require protobuf-compiler (system protoc)")
    if compiler:
        compiler = shutil.which(compiler)
        if not compiler:
            raise RuntimeError("GXDE_MEMORY_PROTOC must name an executable protoc")
        compiler = str(Path(compiler).resolve())
        reported = subprocess.check_output([compiler, "--version"], env=env, text=True).strip()
        # The Java runtime stays pinned at 4.29.3. Debian 13's 3.21.12 generator
        # is compatible; newer gencode than the runtime is never supported.
        try:
            name, version = reported.split()
            numbers = tuple(int(part) for part in version.split('.'))
            numbers += (0,) * max(0, 3 - len(numbers))
        except ValueError:
            raise RuntimeError(f"Unrecognized protoc version: {reported}") from None
        if name != "libprotoc" or not (3, 21, 12) <= numbers <= (29, 3, 0):
            raise RuntimeError(f"Need protoc 3.21.12 through 29.3 for protobuf-java 4.29.3; got {reported}")
        env["GXDE_MEMORY_PROTOC"] = compiler
        print(f"Using system protoc: {compiler} ({reported})", flush=True)
    return env


def prepare_chroot_mount():
    """Register directory-based CI chroots for Java's Files.getFileStore."""
    if not os.sys.platform.startswith("linux"):
        return
    mounts = Path("/proc/self/mounts")
    if not mounts.is_file():
        raise RuntimeError("Java memory builds require procfs mounted at /proc")

    def has_root_mount():
        return any(len(fields := line.split()) > 1 and fields[1] == "/"
                   for line in mounts.read_text().splitlines())

    if has_root_mount():
        return
    if os.geteuid() != 0 or not shutil.which("mount"):
        raise RuntimeError(
            "Java cannot identify this directory-based chroot's root filesystem. "
            "Bind-mount the chroot root before building, or run its setup as root "
            "with the mount utility available.")
    # / here is the chroot directory, not the host root. Recursive binding keeps
    # its existing /proc, /dev, source and cache submounts visible. Ordinary Linux
    # builds already have a root mount and never require mount privileges.
    print("Registering chroot root mount for Java FileStore", flush=True)
    run(["mount", "--rbind", "/", "/"])
    if not has_root_mount():
        raise RuntimeError("Chroot root mount is still missing after recursive bind")


def digest_file(path):
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(chunk)
    return digest.hexdigest()


def validate_elf(path, arch):
    expected = {"x86_64": (2, 62), "aarch64": (2, 183), "x86": (1, 3),
                "riscv64": (2, 243), "loongarch64": (2, 258)}
    with path.open('rb') as stream:
        header = stream.read(20)
    if len(header) != 20 or header[:4] != b'\x7fELF' or arch not in expected:
        raise RuntimeError(f"Cannot verify ELF architecture {arch}: {path}")
    endian = '<' if header[5] == 1 else '>'
    actual = header[4], struct.unpack(endian + 'H', header[18:20])[0]
    if actual != expected[arch]:
        raise RuntimeError(f"Wrong target architecture for {path}: expected {arch}, got ELF {actual}")


def download(url, path, digest):
    """Only use pinned, checksum-verified build inputs; never download at runtime."""
    if path.is_file() and digest_file(path) == digest:
        return path
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_suffix(path.suffix + ".part")
    try:
        with urllib.request.urlopen(url, timeout=60) as response, temporary.open("wb") as output:
            shutil.copyfileobj(response, output)
        if digest_file(temporary) != digest:
            raise RuntimeError("Checksum mismatch: " + url)
        temporary.replace(path)
    finally:
        temporary.unlink(missing_ok=True)
    return path


def unpack_tar(archive, destination):
    destination.mkdir(parents=True, exist_ok=True)
    with tarfile.open(archive) as source:
        source.extractall(destination, filter="data")


def graal_home(arch, cache):
    configured = os.environ.get("GRAALVM_HOME")
    if configured:
        home = Path(configured).resolve()
        if not (home / "bin/native-image").is_file():
            raise RuntimeError("GRAALVM_HOME does not contain native-image")
        return home
    name = "x64" if arch == "x86_64" else "aarch64"
    archive = download(
        f"https://github.com/graalvm/graalvm-ce-builds/releases/download/graal-{GRAAL_VERSION}/"
        f"graalvm-community-jdk-25i6-25.0.5.1_linux-{name}_bin.tar.gz",
        cache / f"graalvm-{arch}.tar.gz", GRAAL_SHA256[arch])
    destination = cache / f"graalvm-{arch}"
    if not list(destination.glob("*/bin/native-image")):
        unpack_tar(archive, destination)
    return next(destination.glob("*/bin/native-image")).parents[1]


def java21_home():
    """Use a patched target-architecture JDK 21, including the i386 port."""
    candidates = []
    for key in ("GXDE_MEMORY_JAVA_HOME", "JAVA_HOME"):
        if os.environ.get(key):
            candidates.append(Path(os.environ[key]))
    if shutil.which("java"):
        candidates.append(Path(shutil.which("java")).resolve().parents[1])
    candidates += sorted(Path("/usr/lib/jvm").glob("*21*"))
    for home in candidates:
        java = home / "bin/java"
        if java.is_file() and (home / "bin/jlink").is_file():
            version = subprocess.run([str(java), "-version"], capture_output=True, text=True)
            if version.returncode == 0 and 'version "21.' in version.stderr:
                return home.resolve()
    raise RuntimeError("Install a patched OpenJDK 21 JDK or set GXDE_MEMORY_JAVA_HOME")


def build_jni(home, sqlite_jar, output, cache, cc, cc_flags):
    """Build upstream SQLite JDBC's own JNI library for CPUs missing from its JAR."""
    jdbc = download("https://github.com/xerial/sqlite-jdbc/archive/refs/tags/3.50.3.0.tar.gz",
                    cache / "sqlite-jdbc-3.50.3.0.tar.gz", JNI_SHA256)
    sqlite = download("https://www.sqlite.org/2025/sqlite-amalgamation-3500300.zip",
                      cache / "sqlite-amalgamation-3500300.zip", SQLITE_SHA256)
    source_root = cache / "jni-source"
    if not (source_root / "sqlite-jdbc-3.50.3.0/Makefile").exists():
        unpack_tar(jdbc, source_root)
    source = source_root / "sqlite-jdbc-3.50.3.0"
    headers = source / "target/common-lib"
    headers.mkdir(parents=True, exist_ok=True)
    run([home / "bin/javac", "--release", "21", "-cp", sqlite_jar,
         "-h", headers, "-d", headers, source / "src/main/java/org/sqlite/core/NativeDB.java"])
    shutil.copy2(headers / "org_sqlite_core_NativeDB.h", headers / "NativeDB.h")
    # Upstream's legacy Makefile probes OSInfo at parse time. Supplying the
    # already-built class and classpath avoids extra unpinned downloads.
    with zipfile.ZipFile(sqlite_jar) as jar:
        probe = source / "lib/org/sqlite/util/OSInfo.class"
        probe.parent.mkdir(parents=True, exist_ok=True)
        probe.write_bytes(jar.read("org/sqlite/util/OSInfo.class"))
    archive = source / "target/sqlite-3.50.3-amal.zip"
    shutil.copy2(sqlite, archive)
    # Supply the upstream extension's missing forward declaration for modern
    # compilers. Neither the driver's Java sources nor SQLite sources are edited.
    prototype = headers / "extensions-prototype.h"
    prototype.write_text("struct sqlite3;\nint RegisterExtensionFunctions(struct sqlite3 *);\n")
    flags = ["-std=gnu11", "-Os", "-fPIC", "-fvisibility=hidden", *shlex.split(cc_flags),
             "-I" + str(home / "include"), "-I" + str(home / "include/linux"),
             "-Itarget/sqlite-3.50.3-Linux-gxde-target", "-Itarget/sqlite-amalgamation-3500300"]
    os.utime(headers / "NativeDB.h", None)
    # Make does not track compiler-flag changes. Rebuild the native objects
    # instead of reusing another compiler/ABI's cached files.
    shutil.rmtree(source / "target/sqlite-3.50.3-Linux-gxde-target", ignore_errors=True)
    env = dict(os.environ, JAVA_HOME=str(home))
    run(["make", "native", "OS_NAME=Linux", "OS_ARCH=gxde-target", f"CC={cc}",
         f"CCFLAGS={shlex.join(flags)}", f"SQLITE_FLAGS=-include {shlex.quote(str(prototype))}",
         f"JAVA_CLASSPATH={sqlite_jar}"], cwd=source, env=env)
    library = source / "target/sqlite-3.50.3-Linux-gxde-target/libsqlitejdbc.so"
    output.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(library, output)
    return jdbc, sqlite


def package_runtime(home, stage, arch, cache, cc, cc_flags, force_jni):
    validate_elf(home / "bin/java", arch)
    env = gradle_environment(home, arch)
    # Resolve the upstream JARs and generate Java first. On CPUs missing from
    # SQLite JDBC's JAR, its JNI must exist before any real database test runs.
    run([PROJECT / "gradlew", "--no-daemon", "runtimeInput", "runtimeNotices"], cwd=PROJECT, env=env)
    inputs = PROJECT / "build/runtime/input"
    sqlite_jar = inputs / "sqlite-jdbc-3.50.3.0.jar"
    with zipfile.ZipFile(sqlite_jar) as jar:
        has_native = f"org/sqlite/native/Linux/{arch}/libsqlitejdbc.so" in jar.namelist()
    archives = ()
    if force_jni or not has_native:
        library = stage / "lib/jni/libsqlitejdbc.so"
        archives = build_jni(home, sqlite_jar, library, cache, cc, cc_flags)
        validate_elf(library, arch)
        env["GXDE_MEMORY_SQLITE_JNI"] = str(library.parent)
    run([PROJECT / "gradlew", "--no-daemon", "check"], cwd=PROJECT, env=env)
    run([home / "bin/jlink", "--add-modules", "java.base,java.compiler,java.sql,jdk.unsupported",
         "--strip-debug", "--no-header-files", "--no-man-pages", "--compress=2",
         "--output", stage / "lib/runtime"])
    shutil.copytree(inputs, stage / "lib/app")
    shutil.copytree(PROJECT / "build/runtime/notices", stage / "notices")
    run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", *shlex.split(cc_flags),
         PROJECT / "launcher/main.c", "-o", stage / "bin/gxde-ai-mem-mgr"])
    if archives:
        source_dir = stage / "notices/sources"
        source_dir.mkdir(parents=True, exist_ok=True)
        for archive in archives:
            shutil.copy2(archive, source_dir / archive.name)
        # Keep the JNI bridge's ISC notice as well as the upstream JAR notices.
        source = cache / "jni-source/sqlite-jdbc-3.50.3.0/src/main/java/org/sqlite/core/NativeDB.c"
        notice = source.read_text().split("*/", 1)[0] + "*/\n"
        (stage / "notices/sqlite-jni-ISC").write_text(notice)
        extension = cache / "jni-source/sqlite-jdbc-3.50.3.0/src/main/ext/extension-functions.c"
        (stage / "notices/sqlite-extension-functions-notice").write_text(
            extension.read_text().split("*/", 1)[0] + "*/\n")
    shutil.copytree(home / "legal", stage / "notices/openjdk-legal", symlinks=False)
    shutil.copy2(home / "release", stage / "notices/openjdk-release")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--arch", required=True)
    parser.add_argument("--mode", choices=("auto", "native", "runtime"), default="auto")
    parser.add_argument("--cc", default="cc")
    parser.add_argument("--cc-flags", default="")
    parser.add_argument("--force-jni", action="store_true", help="Verify upstream JNI rebuild on a supported host")
    args = parser.parse_args()
    arch = normalize_arch(args.arch)
    mode = ("native" if arch in GRAAL_SHA256 else "runtime") if args.mode == "auto" else args.mode
    if mode == "native" and arch not in GRAAL_SHA256:
        raise RuntimeError("No pinned Native Image toolchain for " + arch)
    prepare_chroot_mount()
    output = args.output.resolve()
    cache = output.parent / "memory-build-cache"
    cache.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".memory-package-", dir=output.parent) as temporary:
        stage = Path(temporary) / "image"
        (stage / "bin").mkdir(parents=True)
        if mode == "native":
            home = graal_home(arch, cache)
            env = gradle_environment(home, arch)
            env["GRAALVM_HOME"] = str(home)
            run([PROJECT / "gradlew", "--no-daemon", "check", "nativeCompile"], cwd=PROJECT, env=env)
            artifact = PROJECT / "build/native/nativeCompile"
            shutil.copy2(artifact / "gxde-ai-mem-mgr", stage / "bin/gxde-ai-mem-mgr")
            shutil.copytree(artifact / "notices", stage / "notices")
        else:
            package_runtime(java21_home(), stage, arch, cache, args.cc, args.cc_flags, args.force_jni)
        validate_elf(stage / "bin/gxde-ai-mem-mgr", arch)
        if (stage / "lib/runtime/bin/java").exists():
            validate_elf(stage / "lib/runtime/bin/java", arch)
        if (stage / "lib/jni/libsqlitejdbc.so").exists():
            validate_elf(stage / "lib/jni/libsqlitejdbc.so", arch)
        (stage / "notices/package.json").write_text(json.dumps({
            "implementation": "Java", "mode": mode, "architecture": arch,
        }, indent=2) + "\n")
        # Maven cache files can be owner-only. Root-installed package contents
        # must remain readable by ordinary desktop users, under any build umask.
        stage.chmod(0o755)
        for entry in stage.rglob('*'):
            if not entry.is_symlink():
                entry.chmod(0o755 if entry.is_dir() or entry.stat().st_mode & 0o111 else 0o644)
        # Test the complete image with no system Java before it may enter a package.
        run([os.sys.executable, ROOT / "tests/memory/native.py", stage / "bin/gxde-ai-mem-mgr"])
        run([os.sys.executable, ROOT / "tests/memory/package.py", stage])
        if output.exists():
            shutil.rmtree(output)
        shutil.move(stage, output)
    link = output.parent / "gxde-ai-mem-mgr"
    temporary_link = link.with_name(".gxde-ai-mem-mgr-link")
    temporary_link.unlink(missing_ok=True)
    temporary_link.symlink_to(os.path.relpath(output / "bin/gxde-ai-mem-mgr", link.parent))
    temporary_link.replace(link)
    (output.parent / "memory-package.stamp").write_text(mode + "\n")


if __name__ == "__main__":
    main()
