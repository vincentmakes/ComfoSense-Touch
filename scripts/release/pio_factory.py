# PlatformIO extra script: adds the target "factory" and nothing else.
#
#   pio run -e esp32s3 -t factory
#
# builds the firmware as usual, then calls scripts/release/make_factory.py
# with what PlatformIO's own upload command uses (UPLOADERFLAGS: chip, flash
# mode, frequency and size, the extra images and their offsets;
# ESP32_APP_OFFSET; UPLOADER = esptool.py of tool-esptoolpy; PYTHONEXE).
# The release files go to dist/ at the project root.
#
# A normal "pio run" or "pio run -t upload" is not changed by this script.

import os
import subprocess

Import("env")  # noqa: F821  (given by PlatformIO / SCons)


def _fail(message):
    print("factory: ERROR: " + message)
    return 1


def _upload_settings(env):
    """Read chip, flash settings and extra images from the upload command."""
    flags = [env.subst(str(f)) for f in env.get("UPLOADERFLAGS", [])]
    if "write_flash" not in flags:
        raise ValueError(
            "upload protocol is not esptool (no write_flash in UPLOADERFLAGS)")

    def value(name, items):
        if name not in items:
            raise ValueError("%s not in the upload command" % name)
        i = items.index(name)
        if i + 1 >= len(items):
            raise ValueError("%s has no value in the upload command" % name)
        return items[i + 1]

    head = flags[:flags.index("write_flash")]
    tail = flags[flags.index("write_flash") + 1:]
    settings = {
        "chip": value("--chip", head),
        "mode": value("--flash_mode", tail),
        "freq": value("--flash_freq", tail),
        "size": value("--flash_size", tail),
    }
    # After the options come "offset path" pairs (FLASH_EXTRA_IMAGES).
    rest = []
    skip = False
    for i, f in enumerate(tail):
        if skip:
            skip = False
            continue
        if f in ("--flash_mode", "--flash_freq", "--flash_size"):
            skip = True
            continue
        if f.startswith("-"):
            continue
        rest.append(f)
    if len(rest) % 2:
        raise ValueError("offset without a file in the upload command: %s" % rest)
    pairs = [(int(rest[i], 0), rest[i + 1]) for i in range(0, len(rest), 2)]

    # The same list as FLASH_EXTRA_IMAGES, or something else changed it.
    extra = [(int(env.subst(o), 0), env.subst(p))
             for o, p in env.get("FLASH_EXTRA_IMAGES", [])]
    if pairs != extra:
        raise ValueError("upload command images %s differ from FLASH_EXTRA_IMAGES %s"
                         % (pairs, extra))
    settings["images"] = pairs
    return settings


def _factory(target, source, env):
    try:
        s = _upload_settings(env)
    except ValueError as exc:
        return _fail(str(exc))
    if s["size"] in ("detect", "keep"):
        return _fail("--flash_size is '%s' in the upload command: a joined image "
                     "needs the real size (set board_upload.flash_size)" % s["size"])

    roles = {}
    build_dir = env.subst("$BUILD_DIR")
    for offset, path in s["images"]:
        name = os.path.basename(path)
        if os.path.normpath(path) == os.path.normpath(os.path.join(build_dir, "partitions.bin")):
            role = "--partition-table"
        elif name == "boot_app0.bin":
            role = "--boot-app0"
        elif name.startswith("bootloader"):
            role = "--bootloader"
        else:
            return _fail("extra image %s at 0x%x is not known to make_factory.py" % (path, offset))
        if role in roles:
            return _fail("two images for %s" % role)
        roles[role] = "0x%x:%s" % (offset, path)
    for role in ("--bootloader", "--partition-table", "--boot-app0"):
        if role not in roles:
            return _fail("no image for %s in the upload command" % role)

    project = env.subst("$PROJECT_DIR")
    app = env.subst(os.path.join("$BUILD_DIR", "${PROGNAME}.bin"))
    cmd = [
        env.subst("$PYTHONEXE"),
        os.path.join(project, "scripts", "release", "make_factory.py"),
        "--chip", s["chip"],
        "--flash-mode", s["mode"],
        "--flash-freq", s["freq"],
        "--flash-size", s["size"],
        "--bootloader", roles["--bootloader"],
        "--partition-table", roles["--partition-table"],
        "--boot-app0", roles["--boot-app0"],
        "--app", "%s:%s" % (env.subst("$ESP32_APP_OFFSET"), app),
        "--esptool", env.subst("$UPLOADER"),
        "--python", env.subst("$PYTHONEXE"),
        "--version-header", os.path.join(project, "src", "version.h"),
        "--out", os.path.join(project, "dist"),
    ]
    return subprocess.call(cmd)


env.AddCustomTarget(  # noqa: F821
    name="factory",
    dependencies=[env.subst(os.path.join("$BUILD_DIR", "${PROGNAME}.bin"))]  # noqa: F821
    + [env.subst(p) for _, p in env.get("FLASH_EXTRA_IMAGES", [])],  # noqa: F821
    actions=[_factory],
    title="Factory image",
    description="Release files in dist/: factory image, update file, firmware.json",
)
