#pragma once
#include <DearModdingUI/MCM/GifAnimation.h>
#include <string_view>
namespace DearModdingUI::MCM {
GifAnimation LoadSwfAnimation(const std::filesystem::path &file,
                              std::string_view symbol,
                              const std::atomic_bool &cancelled);
}
