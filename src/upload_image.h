#pragma once
#include <cstdint>
#include <memory>
namespace Discord {
struct UploadImage {
    std::unique_ptr<void, void (*)(void *)> data{nullptr, nullptr};
    int size = 0;
    int64_t encodeMs = 0;
};
}
