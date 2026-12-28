#include "nano_log.h"
#include "nano_async.h"
#include "frame_trace.h"
#include "sd_warmup.h"
#include "discord.h"
#include "runtime_options.h"
#include "thread.h"
#include "retain_vars.hpp"
#include "screenshot_utils.h"
#include "utils/StringTools.h"
#include "utils/logger.h"

#include <memory/mappedmemory.h>

#include <coreinit/cache.h>
#include <coreinit/title.h>

#include <malloc.h>
#include "nano_pool.h"

FSIOThreadData gThreadData;
std::atomic<bool> gThreadsRunning{false};

static bool getPath(GX2ScanTarget scanTarget, ImageOutputFormatEnum outputFormat, std::string &path, OSCalendarTime &output) {
    std::string buffer = string_format("%s%016llX", WIIU_SCREENSHOT_PATH, OSGetTitleID());
    if (!gShortNameEn.empty()) {
        buffer += string_format(" (%s)", gShortNameEn.c_str());
    }
    buffer += string_format("/%04d-%02d-%02d/", output.tm_year, output.tm_mon + 1, output.tm_mday);

    path += string_format("%s%04d-%02d-%02d_%02d.%02d.%02d.%03d_",
                          buffer.c_str(), output.tm_year, output.tm_mon + 1,
                          output.tm_mday, output.tm_hour, output.tm_min, output.tm_sec, output.tm_msec);

    if (scanTarget == GX2_SCAN_TARGET_DRC) {
        path += "DRC";
    } else if (scanTarget == GX2_SCAN_TARGET_TV) {
        path += "TV";
    } else if (scanTarget == GX2_SCAN_TARGET_DRC1) {
        path += "DRC2";
    } else {
        DEBUG_FUNCTION_LINE_ERR("Invalid scanTarget %d", scanTarget);
        return false;
    }

    switch (outputFormat) {
        case IMAGE_OUTPUT_FORMAT_JPEG:
            path += ".jpg";
            break;
        case IMAGE_OUTPUT_FORMAT_PNG:
            path += ".png";
            break;
        case IMAGE_OUTPUT_FORMAT_BMP:
            path += ".bmp";
            break;
        default:
            DEBUG_FUNCTION_LINE_WARN("Invalid output format, use jpeg instead");
            path += ".jpg";
            break;
    }
    return true;
}

namespace {
int64_t fsNow() { return OSTicksToMilliseconds(OSGetSystemTime()); }

struct Frame {
    SaveScreenshotMessage *m;
    std::string path{};
    gdImagePtr image = nullptr;
    Discord::UploadImage jpeg{};
    bool triedJpeg=false;
    Discord::Item pending{};

    bool tv() const { return m->scanTarget == GX2_SCAN_TARGET_TV; }
    void recycle() {
        if (RuntimeOptions::asyncCapture()) NanoPool::get(tv()).prepare(m->sourceBuffer);
        else if (m->sourceBuffer) MEMFreeToMappedMemory(m->sourceBuffer);
        m->sourceBuffer=nullptr;
    }
    bool prepare() {
        m->timing.saving = fsNow();
        m->timing.width=m->width;
        m->timing.height=m->height;
        if (RuntimeOptions::asyncCapture()) {
            const auto &tm=m->time;
            std::snprintf(m->timing.captureClock,sizeof(m->timing.captureClock),"%02u.%02u.%02u.%03u",
                unsigned(tm.tm_hour)%24,unsigned(tm.tm_min)%60,unsigned(tm.tm_sec)%60,unsigned(tm.tm_msec)%1000);
            if (m->timing.nanoDrop) return false;
            if (!NanoAsync::overwritten(reinterpret_cast<const uint32_t *>(m->sourceBuffer),m->width,m->height,m->pitch)) {
                m->timing.nanoDrop="unchanged_pixels";
                return false;
            }
        }
        path.clear();
        if (!getPath(m->scanTarget,m->outputFormat,path,m->time)) return false;
        image = preparePicture(m->sourceBuffer,m->width,m->height,m->pitch,m->format,
                               m->outputFormat,m->convertRGBtoSRGB,m->timing);
        if (!image) return false;
        // GD owns a complete RGB copy. Release the mapped GPU copy immediately.
        recycle();
        if (m->outputFormat == IMAGE_OUTPUT_FORMAT_PNG && Discord::earlyUpload()) {
            triedJpeg = true;
            prepareJpeg(image,jpeg);
            if (jpeg.data) pending = Discord::enqueue(path,tv(),m->uploadPair,m->timing,jpeg,true);
        }
        return true;
    }

