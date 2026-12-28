#include "nano_admission.h"
#include "cave_trace.h"
#include "nano_lifecycle.h"
#include <coreinit/thread.h>
#include "nano_startup.h"
#include "common.h"
#include "runtime_options.h"
#include "retain_vars.hpp"
#include "screenshot_utils.h"
#include "thread.h"
#include "utils/logger.h"

#include <gx2/surface.h>

#include <wups.h>
#include "nano_metrics.h"

DECL_FUNCTION(void, GX2CopyColorBufferToScanBuffer, const GX2ColorBuffer *colorBuffer, GX2ScanTarget scan_target) {
    const bool measure=RuntimeOptions::asyncCapture();
    if (measure) {
        const auto t=NanoMetrics::now();
        NanoMetrics::enter(t);
        if (RuntimeOptions::isCaveTitle() && colorBuffer) {
            if(scan_target==GX2_SCAN_TARGET_TV) CaveTrace::tv.see(colorBuffer->surface);
            if(scan_target==GX2_SCAN_TARGET_DRC0) CaveTrace::pad.see(colorBuffer->surface);
        }
        if(colorBuffer && scan_target==GX2_SCAN_TARGET_TV) NanoStartup::mark(NanoStartup::tv,t);
        if(colorBuffer && scan_target==GX2_SCAN_TARGET_DRC0) {
            NanoStartup::mark(NanoStartup::pad,t);
            NanoAdmission::observe(colorBuffer->surface.width,colorBuffer->surface.height,t);
        }
    }
    if (gEnabled) {
        if (gCheckIfScreenRendered) {
            if (gTakeScreenshotTV.state == SCREENSHOT_STATE_REQUESTED && ++gReadySinceFramesTV > 5) {
                gTakeScreenshotTV.state = SCREENSHOT_STATE_READY;
                gReadySinceFramesTV     = 0;
            } else if (gTakeScreenshotDRC.state == SCREENSHOT_STATE_REQUESTED && ++gReadySinceFramesDRC > 5) {
                gTakeScreenshotDRC.state = SCREENSHOT_STATE_READY;
                gReadySinceFramesDRC     = 0;
            }
        }
        if (scan_target == GX2_SCAN_TARGET_TV && colorBuffer != nullptr && gTakeScreenshotTV.state == SCREENSHOT_STATE_REQUESTED) {
            gReadySinceFramesTV = 0;
            DEBUG_FUNCTION_LINE("Lets take a screenshot from TV.");
            if (!takeScreenshot((GX2ColorBuffer *) colorBuffer, scan_target, gTVSurfaceFormat, gOutputFormat, gQuality, gTakeScreenshotTV.time)) {
                gTakeScreenshotTV.state = SCREENSHOT_STATE_READY;
            }
        } else if (scan_target == GX2_SCAN_TARGET_DRC0 && colorBuffer != nullptr && gTakeScreenshotDRC.state == SCREENSHOT_STATE_REQUESTED) {
            gReadySinceFramesDRC = 0;
            DEBUG_FUNCTION_LINE("Lets take a screenshot from DRC.");
            if (!takeScreenshot((GX2ColorBuffer *) colorBuffer, scan_target, gDRCSurfaceFormat, gOutputFormat, gQuality, gTakeScreenshotDRC.time)) {
                gTakeScreenshotDRC.state = SCREENSHOT_STATE_READY;
            }
        }
    }

    const auto beginScan=measure?NanoMetrics::now():0;
    real_GX2CopyColorBufferToScanBuffer(colorBuffer, scan_target);
    if(measure){ NanoMetrics::peak(NanoMetrics::scan,NanoMetrics::now()-beginScan); NanoMetrics::leave(); }
}

DECL_FUNCTION(void, GX2SetTVBuffer, void *buffer, uint32_t buffer_size, int32_t tv_render_mode, GX2SurfaceFormat surface_format, GX2BufferingMode buffering_mode) {
    DEBUG_FUNCTION_LINE_VERBOSE("Set TV Buffer format to 0x%08X", surface_format);
    gTVSurfaceFormat = surface_format;

    return real_GX2SetTVBuffer(buffer, buffer_size, tv_render_mode, surface_format, buffering_mode);
}

