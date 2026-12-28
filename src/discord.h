#pragma once
#include "upload_order.h"
#include <string>
#include "capture_timing.h"
#include <cstdint>

namespace Discord {
bool enabled();
bool wantsJpeg();
bool earlyUpload();
void setEnabled(bool value);
unsigned warmupDelay();
void start();
Item enqueue(const std::string &path, bool tv, uint32_t pair, CaptureTiming &time, UploadImage &jpeg, bool early);
void requestStop();
void stop();
}
