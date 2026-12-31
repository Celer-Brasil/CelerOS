#pragma once
#include <stdint.h>
#include <string.h>

// Optional RV32 APP1 tail. The sender appends the arena after linking so
// there are no PC-relative references into it. Old firmware allocates the
// full BSS and relocates data pointers normally. New firmware puts the first
// arena after the frame and can allocate a second independent block.
struct NativeAppArena {
    static constexpr uint32_t pair = 0x324d4152;   // RAM2
    static constexpr uint32_t magic = 0x314d4152;  // RAM1
    uint32_t start = 0;
    uint32_t bytes = 0;
    bool bound = false;

    // Largest first. Commit output pointers only after every allocation
    // succeeds, leaving the original contiguous loader available on failure.
    template<class Allocate, class Release>
    bool reserve(const NativeAppArena& extra, uint32_t frame, uint8_t*& image,
                 uint8_t*& scratch, uint8_t*& second, Allocate allocate, Release release) const {
        struct Request { uint32_t size; uint8_t** dest; uint8_t* ptr; };
        Request requests[] = {{start, &image, nullptr}, {frame + bytes, &scratch, nullptr},
                              {extra.bytes, &second, nullptr}};
        for (int i = 0; i < 3; ++i) {
            for (int j = i + 1; j < 3; ++j) {
                if (requests[j].size > requests[i].size) {
                    const auto tmp = requests[i];
                    requests[i] = requests[j];
                    requests[j] = tmp;
                }
            }
            auto& r = requests[i];
            if (r.size && !(r.ptr = allocate(r.size))) {
                while (i) release(requests[--i].ptr);
                return false;
            }
        }
        for (const auto& r : requests) *r.dest = r.ptr;
        return true;
    }

    // RAM2 stores two counts in 256-byte units, in link order.
    bool layout(NativeAppArena& extra, uint32_t tag, uint32_t sizes, uint32_t off, uint32_t total) {
        if (tag == magic) return plan(tag, sizes, off, total);
        if (tag != pair) return false;
        NativeAppArena last;
        if (!last.plan(magic, (sizes >> 16) * 256u, off, total) ||
            !plan(magic, (sizes & 65535u) * 256u, off, total - last.bytes))
            return false;
        extra = last;
        return true;
    }

    bool contains(uint32_t target) const {
        return target >= start && target - start < bytes;
    }

    // The loader has already checked BSS offsets against kMaxImgSpan.
    bool plan(uint32_t tag, uint32_t count, uint32_t bssOff, uint32_t bssSize) {
        if (tag != magic || !count || count > bssSize || (count & 63u) ||
            bssOff > UINT32_MAX - bssSize || ((bssOff + bssSize) & 63u))
            return false;
        start = bssOff + bssSize - count;
        bytes = count;
        return true;
    }

    // Header bytes are a hint. Require exactly one matching descriptor
    // in the hash-covered image and a typed relocation at its pointer.
    bool bind(const uint8_t* image, uint32_t offset, bool data, uint32_t target) {
        if (!data || bound || offset < 8 || target != start) return false;
        uint32_t descriptor[2];
        memcpy(descriptor, image + offset - 8, sizeof(descriptor));
        if (descriptor[0] != magic || descriptor[1] != bytes) return false;
        bound = true;
        return true;
    }
};
