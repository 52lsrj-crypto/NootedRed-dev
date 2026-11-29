// Master Logic
//
// Copyright © 2022-2025 ChefKiss. Licensed under the Thou Shalt Not Profit License version 1.5.
// See LICENSE for details.

#include <AGDP.hpp>
#include <AppleGFXHDA.hpp>
#include <Backlight.hpp>
#include <DebugEnabler.hpp>
#include <DriverInjector.hpp>
#include <GPUDriversAMD/ATOMBIOS.hpp>
#include <GPUDriversAMD/CAIL/Result.hpp>
#include <GPUDriversAMD/RavenIPOffset.hpp>
#include <GPUDriversAMD/SMU.hpp>
#include <GPUDriversAMD/TTL/SWIP/SMU.hpp>
#include <HWLibs.hpp>
#include <Headers/kern_api.hpp>
#include <Headers/kern_devinfo.hpp>
#include <Headers/kern_iokit.hpp>
#include <Headers/kern_patcher.hpp>
#include <Headers/kern_util.hpp>
#include <IOKit/IOLib.h>
#include <kern/thread_call.h>
#include <kern/clock.h>
#include <IOKit/IOTypes.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <KernelDisplayEvidence.hpp>
#include <Kexts.hpp>
#include <NRed.hpp>
#include <PenguinWizardry/RuntimeMC.hpp>
#include <Regs/GC.hpp>
#include <Regs/NBIO.hpp>
#include <Regs/SMU.hpp>
#include <UserOpenGL.hpp>
#include <UserPatchCoordinator.hpp>
#include <UserProcessFilter.hpp>
#include <UserSurfaceSync.hpp>
#include <UserVideoDecode.hpp>
#include <VCN.hpp>
#include <X5000.hpp>
#include <X6000FB.hpp>
#include <kern/clock.h>
#include <libkern/OSTypes.h>
#include <libkern/c++/OSMetaClass.h>
#include <mach/i386/vm_types.h>

static NRed moduleInstance;

NRed& NRed::singleton() { return moduleInstance; }

void NRed::init()
{
    SYSLOG("NRed", "|-----------------------------------------------------------------|");
    SYSLOG("NRed", "| Copyright 2022-2025 ChefKiss.                                   |");
    SYSLOG("NRed", "| If you've paid for this, you've been scammed. Ask for a refund! |");
    SYSLOG("NRed", "| Do not support tonymacx86. Support us, we truly care.           |");
    SYSLOG("NRed", "| Change the world for the better.                                |");
    SYSLOG("NRed", "|-----------------------------------------------------------------|");

    Backlight::singleton().init();
    VCN::init();
    UserOpenGL::registerKext();

    lilu.onKextLoadForce(&kextRadeonX6000Framebuffer);
    lilu.onKextLoadForce(&kextRadeonX5000HWLibs);
    lilu.onKextLoadForce(&kextRadeonX5000);
    lilu.onKextLoadForce(&kextAGDP);
    lilu.onKextLoadForce(&kextAppleGFXHDA);

    lilu.onPatcherLoadForce(
        [](void* const, KernelPatcher& patcher)
        {
            singleton().processPatcher();
            UserPatchCoordinator::configureDisplay(checkKernelArgument("-NRedDisplayFix"),
                                                   currentKernelVersion().major());
            UserProcessFilter::init(patcher);
            UserSurfaceSync::init(patcher);
            UserOpenGL::init(patcher);
            UserVideoDecode::init(patcher);
            UserPatchCoordinator::init(patcher);
            DriverInjector::singleton().processPatcher(patcher);
            PenguinWizardry::RuntimeMCManager::singleton().processPatcher(patcher);
        },
        nullptr);

    lilu.onKextLoadForce(
        nullptr, 0,
        [](void* const, KernelPatcher& patcher, const size_t id, const mach_vm_address_t slide, const size_t size)
        {
            UserOpenGL::processKext(patcher, id, slide, size);
            AGDP::singleton().processKext(patcher, id, slide, size);
            Backlight::singleton().processKext(patcher, id, slide, size);
            DebugEnabler::singleton().processKext(patcher, id, slide, size);
            X6000FB::singleton().processKext(patcher, id, slide, size);
            AppleGFXHDA::singleton().processKext(patcher, id, slide, size);
            X5000HWLibs::singleton().processKext(patcher, id, slide, size);
            VCN::processKext(patcher, id, slide, size);
            X5000::singleton().processKext(patcher, id, slide, size);
        },
        nullptr);
}

