#include "file_reveal.hpp"
#include <stdexcept>
namespace paint {
// The browser copy: a page has no file manager to open, and its files live in
// the program's own file system. The request fails as a missing file manager
// does on Linux, with a reason the asset browser shows (asset_reveal.cpp).
RevealOutcome reveal_in_file_manager(const std::string& path, const std::atomic<bool>* cancel) {
    static_cast<void>(path);
    static_cast<void>(cancel);
    throw std::runtime_error("A web page cannot show a file in a file manager.");
}
} // namespace paint
