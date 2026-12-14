#include "ui/Clipboard.hpp"

namespace xpt::ui {
bool copyText(std::string_view) { return false; }
std::optional<std::string> pasteText(std::size_t) { return std::nullopt; }
}