// ---- GMMU 上下文只读探针（定位 VM Protection Fault @0x400001000 VMID4）----
// 偏移取自 Linux amdgpu gc_9_0_offset.h（GFXHUB）：CNTL 0x880+vm / PDB 0x8EB+2vm /
// START 0x90B+2vm / END 0x92B+2vm（各 LO32,HI32）。常驻：每 3s 一次，属性为唯一输出通道。
static thread_call_t g_vmProbeCall{nullptr};
static UInt32         g_vmProbeTicks{0};

static const char* const kProbeKey[8][5] = {
    {"NRedVmProbe0PdbLo", "NRedVmProbe0PdbHi", "NRedVmProbe0WinLo", "NRedVmProbe0WinHi", "NRedVmProbe0Cntl"},
    {"NRedVmProbe1PdbLo", "NRedVmProbe1PdbHi", "NRedVmProbe1WinLo", "NRedVmProbe1WinHi", "NRedVmProbe1Cntl"},
    {"NRedVmProbe2PdbLo", "NRedVmProbe2PdbHi", "NRedVmProbe2WinLo", "NRedVmProbe2WinHi", "NRedVmProbe2Cntl"},
    {"NRedVmProbe3PdbLo", "NRedVmProbe3PdbHi", "NRedVmProbe3WinLo", "NRedVmProbe3WinHi", "NRedVmProbe3Cntl"},
    {"NRedVmProbe4PdbLo", "NRedVmProbe4PdbHi", "NRedVmProbe4WinLo", "NRedVmProbe4WinHi", "NRedVmProbe4Cntl"},
    {"NRedVmProbe5PdbLo", "NRedVmProbe5PdbHi", "NRedVmProbe5WinLo", "NRedVmProbe5WinHi", "NRedVmProbe5Cntl"},
    {"NRedVmProbe6PdbLo", "NRedVmProbe6PdbHi", "NRedVmProbe6WinLo", "NRedVmProbe6WinHi", "NRedVmProbe6Cntl"},
    {"NRedVmProbe7PdbLo", "NRedVmProbe7PdbHi", "NRedVmProbe7WinLo", "NRedVmProbe7WinHi", "NRedVmProbe7Cntl"},
};

static void nredVmProbeTick(thread_call_param_t, thread_call_param_t)
{
    g_vmProbeTicks++;
    NRed::singleton().vmProbeDump("tick");
    if (g_vmProbeCall != nullptr) {
        UInt64 deadline{0};
        clock_interval_to_deadline(3, kSecondScale, &deadline);
        thread_call_enter_delayed(g_vmProbeCall, deadline);
    }
}

void NRed::vmProbeDump(const char* const tag)
{
    (void)tag;
    if (this->rmmioPtr == nullptr) { return; }
    this->setProp32("NRedVmProbeTicks", g_vmProbeTicks);
    for (UInt32 vm = 0; vm <= 7; vm++) {
        this->setProp32(kProbeKey[vm][0], this->readReg32(GC_BASE_0 + 0x8EB + 2 * vm));
        this->setProp32(kProbeKey[vm][1], this->readReg32(GC_BASE_0 + 0x8EC + 2 * vm));
        this->setProp32(kProbeKey[vm][2], this->readReg32(GC_BASE_0 + 0x90B + 2 * vm));
        this->setProp32(kProbeKey[vm][3], this->readReg32(GC_BASE_0 + 0x92B + 2 * vm));
        this->setProp32(kProbeKey[vm][4], this->readReg32(GC_BASE_0 + 0x880 + vm));
    }
    this->setProp32("NRedVmProbeFbOff", this->readReg32(GC_BASE_0 + MC_VM_FB_OFFSET));
    this->setProp32("NRedVmProbeAgpBase", this->readReg32(GC_BASE_0 + 0x0984));
    this->setProp32("NRedVmProbeAgpTop", this->readReg32(GC_BASE_0 + 0x0982));
}

