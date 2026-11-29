#pragma once

#include <filesystem>
#include <string_view>

namespace archive {

void dumpUiSchema(const std::filesystem::path& file, const std::filesystem::path& output);
void captureUiScreen(const std::filesystem::path& file, std::string_view screen,
                     const std::filesystem::path& output);
void verifyUiTextures(const std::filesystem::path& file);

}
