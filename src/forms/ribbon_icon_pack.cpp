#include "forms/ribbon_icon_pack.hpp"

#include <cstddef>
#include <span>
#include <string>

namespace paint::forms {
namespace {

// ribbon_icon_pack and ribbon_icon_pack_size, written by stx_svg_pack.
#include "ribbon_icon_pack.inc"

const gui_forms::VectorPack* open_pack() {
    const std::span<const std::byte> bytes(reinterpret_cast<const std::byte*>(ribbon_icon_pack),
                                           ribbon_icon_pack_size);
    // Opened once and kept until exit: the pack borrows the embedded bytes.
    static const std::shared_ptr<const gui_forms::VectorPack>* const pack =
        new const std::shared_ptr<const gui_forms::VectorPack>(gui_forms::VectorPack::open(bytes));
    return (*pack).get();
}

} // namespace

std::shared_ptr<const gui_forms::VectorDrawing> ribbon_icon_drawing(const int icon, const int size) {
    const gui_forms::VectorPack* const pack = open_pack();
    if (pack == nullptr) {
        return nullptr;
    }
    return (*pack).drawing(std::to_string(size) + "/" + std::to_string(icon));
}

} // namespace paint::forms
