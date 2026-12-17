#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace MakersDozen::CharacterCreator {

/// How the creator starts: the packs it reads and the choices it applies once the first character is placed, so a run
/// can show a given look without touch input.
struct CreatorOptions {
    /// The character pack shown first, relative to the executable's directory natively or the APK's assets on Android.
    std::string m_packPath{};
    /// The font pack the panel's text is drawn with.
    std::string m_fontPath = "FiraSans-Regular.junk";
    /// Quit after this many frames.
    std::optional<std::uint64_t> m_maxFrames{};
    /// The skin tint, outfit and hair style to swap to, as indices into the character's creator kit.
    std::optional<std::size_t> m_skinTint{};
    std::optional<std::size_t> m_outfit{};
    std::optional<std::size_t> m_hairStyle{};
    /// The clip to play instead of the first.
    std::optional<std::string> m_clip{};
    /// Body shape values to set, by parameter name.
    std::map<std::string, float, std::less<>> m_shape{};
    /// How far to turn the camera around the character, in radians.
    float m_turnRadians = 0.0f;
};

/// Parses `charactercreator [--pack <file.junk>] [--font <file.junk>] [--frames <positive count>] [--skin-tint <index>]
/// [--outfit <index>] [--hair-style <index>] [--clip <name>] [--shape <parameter>=<value in 0..1>]... [--turn
/// <radians>]`, starting from `defaultPackPath`. Returns `std::nullopt` for anything else.
[[nodiscard]] std::optional<CreatorOptions> parseCreatorOptions(
    std::span<const std::string_view> arguments,
    std::string_view defaultPackPath);

}  // namespace MakersDozen::CharacterCreator
