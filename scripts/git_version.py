"""Injects the current git revision into the build as GIT_REVISION.

Runs before compilation. If the project is not a git checkout, or git is not
available, the macro falls back to "nogit" so the firmware still builds.
"""

import subprocess

Import("env")  # noqa: F821 - provided by PlatformIO/SCons


def git(*args):
    try:
        output = subprocess.check_output(
            ("git",) + args,
            cwd=env.subst("$PROJECT_DIR"),  # noqa: F821
            stderr=subprocess.DEVNULL,
        )
        return output.decode("utf-8", "replace").strip()
    except (OSError, subprocess.CalledProcessError):
        return ""


revision = git("rev-parse", "--short", "HEAD")
if revision:
    # Uncommitted changes to tracked files make the binary irreproducible from
    # the hash alone, so mark it.
    if git("status", "--porcelain", "--untracked-files=no"):
        revision += "-dirty"
else:
    revision = "nogit"

print("Build revision: %s" % revision)
env.Append(CPPDEFINES=[("GIT_REVISION", env.StringifyMacro(revision))])  # noqa: F821
