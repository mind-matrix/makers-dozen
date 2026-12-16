#include "MakersDozen/Tools/Motion/BvhReader.h"

#include <cctype>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace MakersDozen::Tools::Motion {
namespace {

using Common::ToolErrorCode;
using Common::ToolResult;

constexpr std::string_view END_SUFFIX = "_end";
constexpr double DEGREES_TO_RADIANS = std::numbers::pi / 180.0;

enum class Channel : std::uint8_t { X_POSITION, Y_POSITION, Z_POSITION, X_ROTATION, Y_ROTATION, Z_ROTATION };

[[nodiscard]] std::optional<Channel> parseChannel(std::string_view name) {
    static constexpr std::pair<std::string_view, Channel> NAMES[] = {
        {"Xposition", Channel::X_POSITION},
        {"Yposition", Channel::Y_POSITION},
        {"Zposition", Channel::Z_POSITION},
        {"Xrotation", Channel::X_ROTATION},
        {"Yrotation", Channel::Y_ROTATION},
        {"Zrotation", Channel::Z_ROTATION}};
    for (const auto& [text, channel] : NAMES) {
        if (text == name) {
            return channel;
        }
    }
    return std::nullopt;
}

class BvhParser final {
public:
    explicit BvhParser(std::string_view text) {
        std::size_t start = 0;
        while (start < text.size()) {
            while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start])) != 0) {
                ++start;
            }
            std::size_t end = start;
            while (end < text.size() && std::isspace(static_cast<unsigned char>(text[end])) == 0) {
                ++end;
            }
            if (end > start) {
                m_tokens.push_back(text.substr(start, end - start));
            }
            start = end;
        }
    }

    ToolResult<MotionTake> parse() {
        if (!expect("HIERARCHY")) {
            return fail("the file does not start with HIERARCHY");
        }
        while (peek() == "ROOT") {
            next();
            if (!parseJoint(-1, std::string(next()))) {
                return fail(m_problem);
            }
        }
        if (m_take.m_skeleton.m_names.empty()) {
            return fail("the hierarchy has no ROOT joint");
        }
        if (!expect("MOTION") || !expect("Frames:")) {
            return fail("the MOTION section does not start with Frames:");
        }
        const std::optional<double> frames = number();
        if (!frames || *frames < 0.0 || *frames != std::floor(*frames) || !expect("Frame") || !expect("Time:")) {
            return fail("the frame count or Frame Time: is missing");
        }
        const std::optional<double> frameSeconds = number();
        if (!frameSeconds || *frameSeconds <= 0.0) {
            return fail("the frame time is not a positive number");
        }
        m_take.m_frameSeconds = *frameSeconds;
        const std::size_t joints = m_take.m_skeleton.m_names.size();
        m_take.m_poses.reserve(static_cast<std::size_t>(*frames) * joints);
        for (std::size_t frame = 0; frame < static_cast<std::size_t>(*frames); ++frame) {
            for (std::size_t joint = 0; joint < joints; ++joint) {
                std::optional<Common::RigidTransform> local = readJointFrame(joint);
                if (!local) {
                    return fail("frame " + std::to_string(frame) + " has too few values or one that is not a number");
                }
                m_take.m_poses.push_back(*local);
            }
        }
        return ToolResult<MotionTake>::success(std::move(m_take));
    }

