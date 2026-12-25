#pragma once

#include <string_view>

namespace MakersDozen::Tools::MotionModel {

/// The text of `data/motion/models.json`.
[[nodiscard]] std::string_view publishedModelsTable() noexcept;

/// The folder for models the build was given; empty for the user's own.
[[nodiscard]] std::string_view configuredModelCache() noexcept;

}  // namespace MakersDozen::Tools::MotionModel
