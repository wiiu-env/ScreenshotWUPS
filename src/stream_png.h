#pragma once
#include "capture_timing.h"
#include <png.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// All work here runs in the existing filesystem thread. Keep C++ owners
// outside libpng's setjmp region, including the reusable row and I/O buffer.
namespace ScreenshotPNG {
constexpr size_t blockSize = Discord::CaptureTiming::blockBytes;
struct Output {
    FILE *out;
    Discord::CaptureTiming &t;
    int64_t (*now)();
    void (*rest)();
    unsigned char *block;
    size_t used;
    int64_t slice;

    bool drain() {
        if (!used) return true;
        auto start = now();
        size_t written = std::fwrite(block, 1, used, out);
        auto elapsed = now() - start;
        if (t.writes < t.maxSpans) {
            t.spans[t.writes] = {uint32_t(start-t.request), uint32_t(start+elapsed-t.request)};
        }
        ++t.writes;
        t.pngBytes += written;
        t.writeMs += elapsed;
        if (t.writes == 1 || elapsed > t.longestWriteMs) {
            t.slowestIndex = t.writes;
            t.longestWriteMs = elapsed;
            t.longestWriteAt = start - t.request;
        }
        if (written != used) return false;
        used = 0;
        return true;
    }

    void pace() {
        auto start = now();
        if (start - slice < 4) return;
        rest();
        ++t.rests;
        slice = now();
        t.restMs += slice - start;
    }
};

inline void PNGCBAPI emit(png_structp png, png_bytep bytes, png_size_t count) {
    auto *sink = static_cast<Output *>(png_get_io_ptr(png));
    while (count) {
        size_t n = blockSize - sink->used;
        if (n > count) n = count;
        std::memcpy(sink->block + sink->used, bytes, n);
        sink->used += n;
        bytes += n;
        count -= n;
        if (sink->used == blockSize && !sink->drain()) png_error(png, "SD write failed");
    }
}

inline bool encode(Output &sink, int *const *pixels, uint32_t width, uint32_t height) {
    auto *png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (!png) return false;
    auto *info = png_create_info_struct(png);
    if (!info) { png_destroy_write_struct(&png, nullptr); return false; }
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_write_struct(&png, &info);
        return false;
    }
    png_set_write_fn(png, &sink, emit, nullptr);
    png_set_IHDR(png, info, width, height, 8, PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE,
                 PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_set_compression_level(png, 1);
    png_set_filter(png, PNG_FILTER_TYPE_BASE, PNG_FILTER_SUB);
    png_write_info(png, info);
    auto *row = sink.block + blockSize;
    for (uint32_t y=0; y<height; ++y) {
        for (uint32_t x=0; x<width; ++x) {
            // GD truecolor is packed 0xAARRGGBB regardless of host byte order.
            const uint32_t rgb = pixels[y][x];
            row[x*3] = rgb >> 16;
            row[x*3+1] = rgb >> 8;
            row[x*3+2] = rgb;
        }
        png_write_row(png, row);
        if ((y & 3u) == 3u) sink.pace();
    }
    png_write_end(png, info);
    png_destroy_write_struct(&png, &info);
    return sink.drain();
}

inline bool save(FILE *file, int *const *pixels, uint32_t width, uint32_t height,
                 Discord::CaptureTiming &t, int64_t (*now)(), void (*rest)()) {
    if (!file || !pixels || !width || width > (SIZE_MAX-blockSize)/3 || !height) return false;
    auto *buf = static_cast<unsigned char *>(std::malloc(blockSize + 3*size_t(width)));
    if (!buf) return false;
    Output sink{file,t,now,rest,buf,0,now()};
    bool ok = encode(sink, pixels, width, height);
    std::free(buf);
    auto start = now();
    if (std::fflush(file)) ok = false;
    t.flushMs = now() - start;
    return ok;
}
}
