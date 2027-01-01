#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

// Single producer, single consumer. Neither operation waits or allocates.
class AudioCaptureRing {
    static constexpr size_t capacity=8192;
    std::array<float,capacity*2> data{};
    std::atomic<uint64_t> written{0}, consumed{0};
public:
    size_t push(const float* input,size_t frames) noexcept {
        auto w=written.load(std::memory_order_relaxed);
        auto r=consumed.load(std::memory_order_acquire);
        size_t i=0;
        for(;i<frames && w-r<capacity;i++,w++) {
            size_t pos=(w%capacity)*2;
            data[pos]=input ? input[2*i] : 0.0f;
            data[pos+1]=input ? input[2*i+1] : 0.0f;
        }
        written.store(w,std::memory_order_release);
        return i;
    }
    bool pop(float* output,size_t frames) noexcept {
        auto r=consumed.load(std::memory_order_relaxed);
        auto w=written.load(std::memory_order_acquire);
        if(w-r<frames) return false;
        for(size_t i=0;i<frames;i++,r++) {
            size_t pos=(r%capacity)*2;
            output[2*i]=data[pos];
            output[2*i+1]=data[pos+1];
        }
        consumed.store(r,std::memory_order_release);
        return true;
    }
    size_t popAvailable(float* output,size_t frames) noexcept {
        auto r=consumed.load(std::memory_order_relaxed);
        auto w=written.load(std::memory_order_acquire);
        size_t count=0;
        for(;count<frames && r<w;count++,r++) {
            size_t pos=(r%capacity)*2;
            output[2*count]=data[pos];
            output[2*count+1]=data[pos+1];
        }
        consumed.store(r,std::memory_order_release);
        return count;
    }
};
