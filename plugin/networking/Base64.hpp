#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace xpt::network {
std::string base64Encode(std::string_view input);
std::optional<std::string> base64Decode(std::string_view input);
}
