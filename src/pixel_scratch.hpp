#pragma once
#include "stxlib/vector.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <new>
#include <stdexcept>

namespace paint {
// A stroke's scratch: one Value for each pixel of an image that the stroke
// has touched, such as what the pixel held before the stroke or how much of
// it the stroke has covered. It replaces the pixel-index hash maps the
// strokes used before, which a pointer move looked up once per pixel of its
// swept box.
//
// Storage follows the pixels touched, not the canvas. Values live in square
// tiles made on first touch: 8 x 8 pixels for a value of 64 bytes or more,
// 16 x 16 from 16 bytes, 32 x 32 below that. A thin stroke through a tile of
// large values then wastes about what a hash map's nodes did. A directory of
// one word per tile finds them; it is sized for the image on first use and
// is the only storage that follows the canvas. Whether a pixel holds a value
// is one bit in its tile, never a value read as a sentinel.
//
// clear() forgets every value and frees the tiles in O(tiles touched),
// keeping the directory (as unordered_map::clear frees its nodes and keeps
// its buckets). release() frees everything.
//
// A reference from try_emplace stays good until the next try_emplace, which
// may move the tiles. Value must be trivially copyable.
//
// The scratch belongs to one image size. The first try_emplace sets that
// size. A try_emplace for another size forgets everything first, because the
// old pixel-index maps would have aliased the old pixels with the new ones.
template <typename Value>
class PixelScratch {
    static_assert(__is_trivially_copyable(Value), "PixelScratch keeps trivially copyable values");
    static constexpr int tile_shift = sizeof(Value) >= 64 ? 3 : sizeof(Value) >= 16 ? 4 : 5;
    static constexpr int tile_side = 1 << tile_shift;
    static constexpr int tile_mask = tile_side - 1;
    static constexpr std::size_t tile_pixels = static_cast<std::size_t>(tile_side) * tile_side;
    struct Tile {
        std::array<std::uint64_t, (tile_pixels + 63) / 64> present{};
        std::array<Value, tile_pixels> values{};
    };
    int width_ = 0;
    int height_ = 0;
    int tiles_across_ = 0;
    // directory_[tile] is the tile's slot in tiles_ plus one, or 0.
    stxlib::Vector<std::uint32_t> directory_;
    stxlib::Vector<Tile> tiles_;
    // touched_[slot] is the directory index of tiles_[slot].
    stxlib::Vector<std::uint32_t> touched_;

    static void require(const stxlib::OperationStatus& status) {
        if (status.failed()) {
            throw std::bad_alloc();
        }
    }
    std::size_t tile_of(int x, int y) const noexcept {
        return static_cast<std::size_t>(y >> tile_shift) * static_cast<std::size_t>(tiles_across_) +
               static_cast<std::size_t>(x >> tile_shift);
    }
    static std::size_t within(int x, int y) noexcept {
        return (static_cast<std::size_t>(y & tile_mask) << tile_shift) | static_cast<std::size_t>(x & tile_mask);
    }
    bool locate(int x, int y, std::uint32_t& slot, std::size_t& at) const noexcept {
        if (x < 0 || y < 0 || x >= width_ || y >= height_) {
            return false;
        }
        slot = directory_[tile_of(x, y)];
        if (slot == 0) {
            return false;
        }
        at = within(x, y);
        return ((tiles_[slot - 1].present[at / 64] >> (at % 64)) & 1U) != 0;
    }
    void size_for(int width, int height) {
        if (width == width_ && height == height_ && !directory_.empty()) {
            return;
        }
        release();
        const int across = (width + tile_mask) >> tile_shift;
        const int down = (height + tile_mask) >> tile_shift;
        require(directory_.resize(static_cast<std::size_t>(across) * static_cast<std::size_t>(down)));
        width_ = width;
        height_ = height;
        tiles_across_ = across;
    }

  public:
    // Forgets every value and frees the tiles; the directory stays.
    void clear() noexcept {
        for (const std::uint32_t tile : touched_) {
            directory_[tile] = 0;
        }
        touched_.release();
        tiles_.release();
    }
    // Forgets every value and frees all storage.
    void release() noexcept {
        directory_.release();
        tiles_.release();
        touched_.release();
        width_ = height_ = tiles_across_ = 0;
    }
    bool empty() const noexcept { return touched_.empty(); }
    // The value at (x, y), or null when the pixel holds none (or lies outside
    // the image this scratch belongs to).
    const Value* find(int x, int y) const noexcept {
        std::uint32_t slot = 0;
        std::size_t at = 0;
        if (!locate(x, y, slot, at)) {
            return nullptr;
        }
        return &tiles_[slot - 1].values[at];
    }
    Value* find(int x, int y) noexcept {
        std::uint32_t slot = 0;
        std::size_t at = 0;
        if (!locate(x, y, slot, at)) {
            return nullptr;
        }
        return &tiles_[slot - 1].values[at];
    }
    bool contains(int x, int y) const noexcept { return find(x, y) != nullptr; }
    // The value at (x, y) of a width x height image. When the pixel holds
    // none, it becomes a copy of `made` and `inserted` is true. (x, y) must
    // lie inside the image.
    Value& try_emplace(int width, int height, int x, int y, const Value& made, bool& inserted) {
        if (width <= 0 || height <= 0 || x < 0 || y < 0 || x >= width || y >= height) {
            throw std::out_of_range("pixel scratch coordinate outside its image");
        }
        size_for(width, height);
        const std::size_t tile_index = tile_of(x, y);
        std::uint32_t slot = directory_[tile_index];
        if (slot == 0) {
            // Room in touched_ first, so nothing can fail once the tile exists.
            require(touched_.reserve(touched_.count() + 1));
            require(tiles_.emplace());
            const std::uint32_t touched_tile = static_cast<std::uint32_t>(tile_index);
            require(touched_.push_copy(touched_tile));
            slot = static_cast<std::uint32_t>(tiles_.count());
            directory_[tile_index] = slot;
        }
        Tile& tile = tiles_[slot - 1];
        const std::size_t at = within(x, y);
        const std::uint64_t bit = std::uint64_t{1} << (at % 64);
        inserted = !(tile.present[at / 64] & bit);
        if (inserted) {
            tile.present[at / 64] |= bit;
            tile.values[at] = made;
        }
        return tile.values[at];
    }
};
} // namespace paint
