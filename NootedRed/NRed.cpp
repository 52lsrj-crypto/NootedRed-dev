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
#include <IOKit/IOMemoryDescriptor.h>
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

// ---- 物理内存读取（GA -> CPU PA）：UMA，GA>=0x400000000 时 CPU PA = GA-0x400000000 ----
static UInt32 g_physErr = 0;    // 1=地址越界 2=descriptor null 3=map null 0=ok
static bool   nrdPhysRead(UInt64 ga, void* dst, UInt32 len)
{
    if (ga < 0x400000000ULL) {
        g_physErr = 1;
        return false;
    }
    auto* md = IOMemoryDescriptor::withPhysicalAddress(static_cast<IOPhysicalAddress>(ga - 0x400000000ULL), len,
                                                       kIODirectionNone);
    if (md == nullptr) {
        g_physErr = 2;
        return false;
    }
    auto* map = md->map(kIOMemoryMapperNone);
    if (map == nullptr) {
        md->release();
        g_physErr = 3;
        return false;
    }
    memcpy(dst, reinterpret_cast<const void*>(map->getVirtualAddress()), len);
    map->release();
    md->release();
    return true;
}

struct NRedWalk {
    UInt64 l0{0}, l1{0}, l2{0}, l3{0}, pa{0};
    UInt32 code{0};    // 0=ok 4=l0读失败 5=l0无效 6=l1读失败 7=l1无效 8=l2读失败 9=l2无效 10=l3读失败 11=l3无效
};

static NRedWalk nrdWalkVa(UInt64 pdb, UInt64 va)
{
    NRedWalk w{};
    if (pdb == 0) { w.code = 99; return w; }
    const UInt32 i0 = (va >> 39) & 0x1FF, i1 = (va >> 30) & 0x1FF, i2 = (va >> 21) & 0x1FF, i3 = (va >> 12) & 0x1FF;
    if (!nrdPhysRead(pdb + i0 * 8, &w.l0, 8)) { w.code = 4; return w; }
    if ((w.l0 & 1) == 0) { w.code = 5; return w; }
    if (!nrdPhysRead((w.l0 & 0x0000FFFFFFFFF000ULL) + i1 * 8, &w.l1, 8)) { w.code = 6; return w; }
    if ((w.l1 & 1) == 0) { w.code = 7; return w; }
    if (!nrdPhysRead((w.l1 & 0x0000FFFFFFFFF000ULL) + i2 * 8, &w.l2, 8)) { w.code = 8; return w; }
    if ((w.l2 & 1) == 0) { w.code = 9; return w; }
    if ((w.l2 & 0x80) != 0) {
        w.pa = (w.l2 & 0x0000FFFFFFE00000ULL) | (va & 0x1FFFFF);
        return w;
    }
    if (!nrdPhysRead((w.l2 & 0x0000FFFFFFFFF000ULL) + i3 * 8, &w.l3, 8)) { w.code = 10; return w; }
    if ((w.l3 & 1) == 0) { w.code = 11; return w; }
    w.pa = (w.l3 & 0x0000FFFFFFFFF000ULL) | (va & 0xFFF);
    return w;
}

static void nredVmProbeTick(thread_call_param_t, thread_call_param_t)static void nredVmProbeTick(thread_call_param_t, thread_call_param_t)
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

    // ---- 页表遍历结果打包成一块 Data：2 个 VA x 8 VMID x 11 个 u32，尾部附控制实验 ----
    {
        static UInt32 buf[2 * 8 * 11 + 6];
        UInt32*       o = buf;
        const UInt64  vas[2] = {0x400001000ULL, 0x400180000ULL};
        for (UInt32 vi = 0; vi < 2; vi++) {
            for (UInt32 vm = 0; vm <= 7; vm++) {
                const UInt64 pdb = (static_cast<UInt64>(this->readReg32(GC_BASE_0 + 0x8EC + 2 * vm)) << 32) |
                                   this->readReg32(GC_BASE_0 + 0x8EB + 2 * vm);
                g_physErr         = 0;
                const auto w      = nrdWalkVa(pdb, vas[vi]);
                *o++              = static_cast<UInt32>(w.l0);
                *o++              = static_cast<UInt32>(w.l0 >> 32);
                *o++              = static_cast<UInt32>(w.l1);
                *o++              = static_cast<UInt32>(w.l1 >> 32);
                *o++              = static_cast<UInt32>(w.l2);
                *o++              = static_cast<UInt32>(w.l2 >> 32);
                *o++              = static_cast<UInt32>(w.l3);
                *o++              = static_cast<UInt32>(w.l3 >> 32);
                *o++              = static_cast<UInt32>(w.pa);
                *o++              = static_cast<UInt32>(w.pa >> 32);
                *o++              = (w.code << 8) | (g_physErr & 0xFF);
            }
        }
        // 控制实验：证明物理读是否可用
        UInt64 probe0{0}, probePdb{0};
        g_physErr               = 0;
        const bool ok0          = nrdPhysRead(0x400000000ULL, &probe0, 8);       // CPU PA 0（IVT/BIOS）
        const UInt32 err0       = g_physErr;
        const UInt64 pdb1       = (static_cast<UInt64>(this->readReg32(GC_BASE_0 + 0x8EC + 2)) << 32) |
                            this->readReg32(GC_BASE_0 + 0x8EB + 2);
        g_physErr  = 0;
        const bool okP = nrdPhysRead(pdb1, &probePdb, 8);                        // VMID2 页表首项
        const UInt32 errP = g_physErr;
        *o++           = static_cast<UInt32>(probe0);
        *o++           = static_cast<UInt32>(probe0 >> 32);
        *o++           = static_cast<UInt32>(probePdb);
        *o++           = static_cast<UInt32>(probePdb >> 32);
        *o++           = (ok0 ? 1u : 0u) | (okP ? 2u : 0u) | (err0 << 8) | (errP << 16);
        *o++           = static_cast<UInt32>(pdb1 >> 32);
        auto* data = OSData::withBytes(buf, sizeof buf);
        if (data != nullptr) {
            this->iGPU->setProperty("NRedWalk", data);
            data->release();
        }
    }
}
