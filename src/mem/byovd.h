#pragma once

#include "mem/backend.h"

#include <memory>

// Bring-your-own-vulnerable-driver backend.
//
// Uses the GIGABYTE GIO driver (gdrv.sys, CVE-2018-19320 arbitrary kernel
// memcpy + CVE-2018-19321 arbitrary physical map), device "\\.\GIO".
// The driver itself is NOT shipped; install a signed copy as a kernel service
// first. Returns nullptr if the device is absent or the game's page tables
// cannot be located.
std::unique_ptr<IMemoryBackend> CreateByovdBackend(uint32_t pid);
