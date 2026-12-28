#include "sd_warmup.h"
#include "nano_async.h"
#include "runtime_options.h"
#include <gx2/state.h>
#include <gx2/displaylist.h>
#include <coreinit/core.h>
#include <cstring>
#include "screenshot_utils.h"
#include "sd_save.h"
#include "stream_png.h"
#include "common.h"
#include "retain_vars.hpp"
#include "thread.h"
#include "utils/StringTools.h"
#include "utils/utils.h"

#include <memory/mappedmemory.h>
#include <notifications/notifications.h>

#include <coreinit/cache.h>
#include "nano_pool.h"
#include "nano_metrics.h"
#include <gx2/event.h>
#include <gx2/mem.h>

#include <gd.h>
#include "discord.h"

namespace {
    void AlreadyInProgressCallback(NotificationModuleHandle handle, void *context) {
        auto scanTarget = (GX2ScanTarget) (uintptr_t) context;
        if (scanTarget == GX2_SCAN_TARGET_TV) {
            gInProgressNotificationDisplayedTV = false;
        } else if (scanTarget == GX2_SCAN_TARGET_DRC) {
            gInProgressNotificationDisplayedDRC = false;
        }
        OSMemoryBarrier();
    }

    void NotAvailableCallback(NotificationModuleHandle handle, void *context) {
        gNotAvailableNotificationDisplayed = false;
        OSMemoryBarrier();
    }
} // namespace

