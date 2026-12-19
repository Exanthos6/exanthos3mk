// Shared between the user-mode cheat and the kernel driver.
// Keep this file C-compatible.
#pragma once

#define WTCORE_DEVICE_NAME   L"\\Device\\WTCore"
#define WTCORE_SYMLINK_NAME  L"\\DosDevices\\WTCore"
#define WTCORE_USER_PATH     L"\\\\.\\WTCore"

// IOCTL_WTCORE_READ:
//   in : WTCORE_READ_REQ  (METHOD_BUFFERED -> SystemBuffer)
//   out: raw bytes copied out of the target process
//
// The kernel driver validates the output length and refuses requests
// aimed at its own process or at PID 0/4.
#define IOCTL_WTCORE_READ \
    CTL_CODE(FILE_DEVICE_UNKNOWN, 0x800, METHOD_BUFFERED, FILE_ANY_ACCESS)

typedef struct _WTCORE_READ_REQ {
    unsigned int  ProcessId;
    unsigned int  Padding;
    unsigned long long Address;
    unsigned int  Size;
    unsigned int  Padding2;
} WTCORE_READ_REQ;