private:
    [[nodiscard]] std::string_view peek() const {
        return m_position < m_tokens.size() ? m_tokens[m_position] : std::string_view{};
    }

    std::string_view next() {
        return m_position < m_tokens.size() ? m_tokens[m_position++] : std::string_view{};
    }

    bool expect(std::string_view token) {
        return next() == token;
    }

    std::optional<double> number() {
        const std::string_view token = next();
        double value = 0.0;
        const std::from_chars_result result = std::from_chars(token.data(), token.data() + token.size(), value);
        if (token.empty() || result.ec != std::errc{} || result.ptr != token.data() + token.size()) {
            return std::nullopt;
        }
        return value;
    }

    std::optional<Common::Vec3d> offset() {
        if (!expect("OFFSET")) {
            return std::nullopt;
        }
        const std::optional<double> x = number();
        const std::optional<double> y = number();
        const std::optional<double> z = number();
        if (!x || !y || !z) {
            return std::nullopt;
        }
        return Common::Vec3d{*x, *y, *z};
    }

    std::size_t addJoint(std::int32_t parent, std::string name, const Common::Vec3d& jointOffset) {
        m_take.m_skeleton.m_names.push_back(std::move(name));
        m_take.m_skeleton.m_parents.push_back(parent);
        m_take.m_skeleton.m_offsets.push_back(jointOffset);
        m_channels.emplace_back();
        return m_take.m_skeleton.m_names.size() - 1;
    }

    bool parseJoint(std::int32_t parent, std::string name) {
        if (name.empty() || !expect("{")) {
            m_problem = "joint '" + name + "' has no opening brace";
            return false;
        }
        const std::optional<Common::Vec3d> jointOffset = offset();
        if (!jointOffset) {
            m_problem = "joint '" + name + "' has no OFFSET of three numbers";
            return false;
        }
        const std::size_t joint = addJoint(parent, name, *jointOffset);
        if (!expect("CHANNELS")) {
            m_problem = "joint '" + name + "' has no CHANNELS";
            return false;
        }
        const std::optional<double> count = number();
        if (!count || *count < 0.0 || *count > 6.0 || *count != std::floor(*count)) {
            m_problem = "joint '" + name + "' has a channel count other than 0 to 6";
            return false;
        }
        for (int channel = 0; channel < static_cast<int>(*count); ++channel) {
            const std::optional<Channel> parsed = parseChannel(next());
            if (!parsed) {
                m_problem = "joint '" + name + "' has an unknown channel";
                return false;
            }
            m_channels[joint].push_back(*parsed);
        }
        while (true) {
            const std::string_view token = next();
            if (token == "}") {
                return true;
            }
            if (token == "JOINT") {
                if (!parseJoint(static_cast<std::int32_t>(joint), std::string(next()))) {
                    return false;
                }
            } else if (token == "End" && expect("Site") && expect("{")) {
                const std::optional<Common::Vec3d> endOffset = offset();
                if (!endOffset || !expect("}")) {
                    m_problem = "the end site of '" + name + "' has no OFFSET or closing brace";
                    return false;
                }
                static_cast<void>(
                    addJoint(static_cast<std::int32_t>(joint), name + std::string(END_SUFFIX), *endOffset));
            } else {
                m_problem = "joint '" + name + "' holds something other than JOINT, End Site or a closing brace";
                return false;
            }
        }
    }

    std::optional<Common::RigidTransform> readJointFrame(std::size_t joint) {
        Common::RigidTransform local{.translation = m_take.m_skeleton.m_offsets[joint]};
        bool positioned = false;
        for (const Channel channel : m_channels[joint]) {
            const std::optional<double> value = number();
            if (!value) {
                return std::nullopt;
            }
            switch (channel) {
                case Channel::X_POSITION:
                case Channel::Y_POSITION:
                case Channel::Z_POSITION:
                    if (!positioned) {
                        local.translation = Common::Vec3d{};
                        positioned = true;
                    }
                    if (channel == Channel::X_POSITION) {
                        local.translation.x = *value;
                    } else if (channel == Channel::Y_POSITION) {
                        local.translation.y = *value;
                    } else {
                        local.translation.z = *value;
                    }
                    break;
                case Channel::X_ROTATION:
                case Channel::Y_ROTATION:
                case Channel::Z_ROTATION:
                    local.rotation = local.rotation * basisRotation(
                                                          static_cast<std::size_t>(channel) -
                                                              static_cast<std::size_t>(Channel::X_ROTATION),
                                                          *value * DEGREES_TO_RADIANS);
                    break;
            }
        }
        return local;
    }

    ToolResult<MotionTake> fail(std::string message) const {
        return Common::toolFailure<MotionTake>(ToolErrorCode::INVALID_DATA, "BVH: " + std::move(message));
    }

    std::vector<std::string_view> m_tokens;
    std::size_t m_position = 0;
    MotionTake m_take;
    std::vector<std::vector<Channel>> m_channels;
    std::string m_problem;
};

}  // namespace

ToolResult<MotionTake> readBvh(std::string_view text) {
    return BvhParser(text).parse();
}

}  // namespace MakersDozen::Tools::Motion