void RequestScreenshot() {
    if (!gEnabled || !gThreadsRunning) {
        return;
    }
    NotificationModuleStatus err;
    if (gBlockScreenshots) {
        if (!gNotAvailableNotificationDisplayed) {
            if ((err = NotificationModule_AddErrorNotificationWithCallback("Screenshots not available at the moment.",
                                                                           NotAvailableCallback,
                                                                           nullptr)) != NOTIFICATION_MODULE_RESULT_SUCCESS) {
                DEBUG_FUNCTION_LINE_ERR("Failed to display \"Screenshots not available at the moment.\" notification");
                DEBUG_FUNCTION_LINE_ERR("Error: %s,", NotificationModule_GetStatusStr(err));
                return;
            }

            gNotAvailableNotificationDisplayed = true;
        }
    } else {
        if (RuntimeOptions::asyncCapture()) {
            const bool tv=gImageSource!=IMAGE_SOURCE_DRC;
            const bool pad=gImageSource!=IMAGE_SOURCE_TV && !gBlockDRCScreenshots;
            const bool busy=(tv && gTakeScreenshotTV.state!=SCREENSHOT_STATE_READY) ||
                            (pad && gTakeScreenshotDRC.state!=SCREENSHOT_STATE_READY);
            if (!NanoAdmission::admit(busy,NanoMetrics::now())) return;
            NanoMetrics::reset();
        } else if (gImageSource == IMAGE_SOURCE_TV_AND_DRC && !gBlockDRCScreenshots &&
            (gTakeScreenshotTV.state != SCREENSHOT_STATE_READY || gTakeScreenshotDRC.state != SCREENSHOT_STATE_READY)) {
            if (!gInProgressNotificationDisplayedTV) {
                gInProgressNotificationDisplayedTV = true;
                if (NotificationModule_AddErrorNotificationWithCallback("Screenshot already in progress.",
                    AlreadyInProgressCallback, (void *) GX2_SCAN_TARGET_TV) != NOTIFICATION_MODULE_RESULT_SUCCESS)
                    gInProgressNotificationDisplayedTV = false;
            }
            return;
        }
        SDWarmup::pending.cancel();
        static uint32_t nextPair = 0;
        uint32_t pair = 0;
        if (gImageSource == IMAGE_SOURCE_TV_AND_DRC && !gBlockDRCScreenshots &&
            gTakeScreenshotTV.state == SCREENSHOT_STATE_READY && gTakeScreenshotDRC.state == SCREENSHOT_STATE_READY) {
            if (++nextPair == 0) ++nextPair;
            pair = nextPair;
        }
        const int64_t requestMs = OSTicksToMilliseconds(OSGetSystemTime());
        OSCalendarTime time;
        OSTicksToCalendarTime(OSGetTime(), &time);
        if (gImageSource == IMAGE_SOURCE_TV_AND_DRC || gImageSource == IMAGE_SOURCE_TV) {
            if (gTakeScreenshotTV.state == SCREENSHOT_STATE_READY) {
                DEBUG_FUNCTION_LINE("Requested screenshot for TV!");
                gTakeScreenshotTV.time = time;
                gTakeScreenshotTV.requestedMs = requestMs;
                gTakeScreenshotTV.uploadPair = pair;
                OSMemoryBarrier();
                gTakeScreenshotTV.state = SCREENSHOT_STATE_REQUESTED;
                gReadySinceFramesTV     = 0;
            } else if (!gInProgressNotificationDisplayedTV) {
                if ((err = NotificationModule_AddErrorNotificationWithCallback("Screenshot of the TV already in progress.",
                                                                               AlreadyInProgressCallback,
                                                                               (void *) GX2_SCAN_TARGET_TV)) != NOTIFICATION_MODULE_RESULT_SUCCESS) {
                    DEBUG_FUNCTION_LINE_ERR("Failed to display \"Screenshot of the TV already in progress.\" notification");
                    DEBUG_FUNCTION_LINE_ERR("Error: %s,", NotificationModule_GetStatusStr(err));
                    return;
                }
                gInProgressNotificationDisplayedTV = true;
            }
        }
        if (gImageSource == IMAGE_SOURCE_TV_AND_DRC || gImageSource == IMAGE_SOURCE_DRC) {
            if (gBlockDRCScreenshots) {
                DEBUG_FUNCTION_LINE("Screenshots are blocked for DRC because it's not connected");
                return;
            }
            if (gTakeScreenshotDRC.state == SCREENSHOT_STATE_READY) {
                DEBUG_FUNCTION_LINE("Requested screenshot for DRC!");
                gTakeScreenshotDRC.time = time;
                gTakeScreenshotDRC.requestedMs = requestMs;
                gTakeScreenshotDRC.uploadPair = pair;
                OSMemoryBarrier();
                gTakeScreenshotDRC.state = SCREENSHOT_STATE_REQUESTED;

                gReadySinceFramesDRC = 0;
            } else if (!gInProgressNotificationDisplayedDRC) {
                if ((err = NotificationModule_AddErrorNotificationWithCallback("Screenshot of the GamePad already in progress.",
                                                                               AlreadyInProgressCallback,
                                                                               (void *) GX2_SCAN_TARGET_DRC)) != NOTIFICATION_MODULE_RESULT_SUCCESS) {
                    DEBUG_FUNCTION_LINE_ERR("Failed to display \"Screenshot of the GamePad already in progress.\" notification");
                    DEBUG_FUNCTION_LINE_ERR("Error: %s,", NotificationModule_GetStatusStr(err));
                    return;
                }
                gInProgressNotificationDisplayedDRC = true;
            }
        }
        OSMemoryBarrier();
    }
}

