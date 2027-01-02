#include "pixel_buffer.hpp"
#include "image.hpp"
#include <algorithm>
#include <cstring>
#include <limits>
#include <new>
#include <utility>

namespace paint {
namespace {
// The bytes a canvas commits or gives back at a time: 64 rows of a
// 4096-pixel canvas.
constexpr std::size_t chunk_bytes = std::size_t{1} << 20;

std::size_t bytes_for(std::size_t count) {
    if (count > std::numeric_limits<std::size_t>::max() / sizeof(Color)) {
        throw std::bad_alloc();
    }
    return count * sizeof(Color);
}

stxlib::GrowableBlock reserved_block(std::size_t bytes) {
    stxlib::OperationResult<stxlib::GrowableBlock> made =
        stxlib::GrowableBlock::reserve(bytes, chunk_bytes, bytes, stxlib::GrowableBlock::Moves::when_full);
    if (made.failed()) {
        throw std::bad_alloc();
    }
    stxlib::GrowableBlock block = static_cast<stxlib::OperationResult<stxlib::GrowableBlock>&&>(made).take_value();
    return block;
}
} // namespace

PixelBuffer::PixelBuffer(const PixelBuffer& other) : count_(other.count_) {
    if (other.count_ != 0) {
        block_ = reserved_block(bytes_for(other.count_));
        std::memcpy(block_.data(), other.block_.data(), bytes_for(other.count_));
    }
}

PixelBuffer& PixelBuffer::operator=(const PixelBuffer& other) {
    if (this != &other) {
        PixelBuffer copy(other);
        swap(copy);
    }
    return *this;
}

PixelBuffer::PixelBuffer(PixelBuffer&& other) noexcept
    : block_(static_cast<stxlib::GrowableBlock&&>(other.block_)), count_(other.count_) {
    other.count_ = 0;
}

PixelBuffer& PixelBuffer::operator=(PixelBuffer&& other) noexcept {
    if (this != &other) {
        block_ = static_cast<stxlib::GrowableBlock&&>(other.block_);
        count_ = other.count_;
        other.count_ = 0;
    }
    return *this;
}

PixelBuffer PixelBuffer::filled(std::size_t count, Color fill) {
    PixelBuffer result;
    if (count != 0) {
        result.block_ = reserved_block(bytes_for(count));
        result.count_ = count;
        std::fill(result.begin(), result.end(), fill);
    }
    return result;
}

Color* PixelBuffer::data() noexcept {
    return reinterpret_cast<Color*>(block_.data());
}

const Color* PixelBuffer::data() const noexcept {
    return reinterpret_cast<const Color*>(block_.data());
}

void PixelBuffer::pop_back() noexcept {
    if (count_ != 0) {
        --count_;
    }
}

void PixelBuffer::swap(PixelBuffer& other) noexcept {
    std::swap(block_, other.block_);
    std::swap(count_, other.count_);
}

void PixelBuffer::grow(std::size_t count) {
    if (count <= count_) {
        return;
    }
    const std::size_t bytes = bytes_for(count);
    if (block_.data() == nullptr && block_.reserved() == 0) {
        stxlib::GrowableBlock made = reserved_block(bytes);
        block_ = static_cast<stxlib::GrowableBlock&&>(made);
    } else {
        // Pixels shrink() left committed hold an earlier canvas's bytes:
        // zero them, as fresh ones are.
        const std::size_t kept = std::min(block_.committed(), bytes);
        if (block_.grow_to(bytes).failed()) {
            throw std::bad_alloc();
        }
        const std::size_t used = bytes_for(count_);
        if (kept > used) {
            std::memset(block_.data() + used, 0, kept - used);
        }
    }
    count_ = count;
}

void PixelBuffer::shrink(std::size_t count) noexcept {
    if (count >= count_) {
        return;
    }
    count_ = count;
    block_.shrink_to(count * sizeof(Color));
}
} // namespace paint
