#pragma once
#include <cstdint>
namespace Discord {
// Millisecond timestamps, local to a single console boot.
struct CaptureTiming {
    uint32_t width, height;
    char captureClock[16];
    int64_t request, copied, saving, encoding, queued;
    int64_t opened, buffered, encoded, closed, dirMs;
    int64_t blueMs, gpuMs, saveNoticeMs;
    int64_t writeMs, longestWriteMs, longestWriteAt, restMs, flushMs;
    uint32_t pngBytes, writes, rests;
    int64_t convertBegin, convertEnd;
    uint32_t slowestIndex;
    static constexpr uint32_t blockBytes = 64 * 1024;
    // 100 blocks cover a full RGB 1080p PNG including deflate overhead.
    static constexpr uint32_t maxSpans = 100;
    struct Span { uint32_t start, end; } spans[maxSpans];
    uint32_t writeDuration(uint32_t index) const {
        return index < writes && index < maxSpans ? spans[index].end-spans[index].start : 0;
    }
    int64_t saveDone;
    bool newDir, uploadQueued;
    unsigned nanoChecks, nanoSubmitMs;
    unsigned prepMs,layoutMs,cpuInvMs,copyMs,gpuInvMs,stampMs,submittedMs,retiredMs,readbackMs,scanMs,swapMs,gapMs;
    bool targetReached;
    const char *nanoDrop;
    int64_t firstOpenMs, retryOpenMs;
    int openError, retryError;
    struct FolderStep {
        int64_t makeMs, statMs, retryMs;
        int error, retryError;
        bool attempted, checked, retried;
    } folders[4];
};
}
