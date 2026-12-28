#include "nano_log.h"
#include "nano_lifecycle.h"
#include "sd_warmup.h"
#include "discord.h"
#include "direct.h"
#include "frame_trace.h"
#include "runtime_options.h"
#include "upload_order.h"
#include "thread.h"
#include "utils/logger.h"
#include <cstdlib>
#include <algorithm>
#include <cstring>
#include <malloc.h>
#include <new>
#include <cerrno>
#include <sys/socket.h>
#include <unistd.h>
#include <nsysnet/_socket.h>

namespace Discord {
namespace {
std::atomic<bool> sharing{false};
Endpoint endpoint;
OSMessageQueue queue;
OSMessage slots[4];
OSThread *worker = nullptr;
void *stack = nullptr;
std::atomic<bool> stopping{true};
constexpr int stackSize = 128 * 1024;
#define DISCORD_DIR "fs:/vol/external01/wiiu/screenshot-discord/"

void logStatus(int status, const Job &job, const Metrics &m, int64_t begin, int64_t finish, int gap, bool green, int64_t greenMs) {
    if (!RuntimeOptions::logging()) return;
    const auto &t=job.time;
    const auto trace = FrameTrace::read(t.request, std::max(t.saveDone,finish), OSTicksToMilliseconds(OSGetSystemTime()), &t);
    auto ms=[](int64_t delta) { return delta>0 ? unsigned(delta) : 0u; };
    NanoLogGuard lock(RuntimeOptions::asyncCapture());
    if (FILE *f=fopen(RuntimeOptions::asyncCapture() ? RuntimeOptions::captureLog() : DISCORD_DIR "debug-v04.log", "a")) {
        fprintf(f, "pair=%u screen=%s status=%d mode=%s bytes=%ld reuse=%d kept=%d stale=%d "
                   "capture_ms=%u fs_wait_ms=%u pixels_ms=%u encode_sd_ms=%u queue_ms=%u pause_ms=%d "
                   "seed_ms=%u dns_ms=%u roots_ms=%u tcp_ms=%u tls_ms=%u send_ms=%u reply_ms=%u "
                   "network_job_ms=%u total_ms=%u stack_sample_B=%u "
                   "new_dir=%d dir_ms=%u open_ms=%u buffer_ms=%u encode_write_ms=%u close_ms=%u finish_ms=%u ram_jpeg=%d jpeg_ms=%u "
                   "green=%d green_call_ms=%u blue_call_ms=%u save_finish_ms=%u gpu_wait_ms=%u "
                   "base_n=%u base_peak_ms=%u swaps=%u peak_ms=%u peak_at_ms=%u over25=%u post_n=%u post_peak_ms=%u "
                   "build=071 base_over25=%u png_bytes=%u png_start_ms=%u png_end_ms=%u png_work_ms=%u "
                   "write_count=%u write_ms=%u max_write_ms=%u max_write_at_ms=%u flush_ms=%u rests=%u rest_ms=%u "
                   "io_n=%u io_peak_ms=%u io_over25=%u other_n=%u other_peak_ms=%u other_over25=%u "
                   "block_bytes=%u slow_write_index=%u w1_ms=%u w2_ms=%u w3_ms=%u w4_ms=%u "
                   "w5_ms=%u w6_ms=%u w7_ms=%u w8_ms=%u "
                   "convert_start_ms=%u convert_ms=%u convert_n=%u convert_peak_ms=%u convert_peak_at_ms=%u convert_over25=%u "
                   "early=%d sd_ok=%d upload_start_ms=%u sd_start_ms=%u sd_done_ms=%u "
                   "overlap_ms=%u accepted_before_save=%d both_done_ms=%u body_start_ms=%u body_overlap_ms=%u ",
                unsigned(job.pair), job.tv ? "TV" : "GamePad", status, endpoint.forward ? "forward" : "direct",
                m.bytes, int(m.reused), int(m.kept), int(m.stale),
                ms(t.copied-t.request), ms(t.saving-t.copied), ms(t.convertEnd-t.saving),
                ms(t.saveDone-t.encoding), ms(begin-t.queued), gap,
                ms(m.seed), ms(m.dns), ms(m.roots), ms(m.tcp), ms(m.tls), ms(m.send), ms(m.response),
                ms(finish-begin), ms(finish-t.request), m.stackSample,
                int(t.newDir), ms(t.dirMs), ms(t.opened-t.encoding-t.dirMs), ms(t.buffered-t.opened),
                ms(t.encoded-t.buffered), ms(t.closed-t.encoded), ms(t.saveDone-t.closed),
                int(job.jpeg.size>0), ms(job.jpeg.encodeMs),
                int(green), ms(greenMs), ms(t.blueMs), ms(t.saveNoticeMs), ms(t.gpuMs),
                unsigned(trace.before.samples), unsigned(trace.before.peak), unsigned(trace.during.samples),
                unsigned(trace.during.peak), unsigned(trace.during.at), unsigned(trace.during.over25),
                unsigned(trace.after.samples), unsigned(trace.after.peak), unsigned(trace.before.over25),
                unsigned(t.pngBytes), ms(t.buffered-t.request), ms(t.encoded-t.request),
                t.pngBytes ? ms(t.encoded-t.buffered-t.writeMs-t.restMs-t.flushMs) : 0u,
                unsigned(t.writes), ms(t.writeMs), ms(t.longestWriteMs), ms(t.longestWriteAt),
                ms(t.flushMs), unsigned(t.rests), ms(t.restMs),
                unsigned(trace.withWrite.samples), unsigned(trace.withWrite.peak), unsigned(trace.withWrite.over25),
                unsigned(trace.withoutWrite.samples), unsigned(trace.withoutWrite.peak), unsigned(trace.withoutWrite.over25),
                t.pngBytes ? unsigned(t.blockBytes) : 0u, unsigned(t.slowestIndex),
                unsigned(t.writeDuration(0)), unsigned(t.writeDuration(1)), unsigned(t.writeDuration(2)), unsigned(t.writeDuration(3)),
                unsigned(t.writeDuration(4)), unsigned(t.writeDuration(5)), unsigned(t.writeDuration(6)), unsigned(t.writeDuration(7)),
                ms(t.convertBegin-t.request), ms(t.convertEnd-t.convertBegin), unsigned(trace.converting.samples),
                unsigned(trace.converting.peak), unsigned(trace.converting.at), unsigned(trace.converting.over25),
                int(job.early), int(job.saved), ms(begin-t.request), ms(t.encoding-t.request),
                ms(t.saveDone-t.request), ms(std::min(finish,t.closed)-std::max(begin,t.encoding)),
                int(green && job.saved && finish<t.closed), ms(std::max(finish,t.saveDone)-t.request),
                ms(m.bodyBegin-t.request), ms(std::min(m.bodyEnd,t.closed)-std::max(m.bodyBegin,t.encoding)));
        fprintf(f, "open_first_ms=%u open_errno=%d open_retry_ms=%u retry_errno=%d "
                   "seed_start_ms=%u seed_open_ms=%u seed_read_ms=%u seed_prepare_ms=%u "
                   "seed_seek_ms=%u seed_write_ms=%u seed_flush_ms=%u seed_close_ms=%u",
                ms(t.firstOpenMs),t.openError,ms(t.retryOpenMs),t.retryError,
                ms(m.seedStart-t.request),ms(m.seedOpen),ms(m.seedRead),ms(m.seedPrepare),
                ms(m.seedSeek),ms(m.seedWrite),ms(m.seedFlush),ms(m.seedClose));
        const char *levels[] = {"day","title","screenshots","wiiu"};
        for (unsigned i=0; i<4; ++i) {
            const auto &step = t.folders[i];
            if (!step.attempted) break;
            const char *name = levels[i];
            fprintf(f," %s_mkdir_ms=%u %s_errno=%d",name,ms(step.makeMs),name,step.error);
            if (step.checked) fprintf(f," %s_parent_stat_ms=%u",name,ms(step.statMs));
            if (step.retried) fprintf(f," %s_retry_ms=%u %s_retry_errno=%d",name,ms(step.retryMs),name,step.retryError);
        }
        if (RuntimeOptions::asyncCapture()) {
            const auto net=FrameTrace::read(begin,finish,finish);
            const char *stage=status>0?"http":status==DNS?"dns":status==Connect?"tcp":
                status==TLS?"tls":status==Send?"send":status==Response?"reply":
                status==Seed?"seed":status==Trust?"trust":status==File?"file":"other";
            fprintf(f," probe=%s upload=queued stage=%s dns_attempts=%d dns_rc=%d dns_errno=%d"
                      " socket_errno=%d tls_rc=%d verify=%u net_n=%u net_peak_ms=%u net_over25=%u"
                      " submit_ms=%u async_ms=%u checks=%u prep_ms=%u layout_ms=%u cpu_inv_ms=%u copy_ms=%u gpu_inv_ms=%u"
                      " stamp_ms=%u poll_sub_max_ms=%u poll_ret_max_ms=%u readback_ms=%u scan_max_ms=%u swap_max_ms=%u outside_max_ms=%u retired_at_decision=%d",
                    "071",stage,m.dnsAttempts,m.dnsRc,m.dnsErr,
                    m.socketError,m.tlsRc,m.verify,unsigned(net.during.samples),unsigned(net.during.peak),unsigned(net.during.over25),
                    t.nanoSubmitMs,ms(t.gpuMs),t.nanoChecks,t.prepMs,t.layoutMs,t.cpuInvMs,t.copyMs,t.gpuInvMs,
                    t.stampMs,t.submittedMs,t.retiredMs,t.readbackMs,t.scanMs,t.swapMs,t.gapMs,int(t.targetReached));
            fprintf(f," capture_clock=%s ",t.captureClock);
            fprintf(f," pre_socket=%d pre_errno=%d pre_native=%d reinit=%d post_socket=%d post_errno=%d post_native=%d restore_ms=%lld",
                    m.beforeSocket,m.beforeErr,m.beforeNative,m.reinit,m.afterSocket,m.afterErr,m.afterNative,(long long)m.restoreMs);
            fprintf(f," after_dns_socket=%d after_dns_errno=%d after_dns_native=%d after_dns_close=%d after_dns_ms=%lld",
                    m.probeSocket,m.probeErr,m.probeNative,m.probeClose,(long long)m.probeMs);
        }
        fprintf(f," title_id=%016llX game=%s width=%u height=%u request_ms=%lld\n",
                (unsigned long long)RuntimeOptions::titleId,RuntimeOptions::game.c_str(),
                unsigned(t.width),unsigned(t.height),(long long)t.request);
        fclose(f);
    }
}

int64_t milliseconds() { return OSTicksToMilliseconds(OSGetSystemTime()); }

// The uploader owns this bounded list. Logging waits for the SD result,
// but a second HTTP request and its green notification never wait for it.
struct PendingLog {
    Item job{};
    Metrics metrics{};
    int64_t begin=0, finish=0, callMs=0;
    int status=0, gap=0;
    bool green=false;
};
PendingLog logs[4];
bool flushReports() {
    bool pending = false;
    for (auto &r : logs) {
        if (!r.job) continue;
        if (!RuntimeOptions::logging()) { r.job.reset(); continue; }
        if (!r.job->ready()) { pending=true; continue; }
        logStatus(r.status,*r.job,r.metrics,r.begin,r.finish,r.gap,r.green,r.callMs);
        r.job.reset();
    }
    return pending;
}
void report(int status, Job &job, const Metrics &metrics, int64_t begin, int64_t finish, int gap, bool green, int64_t callMs) {
    if (!RuntimeOptions::logging()) return;
    if (job.ready()) {
        logStatus(status,job,metrics,begin,finish,gap,green,callMs);
        return;
    }
    flushReports();
    for (auto &r : logs) {
        if (r.job) continue;
        r = PendingLog{retain(job),metrics,begin,finish,callMs,status,gap,green};
        return;
    }
    DEBUG_FUNCTION_LINE_ERR("No room for pending screenshot diagnostic");
}

// Only on the uploader thread. Never bind or connect either test socket.
static int localCheck(int &err,int &native) {
    errno=0;
    const int fd=socket(AF_INET,SOCK_STREAM,0);
    if(fd<0) {
        err=errno;
        native=RPLWRAP(socketlasterr)();
        return 0;
    }
    if(close(fd)!=0) {err=errno;return -2;}
    return 1;
}

// Run on the uploader, never in the game hook. A completed finish is
// evidence to check local socket availability, not permission to reinit.
// A DNS failure or an unavailable leaderboard alone cannot trigger this.
static void checkAfterCleanup(Metrics &m,bool &checked) {
    if(checked || !RuntimeOptions::isNanoTitle() || stopping.load() || !enabled()) return;
    const auto token=NanoLife::cleanupToken();
    if(!token) return;
    checked=true;
    const auto begin=milliseconds();
    const int saved=errno;
    m.beforeSocket=localCheck(m.beforeErr,m.beforeNative);
    // Require the same cleanup event and both error indicators before touching
    // shared library state. No finish call or attempt to force an AC connection.
    if(m.beforeSocket==0 && m.beforeErr==EBUSY && m.beforeNative==43 &&
       !stopping.load() && enabled() && NanoLife::cleanupToken()==token) {
        m.reinit=1;
        socket_lib_init();
        m.afterSocket=localCheck(m.afterErr,m.afterNative);
    }
    m.restoreMs=milliseconds()-begin;
    errno=saved;
}

bool sendOne(Job &job, PairConnection &connection, int gap,bool &checked) {
    if (stopping.load() || !enabled()) return false;
    auto begin = milliseconds();
    Metrics metrics{};
    metrics.stackTop = reinterpret_cast<uintptr_t>(stack) + stackSize;
    const auto *memory = static_cast<const char *>(job.jpeg.data.get());
    FILE *file = memory ? nullptr : fopen(job.path.c_str(), "rb");
    const char *ext = strrchr(job.path.c_str(), '.');
    if(memory || file) checkAfterCleanup(metrics,checked);
    if(stopping.load() || !enabled()) {
        if(file) fclose(file);
        return false;
    }
    int status = upload(endpoint, file, memory ? "jpg" : (ext ? ext+1 : nullptr), job.tv, stopping,
                        milliseconds, DISCORD_DIR "seed.bin", &connection, job.tv && job.pair, &metrics, memory, job.jpeg.size);
    // Only after the upload has already failed. Never connect or retry.
    if(status==DNS && RuntimeOptions::logging() && RuntimeOptions::isNanoTitle() && !stopping.load() && enabled()) {
        const int saved=errno;
        const auto probeStart=milliseconds();
        errno=0;
        const int fd=socket(AF_INET,SOCK_STREAM,0);
        metrics.probeSocket=fd>=0;
        if(fd<0) {
            metrics.probeErr=errno;
            metrics.probeNative=RPLWRAP(socketlasterr)();
        } else {
            metrics.probeClose=close(fd)==0 ? 0 : errno;
        }
        metrics.probeMs=milliseconds()-probeStart;
        errno=saved;
    }
    if (file) fclose(file);
    // Neither partner matching nor a deferred timing report needs the payload.
    job.jpeg.data.reset();
    if (stopping.load() || !enabled()) return false;
    const auto finish = milliseconds();
    if (status >= 200 && status < 300) {
        // Per-message colors keep the standard capture and error notifications intact.
        constexpr NMColor white{255, 255, 255, 255};
        constexpr NMColor green{15, 122, 62, 255};
        const char *message = endpoint.forward ?
                              (job.tv ? "ScreenUploader accepted TV" : "ScreenUploader accepted GamePad") :
                              (job.tv ? "TV sent to Discord" : "GamePad sent to Discord");
        NotificationModule_AddInfoNotificationEx(message, RuntimeOptions::cadence.successSeconds(), white, green, nullptr, nullptr, false);
        const auto callMs = milliseconds() - finish;
        // Keep the short observation window after the second upload.
        if (RuntimeOptions::logging() && job.pair && !job.tv) {
            for (int i=0; i<35 && !stopping.load(); ++i) OSSleepTicks(OSMillisecondsToTicks(10));
        }
        report(status, job, metrics, begin, finish, gap, true, callMs);
        return true;
    }

    char message[96];
    snprintf(message, sizeof(message), "%s upload failed (%d).", job.tv ? "TV" : "GamePad", status);
    NotificationModule_AddErrorNotification(message);
    report(status, job, metrics, begin, finish, gap, false, 0);
    return false;
}

template<typename Arg>
int32_t run(int, Arg) {
    OSMessage msg{};
    UploadOrder order;
    PairConnection connection;
    int64_t acceptedAt = 0;
    int paused = 0;
    bool checked=false;
    auto send = [&](Job &job) {
        bool ok = sendOne(job, connection, paused,checked);
        if (job.tv && ok) acceptedAt = milliseconds();
        paused = 0;
        return ok;
    };
    auto pause = [&]() {
        if (!endpoint.forward) return;
        const auto before = milliseconds();
        while (!stopping.load() && enabled() && milliseconds() - acceptedAt < endpoint.gap)
            OSSleepTicks(OSMillisecondsToTicks(10));
        paused = int(milliseconds()-before);
    };
    int64_t deadline = 0;
    for (;;) {
        const bool pending = flushReports();
        if (!order.empty()) {
            if (!deadline) deadline = milliseconds() + 5000;
            // A GamePad may arrive first while TV needs the saved-file fallback.
            if (order.saveInProgress()) deadline = milliseconds() + 5000;
            if (order.dispatch(stopping.load() || !enabled() || milliseconds() >= deadline,
                               send, pause)) {
                connection.clear();
                deadline = 0;
                continue;
            }
        }
        auto flags = order.empty() && !pending ? OS_MESSAGE_FLAGS_BLOCKING : OS_MESSAGE_FLAGS_NONE;
        if (!OSReceiveMessage(&queue, &msg, flags)) {
            OSSleepTicks(OSMillisecondsToTicks(20));
            continue;
        }
        if (!msg.message) break;
        order.push(Item(static_cast<Job *>(msg.message)));
    }
    flushReports();
    for (auto &r : logs) r.job.reset();
    return 0;
}
}

bool wantsJpeg() { return enabled() && worker && !stopping.load() && endpoint.jpegUploads; }
bool earlyUpload() { return wantsJpeg() && endpoint.early; }
bool enabled() { return sharing.load(); }
unsigned warmupDelay() {
    if (RuntimeOptions::asyncCapture()) return 0;
    return enabled() && worker && !stopping.load()
        ? RuntimeOptions::delayFor(endpoint.warmup,endpoint.warmupSeconds) : 0;
}
void requestStop() { stopping.store(true); }
void setEnabled(bool value) {
    if (!value) SDWarmup::pending.cancel();
    sharing.store(value);
}

void start() {
    if (worker) return;
    RuntimeOptions::fileLogging.store(false);
    FILE *file = fopen(DISCORD_DIR "config.ini", "rb");
    if (!file) return;
    bool configured = endpoint.load(file);
    fclose(file);
    if (!configured) { endpoint = {}; return; }
    RuntimeOptions::fileLogging.store(endpoint.log);
    OSInitMessageQueue(&queue, slots, 4);
    worker = static_cast<OSThread *>(memalign(32, sizeof(OSThread)));
    stack = memalign(32, stackSize);
    if (!worker || !stack || !OSCreateThread(worker, run, 0, nullptr, static_cast<char *>(stack) + stackSize,
                                            stackSize, 31, OS_THREAD_ATTRIB_AFFINITY_ANY)) {
        free(worker);
        free(stack);
        worker = nullptr;
        stack = nullptr;
        endpoint = {};
        RuntimeOptions::fileLogging.store(false);
        return;
    }
    stopping.store(false);
    OSSetThreadName(worker, "Screenshot Discord");
    OSResumeThread(worker);
}

Item enqueue(const std::string &path, bool tv, uint32_t pair, CaptureTiming &time, UploadImage &jpeg, bool early) {
    if (!enabled()) return {};
    if (!worker) {
        if (!early) NotificationModule_AddErrorNotification("Discord unavailable. Check config.ini and restart the game.");
        return {};
    }
    if (stopping.load() || (early && !jpeg.data)) return {};
    time.queued = milliseconds();
    Item job(new (std::nothrow) Job{path, tv, pair, time});
    if (!job) {
        if (!early) NotificationModule_AddErrorNotification("Not enough memory to queue upload.");
        return {};
    }
    if (RuntimeOptions::asyncCapture()) job->trackNano();
    job->early = early;
    job->complete.store(!early);
    job->jpeg = std::move(jpeg);
    Item writer = early ? retain(*job) : Item{};
    // Transfer the queue reference before the receiver can run.
    OSMessage msg{};
    msg.message = job.release();
    if (!OSSendMessage(&queue, &msg, OS_MESSAGE_FLAGS_NONE)) {
        job.reset(static_cast<Job *>(msg.message));
        jpeg = std::move(job->jpeg);
        if (!early) NotificationModule_AddErrorNotification("Discord queue full. Saved on SD.");
        return {};
    }
    time.uploadQueued = true;
    return writer;
}

// Called after the filesystem producer has joined.
void stop() {
    if (!worker) return;
    stopping.store(true);
    OSMessage sentinel{};
    OSSendMessage(&queue, &sentinel, OS_MESSAGE_FLAGS_BLOCKING);
    OSJoinThread(worker, nullptr);
    free(worker);
    free(stack);
    worker = nullptr;
    stack = nullptr;
    endpoint = {};
    RuntimeOptions::fileLogging.store(false);
}
}