gdImagePtr preparePicture(uint8_t *sourceBuffer, uint32_t width, uint32_t height, uint32_t pitch, GX2SurfaceFormat format, ImageOutputFormatEnum outputFormat, bool convertRGBtoSRGB, Discord::CaptureTiming &timing) {
    if (sourceBuffer == nullptr) {
        DEBUG_FUNCTION_LINE_ERR("sourceBuffer is nullptr");
        return nullptr;
    }
    if (!width || !height || pitch<width || height>UINT32_MAX/sizeof(uint32_t)/pitch) return nullptr;
    if (format != GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8) {
        DEBUG_FUNCTION_LINE_ERR("Surface format 0x%08X not supported", format);
        return nullptr;
    }

    gdImagePtr im = gdImageCreateTrueColor((int) width, (int) height);
    if (!im) {
        DEBUG_FUNCTION_LINE_ERR("Failed to create gdImage with dimension: %d x %d", width, height);
        return nullptr;
    }

    // The conversion loop below writes every pixel, so no initial fill is needed.

    auto *buffer = (uint32_t *) sourceBuffer;

    auto now = []() -> int64_t { return OSTicksToMilliseconds(OSGetSystemTime()); };
    auto rest = []() { OSSleepTicks(OSMillisecondsToTicks(1)); };
    auto slice = now();
    timing.convertBegin = slice;
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            uint32_t pixel = buffer[(y * pitch) + x];

            uint8_t r = (pixel >> 24) & 0xFF;
            uint8_t g = (pixel >> 16) & 0xFF;
            uint8_t b = (pixel >> 8) & 0xFF;

            if (convertRGBtoSRGB) {
                r = RGBComponentToSRGB(r);
                g = RGBComponentToSRGB(g);
                b = RGBComponentToSRGB(b);
            }

            im->tpixels[y][x] = gdTrueColor(r, g, b);
        }
        if (outputFormat == IMAGE_OUTPUT_FORMAT_PNG && (y & 7u) == 7u && now()-slice >= 4) {
            rest();
            slice = now();
        }
    }

    timing.convertEnd = now();
    return im;
}

void prepareJpeg(gdImagePtr im, Discord::UploadImage &jpeg) {
    auto now = []() -> int64_t { return OSTicksToMilliseconds(OSGetSystemTime()); };
    const auto start = now();
    int size = 0;
    void *bytes = gdImageJpegPtr(im, &size, 80);
    jpeg.encodeMs = now() - start;
    if (bytes && size > 0 && size <= 1024 * 1024) {
        jpeg.data = decltype(jpeg.data)(bytes, &gdFree);
        jpeg.size = size;
    } else if (bytes) {
        gdFree(bytes);
    }
}

bool writePicture(const std::string &path, gdImagePtr im, uint32_t width, uint32_t height, ImageOutputFormatEnum outputFormat, int quality, Discord::CaptureTiming &timing) {
    if (quality < 10) {
        quality = 10;
    } else if (quality > 100) {
        quality = 100;
    }

    auto res = false;

    auto now = []() -> int64_t { return OSTicksToMilliseconds(OSGetSystemTime()); };
    auto rest = []() { OSSleepTicks(OSMillisecondsToTicks(1)); };
    FILE *file = ScreenshotSD::openPicture(path, timing, now);
    if (file) {
        // Stream already batches PNG writes. Avoid another large stdio flush.
        if (outputFormat == IMAGE_OUTPUT_FORMAT_PNG) setvbuf(file, nullptr, _IONBF, 0);
        else setvbuf(file, nullptr, _IOFBF, 512 * 1024);
        timing.buffered = now();
        res = true;

        DEBUG_FUNCTION_LINE("Saving screenshot as %s", path.c_str());
        switch (outputFormat) {
            case IMAGE_OUTPUT_FORMAT_JPEG: {
                gdImageJpeg(im, file, (int32_t) quality);
                break;
            }
            case IMAGE_OUTPUT_FORMAT_PNG: {
                res = ScreenshotPNG::save(file, im->tpixels, width, height, timing, now, rest);
                break;
            }
            case IMAGE_OUTPUT_FORMAT_BMP:
                gdImageBmp(im, file, -1);
                break;
            default:
                DEBUG_FUNCTION_LINE_ERR("Invalid output format");
                res = false;
                break;
        }

        timing.encoded = now();
        // Close file
        if (ferror(file)) res = false;
        if (fclose(file) != 0) res = false;
        timing.closed = now();
    }


    return res;
}

