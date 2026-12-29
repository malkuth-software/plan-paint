#pragma once
#include "stxlib/growable_block.hpp"
#include <cstddef>
#include <cstdint>

namespace paint {
// One straight-alpha sRGB pixel (image.hpp).
struct Color {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;
};

// An image's pixels: one STXlib growable block (owner, 2026-12-29: "let plan
// paint have open ended demand"). The canvas grows and shrinks where its
// pixels are, by whole chunks, instead of allocating a second canvas beside
// the first; past its reservation the block moves once to a reservation
// twice as large (GrowableBlock::Moves::when_full), so a canvas has no
// limit of its own below the memory the host gives. Reads as the
// contiguous range std::vector<Color> was: size, data, begin, end and
// indexing. Copies are deep. Allocation refused throws std::bad_alloc and
// leaves the buffer as it was.
class PixelBuffer {
public:
    PixelBuffer() noexcept = default;
    PixelBuffer(const PixelBuffer& other);
    PixelBuffer& operator=(const PixelBuffer& other);
    PixelBuffer(PixelBuffer&& other) noexcept;
    PixelBuffer& operator=(PixelBuffer&& other) noexcept;
    ~PixelBuffer() = default;

    // `count` pixels of `fill`.
    static PixelBuffer filled(std::size_t count, Color fill);

    std::size_t size() const noexcept { return count_; }
    bool empty() const noexcept { return count_ == 0; }
    Color* data() noexcept;
    const Color* data() const noexcept;
    Color* begin() noexcept { return data(); }
    Color* end() noexcept { return data() + count_; }
    const Color* begin() const noexcept { return data(); }
    const Color* end() const noexcept { return data() + count_; }
    Color& operator[](std::size_t index) noexcept { return data()[index]; }
    const Color& operator[](std::size_t index) const noexcept { return data()[index]; }
    Color& front() noexcept { return data()[0]; }
    const Color& front() const noexcept { return data()[0]; }
    Color& back() noexcept { return data()[count_ - 1]; }
    const Color& back() const noexcept { return data()[count_ - 1]; }
    void pop_back() noexcept;
    void swap(PixelBuffer& other) noexcept;

    // Grows to `count` pixels where the buffer lies (or, past its
    // reservation, moved once with its pixels); the new pixels' bytes are
    // zero. Throws std::bad_alloc, changing nothing, when refused.
    void grow(std::size_t count);
    // Shrinks to `count` pixels, giving back the whole chunks past them.
    void shrink(std::size_t count) noexcept;
    // How many times growth moved the buffer (GrowableBlock::moved).
    std::size_t moved() const noexcept { return block_.moved(); }

private:
    stxlib::GrowableBlock block_;
    std::size_t count_ = 0;
};
} // namespace paint
