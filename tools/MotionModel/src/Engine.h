#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/MotionModel/GgmlNetworks.h"
#include "ModelFile.h"
#include "ggml-cpp.h"

namespace MakersDozen::Tools::MotionModel {

/// The width of an attention head.
inline constexpr std::int64_t HEAD_WIDTH = 64;

/// The most layers a stack may have, so that a computation keeps within its bounds.
inline constexpr std::uint32_t MOST_LAYERS = 48;

/// A tensor a network needs from its file: `m_rows` rows of `m_width` numbers.
struct WeightShape {
    std::string m_name;
    std::int64_t m_width = 0;
    std::int64_t m_rows = 1;
};

/// A linear layer from `inputs` numbers to `outputs`, as the shapes of `<name>.weight` and, with `biased`,
/// `<name>.bias`.
void addLinear(
    std::vector<WeightShape>& shapes,
    const std::string& name,
    std::int64_t inputs,
    std::int64_t outputs,
    bool biased);

/// A network's weights in the memory it computes in.
class Weights final {
public:
    [[nodiscard]] ggml_tensor* at(const std::string& name) const;

private:
    friend class Engine;
    ggml_context_ptr m_context;
    ggml_backend_buffer_ptr m_buffer;
    std::map<std::string, ggml_tensor*> m_tensors;
};

/// One computation: its inputs and the operations on them.
class Computation final {
public:
    explicit Computation(const Weights& weights);

    [[nodiscard]] ggml_context* context() const noexcept;
    [[nodiscard]] ggml_tensor* weight(const std::string& name) const;

    /// `values` as rows of `width` numbers. They have to stay where they are until the computation has run.
    [[nodiscard]] ggml_tensor* input(std::span<const float> values, std::size_t width);
    [[nodiscard]] ggml_tensor* input(std::vector<std::int32_t> values);

    /// `values` through the linear layer `name`, which has a bias when the file has one.
    [[nodiscard]] ggml_tensor* linear(const std::string& name, ggml_tensor* values) const;
    /// Attention from the rows of `queries` to those of `source` with the layers `<name>.q`, `k`, `v` and `o`. With
    /// `places`, one number a row, both sides are turned pair by pair by an angle that grows with the place.
    [[nodiscard]] ggml_tensor*
    attention(const std::string& name, ggml_tensor* queries, ggml_tensor* source, ggml_tensor* places) const;
    /// Every row less its mean and divided by its spread.
    [[nodiscard]] ggml_tensor* normalised(ggml_tensor* values, float least) const;

private:
    friend class Engine;
    struct Input {
        ggml_tensor* m_tensor = nullptr;
        const void* m_values = nullptr;
    };
    const Weights& m_weights;
    ggml_context_ptr m_context;
    std::vector<Input> m_inputs;
    std::vector<std::vector<std::int32_t>> m_integers;
};

/// Runs computations on one device.
class Engine final {
public:
    /// Fails with `UNSUPPORTED` when no device can compute.
    [[nodiscard]] static Common::ToolResult<std::unique_ptr<Engine>> create(const NetworkSettings& settings);

    /// Reads the tensors of `shapes` from `file`. Fails with `INVALID_DATA` when one is missing or has another shape,
    /// and with `UNSUPPORTED` when memory is short.
    [[nodiscard]] Common::ToolResult<std::unique_ptr<Weights>> load(
        ModelFile& file,
        std::span<const WeightShape> shapes) const;

    /// The numbers of `output`, worked out from the inputs of `computation`. Fails with `UNSUPPORTED` when memory is
    /// short.
    [[nodiscard]] Common::ToolResult<std::vector<float>> run(const Computation& computation, ggml_tensor* output);

private:
    Engine() = default;
    /// Fails when `bytes` more for `purpose` are not there.
    [[nodiscard]] Common::ToolResult<void> checkRoom(std::uint64_t bytes, const std::string& purpose) const;

    ggml_backend_ptr m_backend;
    ggml_gallocr_ptr m_allocator;
    std::optional<std::uint64_t> m_memoryLimit;
};

}  // namespace MakersDozen::Tools::MotionModel
