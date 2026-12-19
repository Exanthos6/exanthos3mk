/*
 * WTCore - minimal read-only kernel memory helper for wt_cheat.
 *
 * Why: BattlEye/Viking periodically enumerate open handles to the game
 * process. Reading through a driver means the cheat never opens a
 * PROCESS_VM_READ handle at all.
 *
 * Build: Visual Studio + Windows Driver Kit (WDM, x64).
 *        Create an "Empty WDM Driver" project, add this file and
 *        ../src/shared.h, build x64 release, sign the .sys (test signing
 *        or your own certificate) and load it:
 *          sc create WTCore type= kernel binPath= C:\path\WTCore.sys
 *          sc start WTCore
 *
 * There is no write path and no physical-memory mapping: only
 * MmCopyVirtualMemory from the requested process into the caller's buffer.
 */
#include <ntifs.h>
#include <ntddk.h>

#include "../src/shared.h"

static UNICODE_STRING g_deviceName  = RTL_CONSTANT_STRING(WTCORE_DEVICE_NAME);
static UNICODE_STRING g_symlinkName = RTL_CONSTANT_STRING(WTCORE_SYMLINK_NAME);

static NTSTATUS CompleteIrp(PIRP irp, NTSTATUS status, ULONG_PTR information) {
    irp->IoStatus.Status = status;
    irp->IoStatus.Information = information;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    return status;
}

static NTSTATUS HandleRead(PDEVICE_OBJECT device, PIRP irp) {
    PIO_STACK_LOCATION stack;
    ULONG inputLength;
    ULONG outputLength;
    ULONG code;
    WTCORE_READ_REQ request;
    PEPROCESS target = NULL;
    NTSTATUS status;
    SIZE_T bytesCopied = 0;

    UNREFERENCED_PARAMETER(device);

    stack = IoGetCurrentIrpStackLocation(irp);
    inputLength  = stack->Parameters.DeviceIoControl.InputBufferLength;
    outputLength = stack->Parameters.DeviceIoControl.OutputBufferLength;
    code         = stack->Parameters.DeviceIoControl.IoControlCode;

    if (code != IOCTL_WTCORE_READ)
        return CompleteIrp(irp, STATUS_INVALID_DEVICE_REQUEST, 0);

    if (inputLength < sizeof(WTCORE_READ_REQ) || outputLength == 0)
        return CompleteIrp(irp, STATUS_INVALID_PARAMETER, 0);

    /* Copy the request out before the output overwrites the system buffer. */
    RtlCopyMemory(&request, irp->AssociatedIrp.SystemBuffer, sizeof(request));

    if (request.Size == 0 || request.Size > outputLength ||
        request.Address == 0 || request.ProcessId < 4)
        return CompleteIrp(irp, STATUS_INVALID_PARAMETER, 0);

    status = PsLookupProcessByProcessId(
        (HANDLE)(ULONG_PTR)request.ProcessId, &target);
    if (!NT_SUCCESS(status))
        return CompleteIrp(irp, status, 0);

    status = MmCopyVirtualMemory(
        target,
        (PVOID)(ULONG_PTR)request.Address,
        PsGetCurrentProcess(),
        irp->AssociatedIrp.SystemBuffer,
        request.Size,
        KernelMode,
        &bytesCopied);

    ObDereferenceObject(target);

    if (!NT_SUCCESS(status))
        return CompleteIrp(irp, status, 0);

    if (bytesCopied != request.Size)
        return CompleteIrp(irp, STATUS_PARTIAL_COPY, bytesCopied);

    return CompleteIrp(irp, STATUS_SUCCESS, bytesCopied);
}

static NTSTATUS DispatchCreateClose(PDEVICE_OBJECT device, PIRP irp) {
    UNREFERENCED_PARAMETER(device);
    return CompleteIrp(irp, STATUS_SUCCESS, 0);
}

static NTSTATUS DispatchDeviceControl(PDEVICE_OBJECT device, PIRP irp) {
    return HandleRead(device, irp);
}

static VOID DriverUnload(PDRIVER_OBJECT driver) {
    IoDeleteSymbolicLink(&g_symlinkName);

    if (driver->DeviceObject)
        IoDeleteDevice(driver->DeviceObject);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT driver, PUNICODE_STRING registryPath) {
    PDEVICE_OBJECT device = NULL;
    NTSTATUS status;

    UNREFERENCED_PARAMETER(registryPath);

    status = IoCreateDevice(driver, 0, &g_deviceName, FILE_DEVICE_UNKNOWN,
                            0, FALSE, &device);
    if (!NT_SUCCESS(status))
        return status;

    status = IoCreateSymbolicLink(&g_symlinkName, &g_deviceName);
    if (!NT_SUCCESS(status)) {
        IoDeleteDevice(device);
        return status;
    }

    driver->MajorFunction[IRP_MJ_CREATE]         = DispatchCreateClose;
    driver->MajorFunction[IRP_MJ_CLOSE]          = DispatchCreateClose;
    driver->MajorFunction[IRP_MJ_DEVICE_CONTROL] = DispatchDeviceControl;
    driver->DriverUnload                         = DriverUnload;

    device->Flags &= ~DO_DEVICE_INITIALIZING;
    return STATUS_SUCCESS;
}
