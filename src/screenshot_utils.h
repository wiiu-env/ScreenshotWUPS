#pragma once
#include "upload_image.h"

#include "common.h"
#include "capture_timing.h"
#include "utils/logger.h"

#include <gx2/surface.h>

#include <memory>
#include <string>

#include <gd.h>
gdImagePtr preparePicture(uint8_t *sourceBuffer, uint32_t width, uint32_t height, uint32_t pitch, GX2SurfaceFormat format, ImageOutputFormatEnum outputFormat, bool convertRGBtoSRGB, Discord::CaptureTiming &timing);
void prepareJpeg(gdImagePtr im, Discord::UploadImage &jpeg);
bool writePicture(const std::string &path, gdImagePtr im, uint32_t width, uint32_t height, ImageOutputFormatEnum outputFormat, int quality, Discord::CaptureTiming &timing);

bool takeScreenshot(GX2ColorBuffer *srcBuffer, GX2ScanTarget scanTarget, GX2SurfaceFormat outputBufferSurfaceFormat, ImageOutputFormatEnum outputFormat, int quality, const OSCalendarTime &time);

void RequestScreenshot();
void pollNanoCapture();
void endNanoCapture();
void markSaveComplete(GX2ScanTarget scanTarget);
void InitDRCAttachCallbacks();