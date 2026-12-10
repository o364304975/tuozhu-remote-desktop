"""Build the snapshot client's Mbed TLS 3 dependency alongside Arduino's TLS 4."""
import os
import re
import subprocess
from pathlib import Path

Import("env")  # SCons

project = Path(env.subst("$PROJECT_DIR"))
source = Path(env.subst("$PROJECT_LIBDEPS_DIR/$PIOENV/P4CameraMbedTLS"))
build = Path(env.subst("$BUILD_DIR")) / "camera_crypto"
port_config = project / "lib/BambuTUTK/port/p4_crypto_config.h"
build_script = project / "tools/p4_camera_crypto.py"
platform = env.PioPlatform()
tools = Path(platform.get_package_dir("toolchain-riscv32-esp")) / "bin"
variant = env.BoardConfig().get("build.chip_variant")
sdk = Path(platform.get_package_dir("framework-arduinoespressif32-libs")) / variant


def tool(name):
    suffix = ".exe" if os.name == "nt" else ""
    return str(tools / ("riscv32-esp-elf-" + name + suffix))


def build_crypto():
    build.mkdir(parents=True, exist_ok=True)
    flags = [opt for opt in (sdk / "flags/c_flags").read_text().split()
             if opt.startswith(("-mabi=", "-march="))]
    flags.extend(["-ffunction-sections", "-fdata-sections", f'-I"{port_config.parent.as_posix()}"',
                  r'-DMBEDTLS_USER_CONFIG_FILE=\"p4_crypto_config.h\"'])
    subprocess.run([
        "cmake", "-S", source, "-B", build, "-G", "Ninja",
        "-DCMAKE_SYSTEM_NAME=Generic", "-DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY",
        "-DCMAKE_BUILD_TYPE=MinSizeRel", "-DCMAKE_C_COMPILER=" + tool("gcc"),
        "-DCMAKE_C_FLAGS=" + " ".join(flags), "-DENABLE_TESTING=OFF", "-DENABLE_PROGRAMS=OFF",
        "-DGEN_FILES=OFF", "-DMBEDTLS_FATAL_WARNINGS=OFF",
    ], check=True)
    subprocess.run(["cmake", "--build", build, "--target", "mbedx509", "--parallel",
                    str(min(os.cpu_count() or 1, 10))], check=True)
    archives = [build / name for name in (
        "library/libmbedx509.a", "library/libmbedcrypto.a",
        "3rdparty/everest/libeverest.a", "3rdparty/p256-m/libp256m.a",
    )]
    private = build / "private"
    private.mkdir(exist_ok=True)
    libraries = [private / path.name for path in archives]
    aliases = private / "p4_crypto_symbols.h"
    # Keep every definition and cross-archive reference private, including the
    # embedded entropy and clock hooks. libc and ESP-IDF references stay shared.
    script_mtime = build_script.stat().st_mtime_ns
    if not aliases.exists() or any(
        not dst.exists() or dst.stat().st_mtime_ns < max(src.stat().st_mtime_ns, script_mtime)
        for src, dst in zip(archives, libraries)
    ):
        output = subprocess.check_output([tool("nm"), "-g", "--defined-only", *archives], text=True)
        symbols = {fields[2] for line in output.splitlines() if len(fields := line.split()) == 3}
        symbols.update(["mbedtls_hardware_poll", "mbedtls_ms_time"])
        names = sorted(symbols)
        rename_file = private / "symbols.txt"
        rename_file.write_text("".join(f"{s} p4cam3_{s}\n" for s in names))
        for src, dst in zip(archives, libraries):
            subprocess.run([tool("objcopy"), "--redefine-syms=" + str(rename_file), src, dst], check=True)
        header = ["#undef MBEDTLS_CONFIG_FILE", "#undef MBEDTLS_MAJOR_VERSION",
                  "#undef TF_PSA_CRYPTO_USER_CONFIG_FILE"]
        header.extend(f"#define {s} p4cam3_{s}" for s in names
                      if re.fullmatch(r"(?:mbedtls|psa)_\w+", s))
        aliases.write_text("\n".join(header) + "\n")
    return libraries, aliases


if not env.GetOption("clean"):
    libs, aliases = build_crypto()
    env.Append(LIBS=[env.File(str(lib)) for lib in libs])

    def compile_camera_crypto(build_env, node):
        local = build_env.Clone()
        local.Prepend(CPPPATH=[str(source / "include")])
        local.Prepend(CPPPATH=[str(port_config.parent)])
        local.Append(CCFLAGS=["-include", str(aliases)],
                     CPPDEFINES=[("MBEDTLS_USER_CONFIG_FILE", local.StringifyMacro(port_config.name))])
        return local.Object(node)

    for filename in ("IotcClient.cpp", "Snapshot.cpp", "p4_camera_proof.cpp", "P4CameraCryptoPlatform.cpp"):
        env.AddBuildMiddleware(compile_camera_crypto, "*/" + filename)