    void finish() {
        auto &t = m->timing;
        const bool ok = image && writePicture(path,image,m->width,m->height,m->outputFormat,m->quality,t);
        t.saveDone = fsNow();
        if (ok && !pending && !triedJpeg &&
            m->outputFormat == IMAGE_OUTPUT_FORMAT_PNG && Discord::wantsJpeg()) {
            prepareJpeg(image,jpeg);
        }
        if (image) gdImageDestroy(image);
        if (m->sourceBuffer || t.nanoDrop) recycle();
        const auto start = fsNow();
        const char *screen = tv() ? "TV" : "GamePad";
        const auto text = string_format(ok ? "\ue01e %s screenshot saved to SD." :
                                            "\ue01e %s screenshot SD save failed.",screen);
        const auto handle = m->notificationHandle;
        if (m->hasNotification) {
            NotificationModule_UpdateDynamicNotificationText(handle,text.c_str());
            if (ok) {
                NotificationModule_FinishDynamicNotification(handle,RuntimeOptions::cadence.successSeconds());
            } else {
                NotificationModule_UpdateDynamicNotificationBackgroundColor(handle,COLOR_RED);
                NotificationModule_FinishDynamicNotificationWithShake(handle,2.0f,0.5f);
            }
        } else if (RuntimeOptions::asyncCapture()) {
            if (ok) NotificationModule_AddInfoNotification(text.c_str());
            else if (t.nanoDrop) NotificationModule_AddErrorNotification(tv()?"TV copy discarded.":"GamePad copy discarded.");
            else NotificationModule_AddErrorNotification(text.c_str());
        } else if (!ok) {
            NotificationModule_AddErrorNotification(text.c_str());
        }
        t.saveNoticeMs = fsNow()-start;
        if (pending) {
            pending->publish(t,ok);
            pending.reset();
        } else if (ok) {
            // File uploads start only after a successful close. Queue pressure
            // on the early path gets a single retry using the retained JPEG.
            Discord::enqueue(path,tv(),m->uploadPair,t,jpeg,false);
        }
        if (RuntimeOptions::asyncCapture() && RuntimeOptions::logging() && !t.uploadQueued) {
            NanoLogGuard lock(true);
            const auto trace=FrameTrace::read(uint32_t(t.request),uint32_t(t.saveDone),uint32_t(fsNow()));
            if (FILE *f=std::fopen(RuntimeOptions::captureLog(),"a")) {
                std::fprintf(f,"pair=%u screen=%s build=%s upload=%s capture_clock=%s sd_ok=%d result=%s request_ms=%lld submit_ms=%u async_ms=%lld checks=%u capture_ms=%lld sd_done_ms=%lld png_bytes=%u width=%u height=%u base_peak_ms=%u peak_ms=%u over25=%u prep_ms=%u layout_ms=%u cpu_inv_ms=%u copy_ms=%u gpu_inv_ms=%u stamp_ms=%u poll_sub_max_ms=%u poll_ret_max_ms=%u readback_ms=%u scan_max_ms=%u swap_max_ms=%u outside_max_ms=%u retired_at_decision=%d\n",
                    unsigned(m->uploadPair),screen,"071",Discord::enabled()?"not_queued":"off",t.captureClock,int(ok),t.nanoDrop?t.nanoDrop:(ok?"saved":"save_error"),
                    (long long)t.request,t.nanoSubmitMs,(long long)t.gpuMs,t.nanoChecks,
                    (long long)(t.copied-t.request),(long long)(t.saveDone-t.request),unsigned(t.pngBytes),
                    unsigned(t.width),unsigned(t.height),unsigned(trace.before.peak),unsigned(trace.during.peak),unsigned(trace.during.over25),
                    t.prepMs,t.layoutMs,t.cpuInvMs,t.copyMs,t.gpuInvMs,t.stampMs,t.submittedMs,t.retiredMs,
                    t.readbackMs,t.scanMs,t.swapMs,t.gapMs,int(t.targetReached));
                std::fclose(f);
            } else NotificationModule_AddErrorNotification("Log unavailable.");
        }
        // Do not wait for the overlay's frame-driven fade-out callback.
        markSaveComplete(m->scanTarget);
        free(m);
        m = nullptr;
    }
};
}

template<typename Arg>
static int32_t fsIOThreadCallback([[maybe_unused]] int argc, Arg argv) {
    if (RuntimeOptions::asyncCapture()) NanoPool::prepareBoth();
    auto *magic = ((FSIOThreadData *) argv);
    OSMessage recv{};
    bool buffered = false;
    while (buffered || OSReceiveMessage(&magic->queue,&recv,OS_MESSAGE_FLAGS_BLOCKING)) {
        buffered = false;
        if (recv.args[0] == FS_IO_QUEUE_COMMAND_STOP) break;
        if (recv.args[0] == SDWarmup::command) {
            SDWarmup::run(fsNow,"fs:/vol/external01/wiiu/screenshot-discord/");
            continue;
        }
        if (recv.args[0] != FS_IO_QUEUE_COMMAND_PROCESS_FS_COMMAND) continue;
        Frame a{static_cast<SaveScreenshotMessage *>(recv.message)};
        a.prepare();
        // Never wait for a partner. If both captures are already available,
        // give both JPEGs to the network before a slow first SD write.
        if (a.pending && a.m->uploadPair &&
            OSReceiveMessage(&magic->queue,&recv,OS_MESSAGE_FLAGS_NONE)) {
            buffered = true;
            if (recv.args[0] == FS_IO_QUEUE_COMMAND_PROCESS_FS_COMMAND) {
                auto *next = static_cast<SaveScreenshotMessage *>(recv.message);
                if (next->uploadPair==a.m->uploadPair && next->scanTarget!=a.m->scanTarget &&
                    next->outputFormat==IMAGE_OUTPUT_FORMAT_PNG) {
                    Frame b{next};
                    if (b.prepare()) {
                        buffered = false;
                        if (a.tv()) { a.finish(); b.finish(); }
                        else { b.finish(); a.finish(); }
                        continue;
                    }
                    // If the second RGB allocation failed, keep the original
                    // message and try again after the first image is freed.
                }
            }
        }
        a.finish();
    }
    return 0;
}