void NRed::hwLateInit()
{
    if (this->rmmio != nullptr) { return; }

    this->iGPU->setMemoryEnable(true);
    this->iGPU->setBusMasterEnable(true);

    this->rmmio =
        this->iGPU->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress5, kIOMapInhibitCache | kIOMapAnywhere);
    PANIC_COND(this->rmmio == nullptr || this->rmmio->getLength() == 0, "NRed", "Failed to map RMMIO");
    this->rmmioPtr = reinterpret_cast<volatile UInt32*>(this->rmmio->getVirtualAddress());

    const auto fbOffsetReg = this->readReg32(GC_BASE_0 + MC_VM_FB_OFFSET);
    const auto strap0Reg   = this->readReg32(NBIO_BASE_2 + RCC_DEV0_EPF0_STRAP0);
    if (fbOffsetReg == 0xFFFFFFFF || strap0Reg == 0xFFFFFFFF) {
        this->setProp32("NRedHwLateInitReadFailed", 1);
        SYSLOG("NRed", "hwLateInit: MMIO read failed (fbOffset=0x%X strap0=0x%X)", fbOffsetReg, strap0Reg);
    }
    if (fbOffsetReg != 0xFFFFFFFF) {
        this->fbOffset = static_cast<UInt64>(fbOffsetReg & 0xFFFFFF) << 24;
    }
    if (strap0Reg != 0xFFFFFFFF) {
        this->devRevision =
            (strap0Reg & RCC_DEV0_EPF0_STRAP0_ATI_REV_ID_MASK) >> RCC_DEV0_EPF0_STRAP0_ATI_REV_ID_SHIFT;
    }
    SYSLOG("NRed", "hwLateInit: fbOffset=0x%llX devRevision=0x%X pciRevision=0x%X", this->fbOffset,
           this->devRevision, this->pciRevision);

    // ---- GMMU 探针：启动打一次，之后每 2s 一次共 80 次（覆盖 GL 首次 3D 提交/挂死窗口）----
    this->vmProbeDump("boot");
    g_vmProbeCall = thread_call_allocate(nredVmProbeTick, nullptr);
    if (g_vmProbeCall != nullptr) {
        UInt64 deadline{0};
        clock_interval_to_deadline(3, kSecondScale, &deadline);
        thread_call_enter_delayed(g_vmProbeCall, deadline);
    }

    if (this->attributes.isRenoir()) {
        if (!this->attributes.isGreenSardine() && this->devRevision == 0 && this->pciRevision >= 0x80
            && this->pciRevision <= 0x84)
        {
            this->attributes.setRenoirE();
        }
    }
    else {
        if (this->devRevision >= 0x8) {
            this->attributes.setRaven2();
            this->enumRevision = 0x79;
        }
        else if (this->attributes.isPicasso()) {
            this->enumRevision = 0x41;
        }
        else if (this->devRevision == 1) {
            this->enumRevision = 0x20;
        }
        else {
            this->enumRevision = 0x1;
        }
    }

    const UInt8 attributesBits = (this->attributes.isPicasso() ? 1U : 0U) | (this->attributes.isRaven2() ? 2U : 0U)
                                 | (this->attributes.isRenoir() ? 4U : 0U) | (this->attributes.isRenoirE() ? 8U : 0U)
                                 | (this->attributes.isGreenSardine() ? 16U : 0U);
    KernelDisplayEvidence::recordGFX9(this->deviceID, this->pciRevision, this->devRevision, this->enumRevision,
                                      attributesBits, this->fbOffset);
    KernelDisplayEvidence::publish();

    DBGLOG("NRed", "deviceID = 0x%X", this->deviceID);
    DBGLOG("NRed", "pciRevision = 0x%X", this->pciRevision);
    DBGLOG("NRed", "fbOffset = 0x%llX", this->fbOffset);
    DBGLOG("NRed", "devRevision = 0x%X", this->devRevision);
    DBGLOG("NRed", "isPicasso = %s", this->attributes.isPicasso() ? "true" : "false");
    DBGLOG("NRed", "isRaven2 = %s", this->attributes.isRaven2() ? "true" : "false");
    DBGLOG("NRed", "isRenoir = %s", this->attributes.isRenoir() ? "true" : "false");
    DBGLOG("NRed", "isGreenSardine = %s", this->attributes.isGreenSardine() ? "true" : "false");
    DBGLOG("NRed", "enumRevision = 0x%X", this->enumRevision);
}