static bool copyBuffer(GX2ColorBuffer *sourceBuffer, GX2ColorBuffer *targetBuffer, uint32_t targetWidth, uint32_t targetHeight, void *&resolveBuffer) {
    // Making sure the buffers are not nullptr
    if (sourceBuffer != nullptr && targetBuffer != nullptr) {
        uint32_t depth                  = 1;
        targetBuffer->surface.use       = (GX2SurfaceUse) (GX2_SURFACE_USE_COLOR_BUFFER | GX2_SURFACE_USE_TEXTURE);
        targetBuffer->surface.dim       = GX2_SURFACE_DIM_TEXTURE_2D;
        targetBuffer->surface.width     = targetWidth;
        targetBuffer->surface.height    = targetHeight;
        targetBuffer->surface.depth     = depth;
        targetBuffer->surface.mipLevels = 1;
        targetBuffer->surface.format    = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
        targetBuffer->surface.aa        = GX2_AA_MODE1X;
        targetBuffer->surface.tileMode  = GX2_TILE_MODE_LINEAR_ALIGNED;
        targetBuffer->viewMip           = 0;
        targetBuffer->viewFirstSlice    = 0;
        targetBuffer->viewNumSlices     = 1;
        targetBuffer->surface.swizzle   = 0;
        targetBuffer->surface.alignment = 0;
        targetBuffer->surface.pitch     = 0;

        uint32_t i;
        for (i = 0; i < 13; i++) {
            targetBuffer->surface.mipLevelOffset[i] = 0;
        }
        targetBuffer->viewMip        = 0;
        targetBuffer->viewFirstSlice = 0;
        targetBuffer->viewNumSlices  = depth;
        targetBuffer->aaBuffer       = nullptr;
        targetBuffer->aaSize         = 0;
        for (i = 0; i < 5; i++) {
            targetBuffer->regs[i] = 0;
        }

        GX2CalcSurfaceSizeAndAlignment(&targetBuffer->surface);
        GX2InitColorBufferRegs(targetBuffer);

        // Let's allocate the memory.
        // cannot be in unknown regions for GX2 like 0xBCAE1000
        targetBuffer->surface.image = MEMAllocFromMappedMemoryForGX2Ex(targetBuffer->surface.imageSize, targetBuffer->surface.alignment);
        if (targetBuffer->surface.image == nullptr) {
            DEBUG_FUNCTION_LINE_ERR("Failed to allocate %d bytes for the surface image", targetBuffer->surface.imageSize);
            return false;
        } else {
            DEBUG_FUNCTION_LINE("Allocated %d bytes for the surface image", targetBuffer->surface.imageSize);
        }

        GX2Invalidate(GX2_INVALIDATE_MODE_CPU, targetBuffer->surface.image, targetBuffer->surface.imageSize);
        if (sourceBuffer->surface.aa == GX2_AA_MODE1X) {
            // If AA is disabled, we can simply use GX2CopySurface.
            GX2CopySurface(&sourceBuffer->surface,
                           sourceBuffer->viewMip,
                           sourceBuffer->viewFirstSlice,
                           &targetBuffer->surface, 0, 0);
        } else {
            // If AA is enabled, we need to resolve the AA buffer.
            GX2Surface tempSurface;
            tempSurface    = sourceBuffer->surface;
            tempSurface.aa = GX2_AA_MODE1X;
            GX2CalcSurfaceSizeAndAlignment(&tempSurface);

            tempSurface.image = MEMAllocFromMappedMemoryForGX2Ex(tempSurface.imageSize, tempSurface.alignment);
            if (tempSurface.image == nullptr) {
                DEBUG_FUNCTION_LINE_ERR("Failed to allocate %d bytes for resolving AA", tempSurface.imageSize);
                if (targetBuffer->surface.image != nullptr) {
                    MEMFreeToMappedMemory(targetBuffer->surface.image);
                    targetBuffer->surface.image = nullptr;
                }
                return false;
            } else {
                DEBUG_FUNCTION_LINE("Allocated %d bytes for the surface image", targetBuffer->surface.imageSize);
            }
            GX2ResolveAAColorBuffer(sourceBuffer, &tempSurface, 0, 0);
            GX2CopySurface(&tempSurface, 0, 0, &targetBuffer->surface, 0, 0);

            // GX2CopySurface is queued. The temporary AA surface must
            // remain valid until the existing GX2DrawDone below.
            resolveBuffer = tempSurface.image;
        }
        return true;
    } else {
        DEBUG_FUNCTION_LINE_ERR("Couldn't copy buffer, pointer was nullptr");
        return false;
    }
}

