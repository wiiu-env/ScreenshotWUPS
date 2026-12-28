#pragma once
#include "capture_timing.h"
#include <cerrno>
#include <cstdio>
#include <string>
#include <sys/stat.h>

namespace ScreenshotSD {
// The caller supplies only the generated Wii U screenshot path. Never try to
// create a mount point. Depth 0..3 covers day, title, screenshots and wiiu.
template<class Clock>
bool ensureFolder(const std::string &path, Discord::CaptureTiming &t, Clock &now, unsigned depth) {
    const auto slash = path.find_last_of('/');
    if (depth >= 4 || slash == std::string::npos || slash == 0 || path == "fs:/vol/external01")
        return false;

    auto make = [&](int64_t &elapsed) {
        auto start = now();
        const int result = ::mkdir(path.c_str(), 0777);
        const int error = result == 0 ? 0 : errno;
        elapsed = now() - start;
        return error;
    };
    auto &step = t.folders[depth];
    step.attempted = true;
    step.error = make(step.makeMs);
    if (!step.error) return true;
    // Another writer may have just created the directory. Let fopen verify it.
    if (step.error == EEXIST) return true;
    if (depth == 3) return false;

    const auto parent = path.substr(0, slash);
    // Some filesystem drivers give a generic error for missing ancestors.
    // Check the parent only on that fallback path.
    if (step.error != ENOENT) {
        struct stat info{};
        auto start = now();
        step.checked = true;
        const int result = ::stat(parent.c_str(), &info);
        const int error = result == 0 ? 0 : errno;
        step.statMs = now() - start;
        if (error != ENOENT) return false;
    }
    if (!ensureFolder(parent,t,now,depth+1)) return false;
    step.retried = true;
    step.retryError = make(step.retryMs);
    return step.retryError == 0 || step.retryError == EEXIST;
}

template<class Clock>
FILE *openPicture(const std::string &path, Discord::CaptureTiming &t, Clock now) {
    t.encoding = now();
    FILE *file = std::fopen(path.c_str(), "wb");
    t.openError = file ? 0 : errno;
    t.opened = now();
    t.firstOpenMs = t.opened - t.encoding;
    if (file) return file;
    const auto slash = path.find_last_of('/');
    if (slash == std::string::npos || slash == 0) return nullptr;
    const bool ready = ensureFolder(path.substr(0,slash),t,now,0);
    const auto retry = now();
    t.dirMs = retry - t.opened;
    t.opened = retry;
    if (!ready) return nullptr;
    t.newDir = !t.folders[0].error || (t.folders[0].retried && !t.folders[0].retryError);
    file = std::fopen(path.c_str(), "wb");
    t.retryError = file ? 0 : errno;
    t.opened = now();
    t.retryOpenMs = t.opened - retry;
    return file;
}
}