void NRed::processPatcher()
{
    const auto devInfo = DeviceInfo::create();
    assert(devInfo != nullptr);

    devInfo->processSwitchOff();

    PANIC_COND(devInfo->videoBuiltin == nullptr, "NRed", "No iGPU detected by Lilu");
    this->iGPU = OSDynamicCast(IOPCIDevice, devInfo->videoBuiltin);
    PANIC_COND(WIOKit::readPCIConfigValue(this->iGPU, WIOKit::kIOPCIConfigVendorID) != WIOKit::VendorID::ATIAMD, "NRed",
               "iGPU is not an AMD one");

    WIOKit::renameDevice(this->iGPU, "IGPU");
    WIOKit::awaitPublishing(this->iGPU);
    UInt8 builtInBytes[] = {0x00};
    this->iGPU->setProperty("built-in", builtInBytes, sizeof(builtInBytes));
    char slotNameBytes[] = "built-in";
    this->iGPU->setProperty("AAPL,slot-name", slotNameBytes, sizeof(slotNameBytes));
    char hdaGfxBytes[] = "onboard-1";
    this->iGPU->setProperty("hda-gfx", hdaGfxBytes, sizeof(hdaGfxBytes));

    this->deviceID = static_cast<UInt16>(WIOKit::readPCIConfigValue(this->iGPU, WIOKit::kIOPCIConfigDeviceID));
    switch (this->deviceID) {
        case 0x15D8: {
            this->attributes.setPicasso();
        } break;
        case 0x15DD: {
        } break;
        case 0x164C:
        case 0x1636: {
            this->attributes.setRenoir();
            this->enumRevision = 0x91;
        } break;
        case 0x15E7:
        case 0x1638: {
            this->attributes.setRenoir();
            this->attributes.setGreenSardine();
            this->enumRevision = 0xA1;
        } break;
        default: PANIC("NRed", "Unknown device ID: 0x%X", this->deviceID);
    }
    this->pciRevision = static_cast<UInt8>(WIOKit::readPCIConfigValue(this->iGPU, WIOKit::kIOPCIConfigRevisionID));

    char name[128];
    for (size_t i = 0, ii = 0; i < devInfo->videoExternal.size(); i++) {
        auto device = OSDynamicCast(IOPCIDevice, devInfo->videoExternal[i].video);
        if (device == nullptr) { continue; }

        snprintf(name, arrsize(name), "GFX%zu", ii++);
        WIOKit::renameDevice(device, name);
        WIOKit::awaitPublishing(device);
    }

    DeviceInfo::deleter(devInfo);
}

void NRed::setProp32(const char* const key, const UInt32 value) const { this->iGPU->setProperty(key, value, 32); }

UInt32 NRed::readReg32(const UInt32 reg) const
{
    if ((reg * sizeof(UInt32)) < this->rmmio->getLength()) { return this->rmmioPtr[reg]; }
    else {
        this->rmmioPtr[PCIE_INDEX2] = reg;
        return this->rmmioPtr[PCIE_DATA2];
    }
}