void markSaveComplete(GX2ScanTarget scanTarget) {
    if (scanTarget == GX2_SCAN_TARGET_TV) {
        gTakeScreenshotTV.state = SCREENSHOT_STATE_READY;
    } else {
        gTakeScreenshotDRC.state = SCREENSHOT_STATE_READY;
    }
    OSMemoryBarrier();
}

// One in-flight destination per display. The message belongs to the save
// queue after dispatch. The allocation can outlive a discarded message:
// a timeout tells us nothing about whether GX2 has stopped writing.
namespace {
struct NanoSlot {
    SaveScreenshotMessage *msg=nullptr;
    NanoAsync::Ticket ticket{};
    uint32_t bytes=0;
    void *held=nullptr;
};
NanoSlot nanoSlots[2]{};
std::atomic_flag nanoBusy=ATOMIC_FLAG_INIT;
struct NanoGuard {
    bool acquired=!nanoBusy.test_and_set(std::memory_order_acquire);
    ~NanoGuard(){ if(acquired) nanoBusy.clear(std::memory_order_release); }
};
int64_t nanoNow(){ return OSTicksToMilliseconds(OSGetSystemTime()); }
void dispatchNano(SaveScreenshotMessage *m,const char *drop) {
    m->timing.scanMs=NanoMetrics::scan.load();
    m->timing.swapMs=NanoMetrics::swap.load();
    m->timing.gapMs=NanoMetrics::gap.load();
    m->timing.nanoDrop=drop;
    m->timing.copied=nanoNow();
    if (!sendMessageToThread(m)) {
        if(m->sourceBuffer) MEMFreeToMappedMemory(m->sourceBuffer);
        markSaveComplete(m->scanTarget);
        free(m);
        NotificationModule_AddErrorNotification("Save queue unavailable.");
    }
}
bool queueNano(GX2ColorBuffer *src,GX2ScanTarget screen,GX2SurfaceFormat format,const OSCalendarTime &time) {
    NanoGuard guard;
    if (!guard.acquired) return false;
    const bool tv=screen==GX2_SCAN_TARGET_TV;
    auto &slot=nanoSlots[tv?0:1];
    auto &request=tv ? gTakeScreenshotTV : gTakeScreenshotDRC;
    if (slot.msg || request.state!=SCREENSHOT_STATE_REQUESTED) return true;
    auto *m=static_cast<SaveScreenshotMessage *>(calloc(1,sizeof(SaveScreenshotMessage)));
    if (!m) { NotificationModule_AddErrorNotification("No memory."); return false; }
    request.state=SCREENSHOT_STATE_SAVING;
    m->scanTarget=screen;
    m->time=time;
    m->uploadPair=request.uploadPair;
    m->timing.request=request.requestedMs;
    m->outputFormat=IMAGE_OUTPUT_FORMAT_PNG;
    m->convertRGBtoSRGB=(format & 0x400)!=0;
    const auto &s=src->surface;
    m->width=s.width; m->height=s.height;
    if (slot.held) { dispatchNano(m,"previous_pending"); return true; }
    if (int(OSGetCoreId())!=GX2GetMainCoreId() || GX2GetDisplayListWriteStatus() ||
        s.aa!=GX2_AA_MODE1X || s.dim!=GX2_SURFACE_DIM_TEXTURE_2D ||
        src->viewMip || src->viewFirstSlice || s.width>1920 || s.height>1080 ||
        (s.format!=GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8 && s.format!=GX2_SURFACE_FORMAT_SRGB_R8_G8_B8_A8)) {
        dispatchNano(m,"unsupported_surface_or_context");
        return true;
    }
    GX2ColorBuffer out{};
    auto &dst=out.surface;
    auto &t=m->timing;
    const auto start=nanoNow();
    dst.dim=GX2_SURFACE_DIM_TEXTURE_2D;
    dst.width=s.width; dst.height=s.height;
    dst.depth=1; dst.mipLevels=1;
    dst.use=(GX2SurfaceUse)(GX2_SURFACE_USE_COLOR_BUFFER|GX2_SURFACE_USE_TEXTURE);
    dst.format=GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
    dst.aa=GX2_AA_MODE1X;
    dst.tileMode=GX2_TILE_MODE_LINEAR_ALIGNED;
    out.viewNumSlices=1;
    GX2CalcSurfaceSizeAndAlignment(&dst);
    GX2InitColorBufferRegs(&out);
    const auto layout=nanoNow();
    t.layoutMs=unsigned(layout-start);
    auto &pool=NanoPool::get(tv);
    if (!s.height || !s.width || dst.pitch<s.width || dst.pitch>dst.imageSize/4/s.height ||
        dst.imageSize>pool.capacity || !dst.alignment || 4096u%dst.alignment) {
        dispatchNano(m,"layout"); return true;
    }
    dst.image=pool.take(dst.imageSize,dst.alignment,t.prepMs);
    if(!dst.image){ dispatchNano(m,"pool_empty"); return true; }
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU,dst.image,dst.imageSize);
    const auto cpu=nanoNow();
    t.cpuInvMs=unsigned(cpu-layout);
    GX2CopySurface(&src->surface,src->viewMip,src->viewFirstSlice,&dst,0,0);
    const auto copied=nanoNow();
    t.copyMs=unsigned(copied-cpu);
    GX2Invalidate(GX2_INVALIDATE_MODE_COLOR_BUFFER,dst.image,dst.imageSize);
    const auto inv=nanoNow();
    t.gpuInvMs=unsigned(inv-copied);
    // No DrawDone, forced flush, timestamp wait, or polling loop.
    const auto baseline=GX2GetLastSubmittedTimeStamp();
    const auto now=nanoNow();
    t.stampMs=unsigned(now-inv);
    m->timing.nanoSubmitMs=unsigned(now-start);
    m->pitch=out.surface.pitch;
    m->format=out.surface.format;
    slot.bytes=out.surface.imageSize;
    slot.ticket={baseline,now};
    slot.held=out.surface.image;
    slot.msg=m;
    return true;
}
} // namespace