DECL_FUNCTION(void, GX2SetDRCBuffer, void *buffer, uint32_t buffer_size, uint32_t drc_mode, GX2SurfaceFormat surface_format, GX2BufferingMode buffering_mode) {
    DEBUG_FUNCTION_LINE_VERBOSE("Set DRC Buffer format to 0x%08X", surface_format);
    gDRCSurfaceFormat = surface_format;

    return real_GX2SetDRCBuffer(buffer, buffer_size, drc_mode, surface_format, buffering_mode);
}

GX2ColorBuffer lastTVColorBuffer;
GX2ColorBuffer lastDRCColorBuffer;
DECL_FUNCTION(void, GX2GetCurrentScanBuffer, GX2ScanTarget scanTarget, GX2ColorBuffer *cb) {
    real_GX2GetCurrentScanBuffer(scanTarget, cb);
    if (!cb) return;
    if (scanTarget == GX2_SCAN_TARGET_TV) {
        memcpy(&lastTVColorBuffer, cb, sizeof(GX2ColorBuffer));
    } else {
        memcpy(&lastDRCColorBuffer, cb, sizeof(GX2ColorBuffer));
    }
}

DECL_FUNCTION(void, GX2MarkScanBufferCopied, GX2ScanTarget scan_target) {
    if (RuntimeOptions::isCaveTitle()){
        if(scan_target==GX2_SCAN_TARGET_TV) ++CaveTrace::tv.marks;
        if(scan_target==GX2_SCAN_TARGET_DRC0) ++CaveTrace::pad.marks;
    }
    if (gEnabled && !RuntimeOptions::asyncCapture()) {
        if (scan_target == GX2_SCAN_TARGET_TV && gTakeScreenshotTV.state == SCREENSHOT_STATE_REQUESTED) {
            DEBUG_FUNCTION_LINE("Lets take a screenshot from TV.");
            if (!takeScreenshot((GX2ColorBuffer *) &lastTVColorBuffer, scan_target, gTVSurfaceFormat, gOutputFormat, gQuality, gTakeScreenshotTV.time)) {
                gTakeScreenshotTV.state = SCREENSHOT_STATE_READY;
            }
        } else if (scan_target == GX2_SCAN_TARGET_DRC0 && gTakeScreenshotDRC.state == SCREENSHOT_STATE_REQUESTED) {
            DEBUG_FUNCTION_LINE("Lets take a screenshot from DRC.");
            if (!takeScreenshot((GX2ColorBuffer *) &lastDRCColorBuffer, scan_target, gDRCSurfaceFormat, gOutputFormat, gQuality, gTakeScreenshotDRC.time)) {
                gTakeScreenshotDRC.state = SCREENSHOT_STATE_READY;
            }
        }
    }

    real_GX2MarkScanBufferCopied(scan_target);
}

struct WUT_PACKED CCRCDCCallbackData {
    uint32_t attached;
    VPADChan chan;
    WUT_UNKNOWN_BYTES(6);
};

DECL_FUNCTION(void, __VPADBASEAttachCallback, CCRCDCCallbackData *data, void *context) {
    real___VPADBASEAttachCallback(data, context);

    if (data) {
        gBlockDRCScreenshots = !data->attached;
    }
}

WUPS_MUST_REPLACE(GX2MarkScanBufferCopied, WUPS_LOADER_LIBRARY_GX2, GX2MarkScanBufferCopied);
WUPS_MUST_REPLACE(GX2GetCurrentScanBuffer, WUPS_LOADER_LIBRARY_GX2, GX2GetCurrentScanBuffer);
WUPS_MUST_REPLACE(GX2CopyColorBufferToScanBuffer, WUPS_LOADER_LIBRARY_GX2, GX2CopyColorBufferToScanBuffer);
WUPS_MUST_REPLACE(GX2SetTVBuffer, WUPS_LOADER_LIBRARY_GX2, GX2SetTVBuffer);
WUPS_MUST_REPLACE(GX2SetDRCBuffer, WUPS_LOADER_LIBRARY_GX2, GX2SetDRCBuffer);
WUPS_MUST_REPLACE_PHYSICAL(__VPADBASEAttachCallback, (0x31000000 + 0x0200146c - 0x00EE0100), (0x0200146c - 0x00EE0100));

#include "tv_input.h"
#include <vpad/input.h>
#include <wups/button_combo/api.h>

