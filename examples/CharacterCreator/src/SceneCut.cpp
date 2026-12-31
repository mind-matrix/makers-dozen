#include "SceneCut.h"

#include <utility>

namespace MakersDozen::CharacterCreator {

SceneCut::SceneCut(CreatorPortInterface& port) noexcept : m_port(port) {
}

void SceneCut::to(std::function<void()> change) {
    if (m_change == nullptr) {
        m_change = std::move(change);
        m_left = DARK_AFTER;
        m_port.report("dip", "");
    }
}

void SceneCut::advance(float seconds) {
    if (m_change != nullptr && (m_left -= seconds) <= 0.0f) {
        std::exchange(m_change, nullptr)();
    }
}

void SceneCut::cancel() noexcept {
    m_change = nullptr;
}

bool SceneCut::isOnItsWay() const noexcept {
    return m_change != nullptr;
}

}  // namespace MakersDozen::CharacterCreator
