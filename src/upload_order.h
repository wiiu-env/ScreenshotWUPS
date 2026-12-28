#pragma once
#include "nano_admission.h"
#include "upload_image.h"
#include <cstdint>
#include <memory>
#include <atomic>
#include "capture_timing.h"
#include <string>
#include <utility>

namespace Discord {
struct Job {
    std::string path;
    bool tv;
    uint32_t pair;
    CaptureTiming time{};
    bool sent = false;
    bool accepted = false;
    UploadImage jpeg{};
    // Only the save worker writes time/saved after an early submission.
    // The uploader reads them only after acquiring complete.
    bool early = false;
    bool saved = true;
    std::atomic<bool> complete{true};
    std::atomic<unsigned> refs{1};
    // Keep admission closed across early uploads, queue failures and deferred logs.
    bool tracked=false;
    void trackNano(){
        if (!tracked) { NanoAdmission::jobs.fetch_add(1); tracked=true; }
    }
    ~Job(){ if(tracked) NanoAdmission::jobs.fetch_sub(1); }
    void publish(const CaptureTiming &finalTime, bool success) {
        time = finalTime;
        saved = success;
        complete.store(true, std::memory_order_release);
    }
    bool ready() const { return complete.load(std::memory_order_acquire); }
};
struct ReleaseJob {
    void operator()(Job *job) const {
        if (job->refs.fetch_sub(1, std::memory_order_acq_rel)==1) delete job;
    }
};
using Item = std::unique_ptr<Job,ReleaseJob>;
inline Item retain(Job &job) {
    job.refs.fetch_add(1, std::memory_order_relaxed);
    return Item(&job);
}

// The upload worker owns these paths. The GPU and SD threads never wait for a partner.
class UploadOrder {
    Item waiting[5];
    unsigned count = 0;

    Item take(unsigned at) {
        Item result = std::move(waiting[at]);
        for (unsigned i = at + 1; i < count; ++i) waiting[i-1] = std::move(waiting[i]);
        --count;
        return result;
    }
public:
    bool empty() const { return count == 0; }
    bool saveInProgress() const { return count && !waiting[0]->ready(); }
    bool full() const { return count == 5; }
    void push(Item item) { waiting[count++] = std::move(item); }

    // A zero pair ID denotes an independent capture. Only match the same button press.
    template<class Send, class Pause>
    bool dispatch(bool expired, Send send, Pause pause) {
        if (empty()) return false;
        if (waiting[0]->pair) {
            for (unsigned i = 1; i < count; ++i) {
                if (waiting[0]->pair != waiting[i]->pair || waiting[0]->tv == waiting[i]->tv) continue;
                Item second = take(i);
                Item first = take(0);
                if (!first->tv) first.swap(second);
                if (!first->sent) first->accepted = send(*first);
                if (first->accepted) pause();
                send(*second);
                return true;
            }
            // Overlap TV networking with the second screen's encode and SD write.
            // Retain the pair ID so the GamePad still follows this TV exactly once.
            if (!expired && !full()) {
                if (waiting[0]->tv && !waiting[0]->sent) {
                    waiting[0]->accepted = send(*waiting[0]);
                    waiting[0]->sent = true;
                }
                return false;
            }
        }
        Item single = take(0);
        if (!single->sent) send(*single);
        return true;
    }
};
}