// Sample on subsequent swaps instead of blocking the render thread.
// Submission/retirement timestamps approximate progress, not a per-copy
// fence. Keep the destination quarantined if retirement is uncertain.
void pollNanoCapture() {
    WorkerGate::Lease lease(captureGate);
    if (!lease) return;
    NanoGuard guard;
    if (!guard.acquired || (!nanoSlots[0].held && !nanoSlots[1].held)) return;
    const auto before=nanoNow();
    const auto submitted=GX2GetLastSubmittedTimeStamp();
    const auto mid=nanoNow();
    const auto retired=GX2GetRetiredTimeStamp();
    const auto now=nanoNow();
    for (auto &slot:nanoSlots) {
        if (!slot.held) continue;
        auto &ticket=slot.ticket;
        if (slot.msg) {
            auto &t=slot.msg->timing;
            if (unsigned(mid-before)>t.submittedMs) t.submittedMs=unsigned(mid-before);
            if (unsigned(now-mid)>t.retiredMs) t.retiredMs=unsigned(now-mid);
        }
        const auto result=ticket.poll(submitted,retired,now);
        if (result==NanoAsync::State::Pending) continue;
        auto *m=slot.msg;
        slot.msg=nullptr;
        const bool safe=ticket.target>0 && retired>=ticket.target;
        if (!m) {
            if (safe) { MEMFreeToMappedMemory(slot.held); slot={}; }
            continue;
        }
        m->timing.targetReached=safe;
        m->timing.nanoChecks=ticket.checks;
        m->timing.gpuMs=now-ticket.started;
        if (!safe || result!=NanoAsync::State::Ready) {
            const char *reason=ticket.target?"late_retirement":"no_submission";
            if (safe) { MEMFreeToMappedMemory(slot.held); slot={}; }
            dispatchNano(m,reason);
            continue;
        }
        const bool fits=m->pitch>=m->width && m->pitch<=slot.bytes/4/m->height;
        if (fits) {
            const auto beginRead=nanoNow();
            DCInvalidateRange(slot.held,slot.bytes);
            m->timing.readbackMs=unsigned(nanoNow()-beginRead);
            m->sourceBuffer=static_cast<uint8_t *>(slot.held);
        } else MEMFreeToMappedMemory(slot.held);
        slot={};
        dispatchNano(m,fits?nullptr:"bad_pitch");
    }
}

