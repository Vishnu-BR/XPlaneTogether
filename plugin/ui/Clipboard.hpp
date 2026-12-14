#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace xpt::ui {
bool copyText(std::string_view text);
std::optional<std::string> pasteText(std::size_t maxBytes);
}
