#include "MakersDozen/Tools/Motion/ClipExport.h"

#include <array>
#include <cstddef>
#include <nlohmann/json.hpp>

namespace MakersDozen::Tools::Motion {
namespace {

constexpr std::array<const char*, FOOT_POINT_COUNT> FOOT_POINT_NAMES = {"leftHeel", "leftToe", "rightHeel", "rightToe"};
constexpr const char* EVENTS_KEY = "junk.events";

struct Foot {
    const char* m_name;
    FootPoint m_heel;
    FootPoint m_toe;
};

constexpr std::array<Foot, 2> FEET = {
    Foot{"left", FootPoint::LEFT_HEEL, FootPoint::LEFT_TOE},
    Foot{"right", FootPoint::RIGHT_HEEL, FootPoint::RIGHT_TOE}};

[[nodiscard]] bool touches(const std::array<bool, FOOT_POINT_COUNT>& contact, const Foot& foot) {
    return contact[static_cast<std::size_t>(foot.m_heel)] || contact[static_cast<std::size_t>(foot.m_toe)];
}

[[nodiscard]] nlohmann::json footsteps(const FittedClip& clip) {
    nlohmann::json events = nlohmann::json::array();
    for (std::size_t frame = 1; frame < clip.m_contacts.size(); ++frame) {
        for (const Foot& foot : FEET) {
            if (!touches(clip.m_contacts[frame - 1], foot) && touches(clip.m_contacts[frame], foot)) {
                events.push_back(
                    {{"name", FOOTSTEP_EVENT},
                     {"time", static_cast<double>(frame) * clip.m_frameSeconds},
                     {"payload", foot.m_name}});
            }
        }
    }
    return events;
}

std::array<float, 4> keyRotation(const Common::Mat3d& rotation, const std::array<float, 4>* previous) {
    const Common::Quatd q = Common::toQuat(rotation);
    std::array<float, 4> key{
        static_cast<float>(q.x), static_cast<float>(q.y), static_cast<float>(q.z), static_cast<float>(q.w)};
    if (previous != nullptr) {
        const float dot =
            key[0] * (*previous)[0] + key[1] * (*previous)[1] + key[2] * (*previous)[2] + key[3] * (*previous)[3];
        if (dot < 0.0f) {
            for (float& component : key) {
                component = -component;
            }
        }
    }
    return key;
}

nlohmann::json clipExtras(const FittedClip& clip) {
    nlohmann::json contacts = nlohmann::json::object();
    for (std::size_t point = 0; point < FOOT_POINT_COUNT; ++point) {
        nlohmann::json frames = nlohmann::json::array();
        for (const auto& contact : clip.m_contacts) {
            frames.push_back(contact[point]);
        }
        contacts[FOOT_POINT_NAMES[point]] = std::move(frames);
    }
    nlohmann::json origin{
        {"source", clip.m_provenance.m_source},
        {"take", clip.m_provenance.m_take},
        {"licence", clip.m_provenance.m_licence},
        {"attribution", clip.m_provenance.m_attribution},
        {"frameSeconds", clip.m_frameSeconds},
        {"loops", clip.m_loops},
        {"contacts", std::move(contacts)}};
    if (!clip.m_provenance.m_terms.empty()) {
        origin["terms"] = clip.m_provenance.m_terms;
    }
    return nlohmann::json{{CLIP_EXTRAS_KEY, std::move(origin)}, {EVENTS_KEY, footsteps(clip)}};
}

}  // namespace

Gltf::CharacterAnimation toCharacterAnimation(const FittedClip& clip) {
    Gltf::CharacterAnimation animation;
    animation.m_name = clip.m_name;
    const std::size_t frames = frameCount(clip);
    std::vector<float> times;
    times.reserve(frames);
    for (std::size_t frame = 0; frame < frames; ++frame) {
        times.push_back(static_cast<float>(static_cast<double>(frame) * clip.m_frameSeconds));
    }
    for (const std::uint32_t bone : clip.m_animatedBones) {
        Gltf::BoneTrack track;
        track.m_bone = bone;
        track.m_rotationTimes = times;
        const bool root = bone == clip.m_animatedBones.front();
        if (root) {
            track.m_translationTimes = times;
        }
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const Common::RigidTransform& local = clip.m_locals[frame * clip.m_boneCount + bone];
            track.m_rotations.push_back(
                keyRotation(local.rotation, track.m_rotations.empty() ? nullptr : &track.m_rotations.back()));
            if (root) {
                track.m_translations.push_back(
                    {static_cast<float>(local.translation.x),
                     static_cast<float>(local.translation.y),
                     static_cast<float>(local.translation.z)});
            }
        }
        animation.m_tracks.push_back(std::move(track));
    }
    animation.m_extras = clipExtras(clip);
    return animation;
}

}  // namespace MakersDozen::Tools::Motion
