#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

#include "MakersDozen/Tools/MotionModel/ModelInfo.h"
#include "MakersDozen/Tools/MotionModel/Networks.h"

namespace MakersDozen::Tools::MotionModel {

/// How the networks run.
struct NetworkSettings {
    /// The number of threads; 0 for one per core that other programs leave free. The threads wait for each other all the
    /// time, so more of them than there are free cores take many times longer. The outcome is the same with any number.
    std::uint32_t m_threads = 0;
    /// The most memory, in bytes, that weights and working space may take; absent for what the machine has free.
    std::optional<std::uint64_t> m_memoryLimit{};
};

/// DistilBERT, read from a text model file. Its weights are in memory only while it encodes.
class GgmlTextEncoder final : public TextEncoderInterface {
public:
    /// Opens the text model at `path`, whose SHA-256 has to be `hash`: it is checked before anything in the file is
    /// read. Fails with `IO_FAILED` when the file cannot be read and with `INVALID_DATA` when it is another file or not
    /// a text model.
    [[nodiscard]] static Common::ToolResult<std::unique_ptr<GgmlTextEncoder>>
    create(const std::filesystem::path& path, const std::string& hash, const NetworkSettings& settings = {});

    ~GgmlTextEncoder() override;
    GgmlTextEncoder(const GgmlTextEncoder&) = delete;
    GgmlTextEncoder& operator=(const GgmlTextEncoder&) = delete;

    /// Fails with `UNSUPPORTED`, naming both amounts, when memory is short.
    [[nodiscard]] Common::ToolResult<EncodedText> encode(std::string_view prompt) override;

private:
    struct State;
    explicit GgmlTextEncoder(std::unique_ptr<State> state);
    std::unique_ptr<State> m_state;
};

/// The two-stage network, the length head and, when the file has one, the scorer, read from a motion model file. The
/// weights are read when they are first needed. Every call fails with `UNSUPPORTED`, naming both amounts, when memory
/// is short.
class GgmlMotionNetwork final : public MotionNetworkInterface {
public:
    /// Opens the motion model at `path`; with a `hash`, the file's SHA-256 has to be that, which is checked before
    /// anything in the file is read. Fails with `IO_FAILED` when the file cannot be read and with `INVALID_DATA` when
    /// it is another file, not a motion model, or made for other features.
    [[nodiscard]] static Common::ToolResult<std::unique_ptr<GgmlMotionNetwork>> create(
        const std::filesystem::path& path,
        const std::optional<std::string>& hash,
        const NetworkSettings& settings = {});

    ~GgmlMotionNetwork() override;
    GgmlMotionNetwork(const GgmlMotionNetwork&) = delete;
    GgmlMotionNetwork& operator=(const GgmlMotionNetwork&) = delete;

    [[nodiscard]] const ModelInfo& info() const noexcept;
    /// The file's SHA-256.
    [[nodiscard]] const std::string& hash() const noexcept;

    [[nodiscard]] Common::ToolResult<void> evaluate(const DenoiserInput& input, std::span<float> finished) override;
    [[nodiscard]] Common::ToolResult<double> likelySeconds(const EncodedText& words) override;
    [[nodiscard]] Common::ToolResult<std::vector<float>> wordsVector(const EncodedText& words) override;
    [[nodiscard]] Common::ToolResult<std::vector<float>> clipVector(std::span<const float> features, std::size_t frames)
        override;

private:
    struct State;
    explicit GgmlMotionNetwork(std::unique_ptr<State> state);
    std::unique_ptr<State> m_state;
};

}  // namespace MakersDozen::Tools::MotionModel
