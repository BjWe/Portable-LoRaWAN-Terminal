#pragma once

// Verbose config/NVS/SD-load diagnostics over the serial console. Off in the
// normal build; enable with the tdeck-plus-debug environment, which passes
// -DCONFIG_DEBUG_LOG=1. Guarded code is compiled out entirely when disabled.
#ifndef CONFIG_DEBUG_LOG
#define CONFIG_DEBUG_LOG 0
#endif