namespace {
ScreenshotInput::TvPress tvKeys[2];
constexpr uint32_t gameplayMask =
    VPAD_BUTTON_A | VPAD_BUTTON_B | VPAD_BUTTON_X | VPAD_BUTTON_Y |
    VPAD_BUTTON_LEFT | VPAD_BUTTON_RIGHT | VPAD_BUTTON_UP | VPAD_BUTTON_DOWN |
    VPAD_BUTTON_L | VPAD_BUTTON_R | VPAD_BUTTON_ZL | VPAD_BUTTON_ZR |
    VPAD_BUTTON_PLUS | VPAD_BUTTON_MINUS | VPAD_BUTTON_STICK_L | VPAD_BUTTON_STICK_R;
}

DECL_FUNCTION(int32_t, VPADRead, VPADChan chan, VPADStatus *samples, uint32_t capacity, VPADReadError *error) {
    const int32_t result = real_VPADRead(chan, samples, capacity, error);
    if (!samples || !capacity || result <= 0 || (error && *error != VPAD_READ_SUCCESS) ||
        (chan != VPAD_CHAN_0 && chan != VPAD_CHAN_1)) return result;

    // Process oldest to newest, matching Aroma's handling of buffered samples.
    uint32_t count = static_cast<uint32_t>(result);
    if (count > capacity) count = capacity;
    if (count > 1 && VPADGetButtonProcMode(chan) != 1) count = 1;
    bool extra = false;
    while (count) {
        const auto &sample=samples[--count];
        if (chan==VPAD_CHAN_0 && (sample.trigger & VPAD_BUTTON_Y) && gEnabled &&
            RuntimeOptions::asyncCapture() && !ScreenshotInput::configuring.load())
            NanoStartup::mark(NanoStartup::player,NanoMetrics::now());
        extra |= tvKeys[chan].extra(sample.hold, VPAD_BUTTON_TV, gameplayMask);
    }
    if (extra && gEnabled && gButtonCombo == WUPS_BUTTON_COMBO_BUTTON_TV &&
        !ScreenshotInput::configuring.load() && !gButtonComboInstances.empty()) {
        WUPSButtonCombo_ComboStatus status{};
        if (WUPSButtonComboAPI_GetButtonComboStatus(gButtonComboHandle, &status) == WUPS_BUTTON_COMBO_ERROR_SUCCESS &&
            status == WUPS_BUTTON_COMBO_COMBO_STATUS_VALID) RequestScreenshot();
    }
    return result;
}
WUPS_MUST_REPLACE(VPADRead, WUPS_LOADER_LIBRARY_VPAD, VPADRead);

#include "frame_trace.h"
#include "runtime_options.h"
#include "discord.h"
#include <gx2/swap.h>
DECL_FUNCTION(void, GX2SwapScanBuffers) {
    const bool measure=RuntimeOptions::asyncCapture();
    if(measure){
        const auto t=NanoMetrics::now();
        if (RuntimeOptions::isNanoTitle() && NanoStartup::swap.load(std::memory_order_relaxed)==NanoStartup::missing)
            NanoLife::firstSwap(OSGetCurrentThread());
        NanoStartup::mark(NanoStartup::swap,t);
        NanoMetrics::enter(t);
        NanoAdmission::swapAt(t,RuntimeOptions::isCaveTitle()?50u:32u);
        if(RuntimeOptions::isCaveTitle()){
            CaveTrace::tv.expire(gTakeScreenshotTV,SCREENSHOT_STATE_REQUESTED,SCREENSHOT_STATE_READY,t);
            CaveTrace::pad.expire(gTakeScreenshotDRC,SCREENSHOT_STATE_REQUESTED,SCREENSHOT_STATE_READY,t);
        }
        pollNanoCapture();
    }
    if (gEnabled) {
        const auto now = static_cast<uint32_t>(OSTicksToMilliseconds(OSGetSystemTime()));
        RuntimeOptions::cadence.sample(now);
        checkSDWarmup(now);
        if ((RuntimeOptions::asyncCapture() || Discord::enabled()) && RuntimeOptions::logging()) FrameTrace::record(now);
    }
    const auto beginSwap=measure?NanoMetrics::now():0;
    real_GX2SwapScanBuffers();
    if(measure){ NanoMetrics::peak(NanoMetrics::swap,NanoMetrics::now()-beginSwap); NanoMetrics::leave(); }
}
WUPS_MUST_REPLACE(GX2SwapScanBuffers, WUPS_LOADER_LIBRARY_GX2, GX2SwapScanBuffers);
