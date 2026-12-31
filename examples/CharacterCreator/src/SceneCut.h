#pragma once

#include <functional>

#include "CreatorPortInterface.h"

namespace MakersDozen::CharacterCreator {

/// Changes something at once behind a moment of black, which the page shows when `dip` is reported.
class SceneCut final {
public:
    /// How long after `dip` the picture is black, in seconds.
    static constexpr float DARK_AFTER = 0.22f;

    explicit SceneCut(CreatorPortInterface& port) noexcept;

    /// Has `change` happen when the picture is black. Does nothing while another change is on its way.
    void to(std::function<void()> change);
    void advance(float seconds);
    /// Forgets the change on its way.
    void cancel() noexcept;

    [[nodiscard]] bool isOnItsWay() const noexcept;

private:
    CreatorPortInterface& m_port;
    std::function<void()> m_change;
    float m_left = 0.0f;
};

}  // namespace MakersDozen::CharacterCreator
