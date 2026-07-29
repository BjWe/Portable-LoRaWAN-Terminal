#pragma once

#define APP_NAME "Portable LoRaWAN Terminal"
#define APP_VERSION "1.0.0"

// Supplied by scripts/git_version.py at build time; the fallback keeps the
// firmware buildable outside a git checkout.
#ifndef GIT_REVISION
#define GIT_REVISION "nogit"
#endif

// Shown on the splash screen and the serial console, e.g. "1.0.0+4bea9d7", or
// "1.0.0+4bea9d7-dirty" when tracked files were modified since the commit.
#define APP_VERSION_FULL APP_VERSION "+" GIT_REVISION