// Called after the capture gate has closed and all producers have left.
// An unresolved GPU allocation must never be returned to the pool by us.
void endNanoCapture() {
    NanoPool::releaseBoth();
    for(auto &slot:nanoSlots) {
        if (slot.msg) free(slot.msg);
        if (slot.held) DEBUG_FUNCTION_LINE_ERR("unresolved copy retained on exit");
        slot={};
    }
}

bool takeScreenshot(GX2ColorBuffer *srcBuffer, GX2ScanTarget scanTarget, GX2SurfaceFormat outputBufferSurfaceFormat, ImageOutputFormatEnum outputFormat, int quality, const OSCalendarTime &time) {
    WorkerGate::Lease lease(captureGate);
    if (!lease || !srcBuffer || !srcBuffer->surface.image || !srcBuffer->surface.width || !srcBuffer->surface.height || !gThreadData.setup) {
        DEBUG_FUNCTION_LINE_ERR("Missing capture buffer or inactive worker");
        return false;
    }
    if (RuntimeOptions::asyncCapture())
        return queueNano(srcBuffer,scanTarget,outputBufferSurfaceFormat,time);
    auto text = string_format("\ue01e Saving screenshot of the %s...", scanTarget == GX2_SCAN_TARGET_TV ? "TV" : "GamePad");
    NotificationModuleHandle screenshot{};
    NotificationModuleStatus err;
    constexpr NMColor white{255, 255, 255, 255};
    constexpr NMColor blue{15, 91, 178, 255};
    const auto blueStart = OSGetSystemTime();
    err = NotificationModule_AddDynamicNotificationEx(text.c_str(), &screenshot, white, blue,
                                                       nullptr, nullptr, false);
    // A full overlay queue must not prevent a local capture.
    const bool hasNotification = err == NOTIFICATION_MODULE_RESULT_SUCCESS;
    if (!hasNotification) {
        DEBUG_FUNCTION_LINE_ERR("NotificationModule_AddDynamicNotificationEx failed: %s", NotificationModule_GetStatusStr(err));
    }

    const auto blueMs = OSTicksToMilliseconds(OSGetSystemTime()-blueStart);
    int64_t gpuMs = 0;
    GX2ColorBuffer colorBuffer{};
    void *resolveBuffer = nullptr;

    // keep dimensions
    uint32_t width  = srcBuffer->surface.width;
    uint32_t height = srcBuffer->surface.height;

    bool convertRGBToSRGB = false;
    if ((outputBufferSurfaceFormat & 0x400)) {
        DEBUG_FUNCTION_LINE_VERBOSE("Images needs to be converted to SRGB");
        convertRGBToSRGB = true;
    }

    bool res;

    auto threadPriority = outputFormat == IMAGE_OUTPUT_FORMAT_PNG ? 31 :
                          OSGetThreadPriority(OSGetCurrentThread()) + gThreadPriorityIncrease;
    if (threadPriority != OSGetThreadPriority(gThreadData.thread)) {
        DEBUG_FUNCTION_LINE_INFO("Set thread priority to %d", threadPriority);
        if (!OSSetThreadPriority(gThreadData.thread, threadPriority)) {
            DEBUG_FUNCTION_LINE_WARN("Failed to set thread priority");
        }
    }

    SaveScreenshotMessage *param;

    bool valid = copyBuffer(srcBuffer, &colorBuffer, width, height, resolveBuffer);
    if (!valid) {
        if (width == 1920 && height == 1080) {
            DEBUG_FUNCTION_LINE("Try to fallback to 720p");
            valid  = copyBuffer(srcBuffer, &colorBuffer, 1280, 720, resolveBuffer);
            width  = 1280;
            height = 720;
        }
        if (!valid) {
            DEBUG_FUNCTION_LINE_ERR("Failed to copy color buffer");
            goto error;
        }
    }

    // Flush out destinations caches
    GX2Invalidate(GX2_INVALIDATE_MODE_COLOR_BUFFER, colorBuffer.surface.image, colorBuffer.surface.imageSize);

    // Wait for GPU to finish
    {
        const auto start = OSGetSystemTime();
        GX2DrawDone();
        gpuMs = OSTicksToMilliseconds(OSGetSystemTime()-start);
    }

    if (resolveBuffer) MEMFreeToMappedMemory(resolveBuffer);

    param = (SaveScreenshotMessage *) malloc(sizeof(SaveScreenshotMessage));
    if (!param) {
        goto error;
    }

    param->notificationHandle = screenshot;
    param->hasNotification = hasNotification;
    param->sourceBuffer       = (uint8_t *) colorBuffer.surface.image;
    param->width              = width;
    param->height             = height;
    param->pitch              = colorBuffer.surface.pitch;
    param->outputFormat       = outputFormat;
    param->convertRGBtoSRGB   = convertRGBToSRGB;
    param->quality            = quality;
    param->format             = colorBuffer.surface.format;
    param->scanTarget         = scanTarget;
    param->time               = time;
    param->uploadPair         = scanTarget == GX2_SCAN_TARGET_TV ? gTakeScreenshotTV.uploadPair : gTakeScreenshotDRC.uploadPair;

    param->timing = {};
    param->timing.gpuMs = gpuMs;
    param->timing.blueMs = blueMs;
    param->timing.request = scanTarget == GX2_SCAN_TARGET_TV ? gTakeScreenshotTV.requestedMs : gTakeScreenshotDRC.requestedMs;
    param->timing.copied = OSTicksToMilliseconds(OSGetSystemTime());
    // Publish SAVING before enqueue so a quick worker cannot lose READY.
    (scanTarget == GX2_SCAN_TARGET_TV ? gTakeScreenshotTV : gTakeScreenshotDRC).state = SCREENSHOT_STATE_SAVING;
    res = sendMessageToThread(param);
    if (!res) {
        free(param);
        goto error;
    }

    OSMemoryBarrier();
    return true;
error:
    DEBUG_FUNCTION_LINE_ERR("Taking screenshot failed");
    // Free the colorbuffer copy.
    if (colorBuffer.surface.image != nullptr) {
        MEMFreeToMappedMemory(colorBuffer.surface.image);
        colorBuffer.surface.image = nullptr;
    }

    auto errorText = string_format("\ue01e Saving screenshot of the %s failed", scanTarget == GX2_SCAN_TARGET_TV ? "TV" : "GamePad");
    if (!hasNotification) {
        NotificationModule_AddErrorNotification(errorText.c_str());
    } else if ((err = NotificationModule_UpdateDynamicNotificationText(screenshot, errorText.c_str())) != NOTIFICATION_MODULE_RESULT_SUCCESS ||
        (err = NotificationModule_UpdateDynamicNotificationBackgroundColor(screenshot, COLOR_RED)) != NOTIFICATION_MODULE_RESULT_SUCCESS ||
        (err = NotificationModule_FinishDynamicNotificationWithShake(screenshot, 2.0f, 0.5f)) != NOTIFICATION_MODULE_RESULT_SUCCESS) {
        DEBUG_FUNCTION_LINE_ERR("Failed to update notification: %s", NotificationModule_GetStatusStr(err));
    }

    OSMemoryBarrier();
    return false;
}
