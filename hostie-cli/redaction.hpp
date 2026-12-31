#pragma once
#include <string>
#include <string_view>

std::string redact_secrets(std::string_view text);