bool sendMessageToThread(SaveScreenshotMessage *param) {
    auto *curThread = &gThreadData;
    if (curThread->setup) {
        OSMessage send;
        send.message = param;
        send.args[0] = FS_IO_QUEUE_COMMAND_PROCESS_FS_COMMAND;
        OSMemoryBarrier();
        return OSSendMessage(&curThread->queue, &send, OS_MESSAGE_FLAGS_NONE);
    } else {
        DEBUG_FUNCTION_LINE_ERR("Thread not setup");
    }
    return false;
}

void checkSDWarmup(uint32_t now) {
    if (!SDWarmup::pending.due(now)) return;
    WorkerGate::Lease lease(captureGate);
    if (!lease) return;
    OSMessage msg{};
    msg.args[0]=SDWarmup::command;
    if (!OSSendMessage(&gThreadData.queue,&msg,OS_MESSAGE_FLAGS_NONE))
        SDWarmup::pending.cancel();
}

void startFSIOThreads() {
    auto stackSize = 64 * 1024;

    auto *threadData = &gThreadData;
    memset(threadData, 0, sizeof(*threadData));
    threadData->setup  = false;
    OSInitMessageQueue(&threadData->queue,threadData->messages,
                       sizeof(threadData->messages)/sizeof(threadData->messages[0]));
    threadData->thread = (OSThread *) memalign(8, sizeof(OSThread));
    if (!threadData->thread) {
        DEBUG_FUNCTION_LINE_ERR("Failed to allocate threadData");
        NotificationModule_AddErrorNotification("Screenshot plugin worker unavailable.");
        return;
    }
    threadData->stack = (uint8_t *) memalign(0x20, stackSize);
    if (!threadData->stack) {
        free(threadData->thread);
        DEBUG_FUNCTION_LINE_ERR("Failed to allocate threadData stack");
        threadData->thread = nullptr;
        NotificationModule_AddErrorNotification("Screenshot plugin is out of memory.");
        return;
    }

    OSMemoryBarrier();

    if (!OSCreateThread(threadData->thread, &fsIOThreadCallback, 1, (char *) threadData, static_cast<uint8_t *>(threadData->stack) + stackSize, stackSize, 31, OS_THREAD_ATTRIB_AFFINITY_ANY)) {
        free(threadData->thread);
        free(threadData->stack);
        threadData->setup = false;
        DEBUG_FUNCTION_LINE_ERR("failed to create threadData");
        threadData->thread = nullptr;
        threadData->stack = nullptr;
        NotificationModule_AddErrorNotification("Screenshot plugin could not start its save worker.");
        return;
    }

    strncpy(threadData->threadName, "ScreenshotPlugin IO Thread", sizeof(threadData->threadName) - 1);
    OSSetThreadName(threadData->thread, threadData->threadName);
    OSResumeThread(threadData->thread);
    threadData->setup = true;
    captureGate.open();

    gThreadsRunning = true;
    OSMemoryBarrier();
}

void stopFSIOThreads() {
    if (!gThreadsRunning) {
        return;
    }
    auto *thread = &gThreadData;
    if (!thread->setup) {
        return;
    }
    gThreadsRunning.store(false);
    captureGate.close();
    while (captureGate.busy()) OSSleepTicks(OSMillisecondsToTicks(1));
    thread->setup = false;
    OSMemoryBarrier();
    OSMessage message{};
    message.args[0] = FS_IO_QUEUE_COMMAND_STOP;
    OSSendMessage(&thread->queue, &message, OS_MESSAGE_FLAGS_BLOCKING);

    if (!OSSetThreadPriority(thread->thread, 0)) {
        DEBUG_FUNCTION_LINE_ERR("Failed to boost priority, the game might softlock");
    } else {
        DEBUG_FUNCTION_LINE_VERBOSE("Set priority to 0!");
    }
    if (OSIsThreadSuspended(thread->thread)) {
        OSResumeThread(thread->thread);
    }

    OSJoinThread(thread->thread, nullptr);
    if (thread->stack) {
        free(thread->stack);
        thread->stack = nullptr;
    }
    if (thread->thread) {
        free(thread->thread);
        thread->thread = nullptr;
    }


}