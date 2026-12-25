#include "Engine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <thread>
#include <utility>

#include "Memory.h"
#include "ggml-cpu.h"

namespace MakersDozen::Tools::MotionModel {
namespace {

using Common::ToolErrorCode;
using Common::ToolResult;

/// The most operations and tensors in one computation.
constexpr std::size_t LARGEST_COMPUTATION = 4096;

[[nodiscard]] std::string megabytes(std::uint64_t bytes) {
    return std::to_string((bytes + 999'999) / 1'000'000) + " MB";
}

/// Keeps what the library prints to what went wrong.
void printErrors(ggml_log_level level, const char* text, void*) {
    if (level == GGML_LOG_LEVEL_ERROR) {
        std::fputs(text, stderr);
    }
}

}  // namespace

void addLinear(
    std::vector<WeightShape>& shapes,
    const std::string& name,
    std::int64_t inputs,
    std::int64_t outputs,
    bool biased) {
    shapes.push_back({name + ".weight", inputs, outputs});
    if (biased) {
        shapes.push_back({name + ".bias", outputs});
    }
}

ggml_tensor* Weights::at(const std::string& name) const {
    const auto found = m_tensors.find(name);
    return found == m_tensors.end() ? nullptr : found->second;
}

Computation::Computation(const Weights& weights) :
        m_weights(weights),
        m_context(ggml_init(
            {.mem_size =
                 LARGEST_COMPUTATION * ggml_tensor_overhead() + ggml_graph_overhead_custom(LARGEST_COMPUTATION, false),
             .mem_buffer = nullptr,
             .no_alloc = true})) {
}

ggml_context* Computation::context() const noexcept {
    return m_context.get();
}

ggml_tensor* Computation::weight(const std::string& name) const {
    return m_weights.at(name);
}

ggml_tensor* Computation::input(std::span<const float> values, std::size_t width) {
    ggml_tensor* tensor = ggml_new_tensor_2d(
        context(), GGML_TYPE_F32, static_cast<std::int64_t>(width), static_cast<std::int64_t>(values.size() / width));
    ggml_set_input(tensor);
    m_inputs.push_back({tensor, values.data()});
    return tensor;
}

ggml_tensor* Computation::input(std::vector<std::int32_t> values) {
    m_integers.push_back(std::move(values));
    ggml_tensor* tensor =
        ggml_new_tensor_1d(context(), GGML_TYPE_I32, static_cast<std::int64_t>(m_integers.back().size()));
    ggml_set_input(tensor);
    m_inputs.push_back({tensor, m_integers.back().data()});
    return tensor;
}

ggml_tensor* Computation::linear(const std::string& name, ggml_tensor* values) const {
    ggml_tensor* result = ggml_mul_mat(context(), weight(name + ".weight"), values);
    ggml_tensor* bias = weight(name + ".bias");
    return bias == nullptr ? result : ggml_add(context(), result, bias);
}

ggml_tensor*
Computation::attention(const std::string& name, ggml_tensor* queries, ggml_tensor* source, ggml_tensor* places) const {
    ggml_context* c = context();
    const auto inHeads = [&](const char* part, ggml_tensor* values, bool turned) {
        ggml_tensor* found = linear(name + part, values);
        found = ggml_reshape_3d(c, found, HEAD_WIDTH, found->ne[0] / HEAD_WIDTH, found->ne[1]);
        return turned ? ggml_rope(c, found, places, HEAD_WIDTH, 0) : found;
    };
    ggml_tensor* q = ggml_permute(c, inHeads(".q", queries, places != nullptr), 0, 2, 1, 3);
    ggml_tensor* k = ggml_permute(c, inHeads(".k", source, places != nullptr), 0, 2, 1, 3);
    ggml_tensor* v = ggml_cont(c, ggml_permute(c, inHeads(".v", source, false), 1, 2, 0, 3));
    ggml_tensor* shares =
        ggml_soft_max_ext(c, ggml_mul_mat(c, k, q), nullptr, 1.0f / std::sqrt(static_cast<float>(HEAD_WIDTH)), 0.0f);
    ggml_tensor* found = ggml_permute(c, ggml_mul_mat(c, v, shares), 0, 2, 1, 3);
    return linear(name + ".o", ggml_cont_2d(c, found, found->ne[0] * found->ne[1], found->ne[2]));
}

ggml_tensor* Computation::normalised(ggml_tensor* values, float least) const {
    return ggml_norm(context(), values, least);
}

ToolResult<std::unique_ptr<Engine>> Engine::create(const NetworkSettings& settings) {
    ggml_log_set(printErrors, nullptr);
    std::unique_ptr<Engine> engine(new Engine);
    engine->m_backend.reset(ggml_backend_init_best());
    if (engine->m_backend == nullptr) {
        return Common::toolFailure<std::unique_ptr<Engine>>(
            ToolErrorCode::UNSUPPORTED, "this machine has no device that can run the motion model");
    }
    if (ggml_backend_is_cpu(engine->m_backend.get())) {
        const std::uint32_t threads =
            settings.m_threads > 0 ? settings.m_threads : std::max(1u, std::thread::hardware_concurrency());
        ggml_backend_cpu_set_n_threads(engine->m_backend.get(), static_cast<int>(threads));
    }
    engine->m_allocator.reset(ggml_gallocr_new(ggml_backend_get_default_buffer_type(engine->m_backend.get())));
    engine->m_memoryLimit = settings.m_memoryLimit;
    return ToolResult<std::unique_ptr<Engine>>::success(std::move(engine));
}

ToolResult<void> Engine::checkRoom(std::uint64_t bytes, const std::string& purpose) const {
    const std::optional<std::uint64_t> free = m_memoryLimit ? m_memoryLimit : freeMemory();
    if (free && bytes > *free) {
        return Common::toolFailure<void>(
            ToolErrorCode::UNSUPPORTED,
            "not enough memory: " + purpose + " needs " + megabytes(bytes) + " and " + megabytes(*free) + " are free");
    }
    return ToolResult<void>::success();
}

ToolResult<std::unique_ptr<Weights>> Engine::load(ModelFile& file, std::span<const WeightShape> shapes) const {
    using Pointer = std::unique_ptr<Weights>;
    auto weights = std::make_unique<Weights>();
    weights->m_context.reset(
        ggml_init({.mem_size = (shapes.size() + 1) * ggml_tensor_overhead(), .mem_buffer = nullptr, .no_alloc = true}));
    for (const WeightShape& shape : shapes) {
        const ggml_tensor* stored = file.tensor(shape.m_name);
        if (stored == nullptr) {
            return file.failure<Pointer>("has no " + shape.m_name);
        }
        if (stored->ne[0] != shape.m_width || ggml_nrows(stored) != shape.m_rows ||
            (stored->type != GGML_TYPE_F32 && stored->type != GGML_TYPE_F16 && stored->type != GGML_TYPE_Q8_0)) {
            return file.failure<Pointer>("the numbers of " + shape.m_name + " have another shape than expected");
        }
        ggml_tensor* tensor = ggml_dup_tensor(weights->m_context.get(), stored);
        ggml_set_name(tensor, shape.m_name.c_str());
        weights->m_tensors[shape.m_name] = tensor;
    }
    ggml_backend_buffer_type_t type = ggml_backend_get_default_buffer_type(m_backend.get());
    const std::size_t size = ggml_backend_alloc_ctx_tensors_from_buft_size(weights->m_context.get(), type);
    const std::string purpose = "reading " + file.path().string();
    if (const ToolResult<void> room = checkRoom(size, purpose); !room) {
        return ToolResult<Pointer>::failure(room.error());
    }
    weights->m_buffer.reset(ggml_backend_alloc_ctx_tensors_from_buft(weights->m_context.get(), type));
    if (weights->m_buffer == nullptr) {
        return Common::toolFailure<Pointer>(
            ToolErrorCode::UNSUPPORTED, "not enough memory: " + purpose + " needs " + megabytes(size));
    }
    ggml_backend_buffer_set_usage(weights->m_buffer.get(), GGML_BACKEND_BUFFER_USAGE_WEIGHTS);
    std::vector<std::byte> bytes;
    for (const auto& [name, tensor] : weights->m_tensors) {
        bytes.resize(ggml_nbytes(tensor));
        if (const ToolResult<void> done = file.read(*tensor, bytes); !done) {
            return ToolResult<Pointer>::failure(done.error());
        }
        ggml_backend_tensor_set(tensor, bytes.data(), 0, bytes.size());
    }
    return ToolResult<Pointer>::success(std::move(weights));
}

ToolResult<std::vector<float>> Engine::run(const Computation& computation, ggml_tensor* output) {
    using Result = ToolResult<std::vector<float>>;
    ggml_set_output(output);
    ggml_cgraph* graph = ggml_new_graph_custom(computation.context(), LARGEST_COMPUTATION, false);
    ggml_build_forward_expand(graph, output);
    std::size_t size = 0;
    ggml_gallocr_reserve_n_size(m_allocator.get(), graph, nullptr, nullptr, &size);
    const std::string purpose = "one step of the motion model";
    if (size > ggml_gallocr_get_buffer_size(m_allocator.get(), 0)) {
        if (const ToolResult<void> room = checkRoom(size, purpose); !room) {
            return Result::failure(room.error());
        }
        ggml_gallocr_reserve(m_allocator.get(), graph);
    }
    if (ggml_gallocr_get_buffer_size(m_allocator.get(), 0) < size ||
        !ggml_gallocr_alloc_graph(m_allocator.get(), graph)) {
        return Common::toolFailure<std::vector<float>>(
            ToolErrorCode::UNSUPPORTED, "not enough memory: " + purpose + " needs " + megabytes(size));
    }
    for (const Computation::Input& input : computation.m_inputs) {
        ggml_backend_tensor_set(input.m_tensor, input.m_values, 0, ggml_nbytes(input.m_tensor));
    }
    if (ggml_backend_graph_compute(m_backend.get(), graph) != GGML_STATUS_SUCCESS) {
        return Common::toolFailure<std::vector<float>>(ToolErrorCode::UNSUPPORTED, purpose + " could not be computed");
    }
    std::vector<float> values(static_cast<std::size_t>(ggml_nelements(output)));
    ggml_backend_tensor_get(output, values.data(), 0, ggml_nbytes(output));
    return Result::success(std::move(values));
}

}  // namespace MakersDozen::Tools::MotionModel
