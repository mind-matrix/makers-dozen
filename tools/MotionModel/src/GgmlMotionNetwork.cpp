#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <utility>

#include "Engine.h"
#include "MakersDozen/Tools/Common/Math.h"
#include "MakersDozen/Tools/Motion/MotionFeatures.h"
#include "MakersDozen/Tools/MotionModel/GgmlNetworks.h"
#include "ModelFile.h"

namespace MakersDozen::Tools::MotionModel {
namespace {

using Common::ToolErrorCode;
using Common::ToolResult;
namespace Layout = Motion::WorldFeatureLayout;

constexpr std::uint32_t FORMAT = 1;
constexpr float SMALLEST_SPREAD = 1e-6f;
/// The root stage's numbers: x, height, z and the cosine and sine of the heading.
constexpr std::size_t ROOT_WIDTH = 5;
/// The path as the body stage sees it: turn rate, ground speed sideways and forwards, height.
constexpr std::size_t LOCAL_WIDTH = 4;
constexpr std::int64_t TIME_WIDTH = 256;
constexpr std::int64_t LENGTH_WIDTH = 256;
/// The lengths the length head chooses from start at 2 seconds, half a second apart.
constexpr std::int64_t LENGTHS = 17;
constexpr double SHORTEST = 2.0;
constexpr double LENGTH_STEP = 0.5;
/// A layer's scales and shifts: four rows for each of its three parts.
constexpr std::int64_t MODULATIONS = 12;

struct StackSize {
    std::uint32_t m_layers = 0;
    std::int64_t m_width = 0;
};

struct MotionSizes {
    std::size_t m_features = 0;
    std::int64_t m_words = 0;
    StackSize m_root;
    StackSize m_body;
    std::int64_t m_scorerWidth = 0;
    std::uint32_t m_scorerMotionLayers = 0;
    std::uint32_t m_scorerTextLayers = 0;
};

[[nodiscard]] std::string key(const std::string& name) {
    return "md.motion." + name;
}

[[nodiscard]] bool canRun(const StackSize& size) {
    return size.m_layers > 0 && size.m_layers <= MOST_LAYERS && size.m_width > 0 && size.m_width % HEAD_WIDTH == 0;
}

[[nodiscard]] ToolResult<Motion::ClipSkeleton> readSkeleton(const ModelFile& file) {
    Motion::ClipSkeleton skeleton{
        .m_names = file.texts(key("bones")), .m_parents = file.integers(key("bone_parents")), .m_rest = {}};
    const std::vector<float> rotations = file.reals(key("rest_rotations"));
    const std::vector<float> offsets = file.reals(key("rest_offsets"));
    const std::size_t bones = skeleton.m_names.size();
    if (bones == 0 || skeleton.m_parents.size() != bones || rotations.size() != 4 * bones ||
        offsets.size() != 3 * bones) {
        return file.failure<Motion::ClipSkeleton>("its bones are incomplete");
    }
    for (std::size_t bone = 0; bone < bones; ++bone) {
        const float* q = rotations.data() + 4 * bone;
        const float* p = offsets.data() + 3 * bone;
        skeleton.m_rest.push_back(
            {Common::toMat3(Common::normalize(Common::Quatd{q[0], q[1], q[2], q[3]})), {p[0], p[1], p[2]}});
    }
    return ToolResult<Motion::ClipSkeleton>::success(std::move(skeleton));
}

[[nodiscard]] ToolResult<ModelInfo> readInfo(ModelFile& file) {
    if (file.number(key("format")) != FORMAT) {
        return file.failure<ModelInfo>("not a motion model of format " + std::to_string(FORMAT));
    }
    ModelInfo info;
    info.m_version = file.text(key("version")).value_or("");
    if (const std::uint32_t layout = file.number(key("feature_layout")).value_or(0); layout != Layout::VERSION) {
        return file.failure<ModelInfo>(
            "model " + info.m_version + " was made for feature layout " + std::to_string(layout) +
            "; this program has layout " + std::to_string(Layout::VERSION));
    }
    if (const float seconds = file.real(key("frame_seconds")).value_or(0.0f);
        std::abs(seconds - Motion::DATASET_FRAME_SECONDS) > 1e-6) {
        return file.failure<ModelInfo>("model " + info.m_version + " was not made for 30 frames a second");
    }
    ToolResult<Motion::ClipSkeleton> skeleton = readSkeleton(file);
    if (!skeleton) {
        return ToolResult<ModelInfo>::failure(skeleton.error());
    }
    info.m_skeleton = std::move(skeleton).value();
    const std::size_t features = Layout::width(info.m_skeleton.m_names.size());
    for (const auto& [name, values] : {std::pair{"mean", &info.m_mean}, {"spread", &info.m_spread}}) {
        ToolResult<std::vector<float>> read = file.values(name, features);
        if (!read) {
            return ToolResult<ModelInfo>::failure(read.error());
        }
        if (read.value().size() != features) {
            return file.failure<ModelInfo>(std::string("has no ") + name);
        }
        *values = std::move(read).value();
    }
    info.m_steps = file.number(key("steps")).value_or(info.m_steps);
    info.m_noiseWidth = file.real(key("noise_width")).value_or(static_cast<float>(info.m_noiseWidth));
    info.m_textGuidance = file.real(key("text_guidance")).value_or(static_cast<float>(info.m_textGuidance));
    info.m_targetGuidance = file.real(key("target_guidance")).value_or(static_cast<float>(info.m_targetGuidance));
    info.m_textModelHash = file.text(key("text_model_sha256")).value_or("");
    info.m_manifestHash = file.text(key("manifest_sha256")).value_or("");
    info.m_codeCommit = file.text(key("code_commit")).value_or("");
    info.m_licence = file.text(key("licence")).value_or("");
    info.m_credits = file.texts(key("credits"));
    info.m_sources = file.texts(key("sources"));
    info.m_terms = file.texts(key("terms"));
    info.m_styles = file.texts(key("styles"));
    info.m_isPilot = file.flag(key("is_pilot")).value_or(false);
    const std::vector<std::string> captions = file.texts(key("captions"));
    const std::vector<std::string> segments = file.texts(key("captions.takes"));
    ToolResult<std::vector<float>> vectors = file.values("captions.vectors", MATCH_WIDTH);
    if (!vectors) {
        return ToolResult<ModelInfo>::failure(vectors.error());
    }
    if (segments.size() != captions.size() || vectors.value().size() != MATCH_WIDTH * captions.size()) {
        return file.failure<ModelInfo>("its captions are incomplete");
    }
    for (std::size_t index = 0; index < captions.size(); ++index) {
        info.m_captions.push_back({captions[index], segments[index]});
    }
    info.m_captionVectors = std::move(vectors).value();
    return ToolResult<ModelInfo>::success(std::move(info));
}

[[nodiscard]] ToolResult<MotionSizes> readSizes(const ModelFile& file, const ModelInfo& info) {
    const auto stack = [&](const std::string& name) {
        return StackSize{
            file.number(key(name + ".layers")).value_or(0),
            static_cast<std::int64_t>(file.number(key(name + ".width")).value_or(0))};
    };
    const ggml_tensor* start = file.tensor("text.start");
    MotionSizes sizes{
        .m_features = info.m_mean.size(),
        .m_words = start == nullptr ? 0 : start->ne[0],
        .m_root = stack("root"),
        .m_body = stack("body"),
        .m_scorerWidth = static_cast<std::int64_t>(file.number(key("scorer.width")).value_or(0)),
        .m_scorerMotionLayers = file.number(key("scorer.motion.layers")).value_or(0),
        .m_scorerTextLayers = file.number(key("scorer.text.layers")).value_or(0)};
    const bool scorerRuns = sizes.m_scorerWidth == 0 || (canRun({sizes.m_scorerMotionLayers, sizes.m_scorerWidth}) &&
                                                         canRun({sizes.m_scorerTextLayers, sizes.m_scorerWidth}));
    if (!canRun(sizes.m_root) || !canRun(sizes.m_body) || sizes.m_words == 0 || !scorerRuns) {
        return file.failure<MotionSizes>("its network has sizes this program cannot run");
    }
    return ToolResult<MotionSizes>::success(sizes);
}

[[nodiscard]] std::string layerName(const std::string& stack, std::uint32_t layer) {
    return stack + "." + std::to_string(layer);
}

void addStage(
    std::vector<WeightShape>& shapes,
    const std::string& name,
    const StackSize& size,
    std::int64_t inputs,
    std::int64_t outputs,
    std::int64_t words) {
    const std::int64_t width = size.m_width;
    addLinear(shapes, name + ".time.1", TIME_WIDTH, width, true);
    addLinear(shapes, name + ".time.2", width, width, true);
    addLinear(shapes, name + ".in", inputs, width, true);
    addLinear(shapes, name + ".out", width, outputs, true);
    for (std::uint32_t layer = 0; layer < size.m_layers; ++layer) {
        const std::string prefix = layerName(name, layer);
        for (const char* part : {".q", ".k", ".v", ".o"}) {
            const bool fromWords = part[1] == 'k' || part[1] == 'v';
            addLinear(shapes, prefix + ".attn" + part, width, width, false);
            addLinear(shapes, prefix + ".cross" + part, fromWords ? words : width, width, false);
        }
        addLinear(shapes, prefix + ".ff.1", width, 4 * width, true);
        addLinear(shapes, prefix + ".ff.2", 4 * width, width, true);
        shapes.push_back({prefix + ".mod", width, MODULATIONS});
    }
}

void addScorerHalf(
    std::vector<WeightShape>& shapes,
    const std::string& name,
    std::uint32_t layers,
    std::int64_t width,
    std::int64_t inputs) {
    shapes.push_back({name + ".start", width});
    addLinear(shapes, name + ".in", inputs, width, true);
    addLinear(shapes, name + ".out", width, static_cast<std::int64_t>(MATCH_WIDTH), true);
    for (std::uint32_t layer = 0; layer < layers; ++layer) {
        const std::string prefix = layerName(name, layer);
        for (const char* part : {".attn.q", ".attn.k", ".attn.v", ".attn.o"}) {
            addLinear(shapes, prefix + part, width, width, false);
        }
        addLinear(shapes, prefix + ".ff.1", width, 4 * width, true);
        addLinear(shapes, prefix + ".ff.2", 4 * width, width, true);
    }
}

[[nodiscard]] std::vector<WeightShape> shapesOf(const MotionSizes& sizes, std::size_t styles) {
    const auto features = static_cast<std::int64_t>(sizes.m_features);
    const auto body = features - static_cast<std::int64_t>(ROOT_WIDTH);
    std::vector<WeightShape> shapes{{"text.start", sizes.m_words}};
    if (styles > 0) {
        shapes.push_back({"style.embedding", sizes.m_words, static_cast<std::int64_t>(styles)});
    }
    addLinear(shapes, "length.1", sizes.m_words, LENGTH_WIDTH, true);
    addLinear(shapes, "length.2", LENGTH_WIDTH, LENGTHS, true);
    addStage(shapes, "root", sizes.m_root, 2 * features, ROOT_WIDTH, sizes.m_words);
    addStage(shapes, "body", sizes.m_body, 2 * body + static_cast<std::int64_t>(LOCAL_WIDTH), body, sizes.m_words);
    if (sizes.m_scorerWidth > 0) {
        addScorerHalf(shapes, "scorer.motion", sizes.m_scorerMotionLayers, sizes.m_scorerWidth, features);
        addScorerHalf(shapes, "scorer.text", sizes.m_scorerTextLayers, sizes.m_scorerWidth, sizes.m_words);
    }
    return shapes;
}

/// The step time as cosines and sines, from fast to slow.
[[nodiscard]] std::vector<float> timeWaves(double time) {
    constexpr std::size_t HALF = static_cast<std::size_t>(TIME_WIDTH) / 2;
    std::vector<float> waves(2 * HALF);
    for (std::size_t index = 0; index < HALF; ++index) {
        const double rate = std::exp(-std::log(10000.0) * static_cast<double>(index) / static_cast<double>(HALF));
        waves[index] = static_cast<float>(std::cos(1000.0 * time * rate));
        waves[HALF + index] = static_cast<float>(std::sin(1000.0 * time * rate));
    }
    return waves;
}

[[nodiscard]] std::vector<std::int32_t> placesOf(std::int64_t count) {
    std::vector<std::int32_t> places(static_cast<std::size_t>(count));
    std::iota(places.begin(), places.end(), 0);
    return places;
}

[[nodiscard]] ggml_tensor* feedForward(const Computation& computation, const std::string& name, ggml_tensor* values) {
    return computation.linear(name + ".2", ggml_silu(computation.context(), computation.linear(name + ".1", values)));
}

/// The words, and the style after them, as the layers read them: rows of the word vectors' width.
[[nodiscard]] ggml_tensor* wordSequence(Computation& computation, const DenoiserInput& input) {
    ggml_context* c = computation.context();
    ggml_tensor* start = computation.weight("text.start");
    ggml_tensor* words = ggml_reshape_2d(c, start, start->ne[0], 1);
    if (input.m_words != nullptr) {
        words = ggml_concat(c, words, computation.input(input.m_words->m_vectors, input.m_words->m_width), 1);
    }
    if (input.m_style) {
        ggml_tensor* styles = computation.weight("style.embedding");
        const auto place = computation.input(std::vector{static_cast<std::int32_t>(*input.m_style)});
        words = ggml_concat(c, words, ggml_get_rows(c, styles, place), 1);
    }
    return words;
}

/// The stage `name`: rows of numbers to rows of numbers, one a frame.
[[nodiscard]] ggml_tensor* stage(
    Computation& computation,
    const std::string& name,
    std::uint32_t layers,
    ggml_tensor* inputs,
    ggml_tensor* words,
    ggml_tensor* waves) {
    ggml_context* c = computation.context();
    ggml_tensor* time = computation.linear(name + ".time.2", ggml_silu(c, computation.linear(name + ".time.1", waves)));
    ggml_tensor* places = computation.input(placesOf(inputs->ne[1]));
    ggml_tensor* values = computation.linear(name + ".in", inputs);
    for (std::uint32_t layer = 0; layer < layers; ++layer) {
        const std::string prefix = layerName(name, layer);
        ggml_tensor* rows = computation.weight(prefix + ".mod");
        const auto modulated = [&](std::size_t part) {
            const auto row = [&](std::size_t index) {
                return ggml_view_1d(c, rows, rows->ne[0], (4 * part + index) * rows->nb[1]);
            };
            ggml_tensor* scale = ggml_add(c, ggml_mul(c, time, row(0)), row(1));
            ggml_tensor* shift = ggml_add(c, ggml_mul(c, time, row(2)), row(3));
            ggml_tensor* plain = computation.normalised(values, SMALLEST_SPREAD);
            return ggml_add(c, ggml_add(c, plain, ggml_mul(c, plain, scale)), shift);
        };
        ggml_tensor* inner = modulated(0);
        values = ggml_add(c, values, computation.attention(prefix + ".attn", inner, inner, places));
        values = ggml_add(c, values, computation.attention(prefix + ".cross", modulated(1), words, nullptr));
        values = ggml_add(c, values, feedForward(computation, prefix + ".ff", modulated(2)));
    }
    return computation.linear(name + ".out", computation.normalised(values, SMALLEST_SPREAD));
}

/// Half of the scorer: `inputs`, rows of numbers, as one vector.
[[nodiscard]] ggml_tensor*
scorerHalf(Computation& computation, const std::string& name, std::uint32_t layers, ggml_tensor* inputs) {
    ggml_context* c = computation.context();
    ggml_tensor* start = computation.weight(name + ".start");
    ggml_tensor* values =
        ggml_concat(c, ggml_reshape_2d(c, start, start->ne[0], 1), computation.linear(name + ".in", inputs), 1);
    ggml_tensor* places = computation.input(placesOf(values->ne[1]));
    for (std::uint32_t layer = 0; layer < layers; ++layer) {
        const std::string prefix = layerName(name, layer);
        ggml_tensor* inner = computation.normalised(values, SMALLEST_SPREAD);
        values = ggml_add(c, values, computation.attention(prefix + ".attn", inner, inner, places));
        values = ggml_add(
            c, values, feedForward(computation, prefix + ".ff", computation.normalised(values, SMALLEST_SPREAD)));
    }
    ggml_tensor* first = ggml_view_1d(c, values, values->ne[0], 0);
    return computation.linear(name + ".out", computation.normalised(first, SMALLEST_SPREAD));
}

/// `features`, frames of `width` numbers, turned as a whole about the vertical so that the first frame's heading is 0.
void faceForward(std::span<float> features, std::size_t width) {
    const double length =
        std::max(1e-6, std::hypot(double{features[Layout::HEADING_COS]}, double{features[Layout::HEADING_SIN]}));
    const double cos = features[Layout::HEADING_COS] / length;
    const double sin = -features[Layout::HEADING_SIN] / length;
    const auto turn = [&](float& x, float& z) {
        const double oldX = x;
        const double oldZ = z;
        x = static_cast<float>(cos * oldX + sin * oldZ);
        z = static_cast<float>(cos * oldZ - sin * oldX);
    };
    for (std::size_t start = 0; start < features.size(); start += width) {
        const std::span<float> frame = features.subspan(start, width);
        turn(frame[Layout::ROOT_X], frame[Layout::ROOT_Z]);
        turn(frame[Layout::HEADING_SIN], frame[Layout::HEADING_COS]);
        for (std::size_t index = Layout::POSITIONS; index < width - Motion::FOOT_POINT_COUNT; index += 3) {
            turn(frame[index], frame[index + 2]);
        }
    }
}

[[nodiscard]] std::vector<float> ofLengthOne(std::vector<float> values) {
    double sum = 0.0;
    for (const float value : values) {
        sum += double{value} * value;
    }
    for (float& value : values) {
        value = static_cast<float>(value / std::max(std::sqrt(sum), 1e-12));
    }
    return values;
}

}  // namespace

struct GgmlMotionNetwork::State {
    std::unique_ptr<ModelFile> m_file;
    ModelInfo m_info;
    MotionSizes m_sizes;
    NetworkSettings m_settings;
    std::array<float, LOCAL_WIDTH> m_localScale{};
    std::array<float, LOCAL_WIDTH> m_localOffset{};
    std::unique_ptr<Engine> m_engine{};
    std::unique_ptr<Weights> m_weights{};

    [[nodiscard]] ToolResult<void> prepare() {
        if (m_weights != nullptr) {
            return ToolResult<void>::success();
        }
        ToolResult<std::unique_ptr<Engine>> engine = Engine::create(m_settings);
        if (!engine) {
            return ToolResult<void>::failure(engine.error());
        }
        ToolResult<std::unique_ptr<Weights>> weights =
            engine.value()->load(*m_file, shapesOf(m_sizes, m_info.m_styles.size()));
        if (!weights) {
            return ToolResult<void>::failure(weights.error());
        }
        m_engine = std::move(engine).value();
        m_weights = std::move(weights).value();
        return ToolResult<void>::success();
    }

    /// `path`, normalised rows of `ROOT_WIDTH` numbers, as the body stage sees it.
    [[nodiscard]] std::vector<float> localPath(std::span<const float> path) const {
        struct Place {
            double m_x;
            double m_height;
            double m_z;
            double m_cos;
            double m_sin;
        };
        const std::size_t frames = path.size() / ROOT_WIDTH;
        std::vector<Place> places;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            std::array<double, ROOT_WIDTH> values{};
            for (std::size_t index = 0; index < ROOT_WIDTH; ++index) {
                values[index] =
                    double{path[frame * ROOT_WIDTH + index]} * m_info.m_spread[index] + m_info.m_mean[index];
            }
            const double length = std::max(1e-6, std::hypot(values[3], values[4]));
            places.push_back({values[0], values[1], values[2], values[3] / length, values[4] / length});
        }
        std::vector<float> local(frames * LOCAL_WIDTH);
        for (std::size_t frame = 0; frame < frames; ++frame) {
            std::array<double, LOCAL_WIDTH> values{};
            if (frames > 1) {
                const Place& from = places[std::min(frame, frames - 2)];
                const Place& to = places[std::min(frame, frames - 2) + 1];
                const double x = to.m_x - from.m_x;
                const double z = to.m_z - from.m_z;
                values[0] = std::atan2(
                    to.m_sin * from.m_cos - to.m_cos * from.m_sin, to.m_cos * from.m_cos + to.m_sin * from.m_sin);
                values[1] = x * from.m_cos - z * from.m_sin;
                values[2] = x * from.m_sin + z * from.m_cos;
            }
            for (std::size_t index = 0; index < 3; ++index) {
                values[index] /= Motion::DATASET_FRAME_SECONDS;
            }
            values[3] = places[frame].m_height;
            for (std::size_t index = 0; index < LOCAL_WIDTH; ++index) {
                local[frame * LOCAL_WIDTH + index] =
                    static_cast<float>((values[index] - m_localOffset[index]) * m_localScale[index]);
            }
        }
        return local;
    }

    [[nodiscard]] ToolResult<std::vector<float>> runStage(
        const std::string& name,
        const StackSize& size,
        std::span<const float> inputs,
        std::size_t width,
        const DenoiserInput& input) {
        const std::vector<float> waves = timeWaves(input.m_time);
        Computation computation(*m_weights);
        ggml_tensor* words = wordSequence(computation, input);
        return m_engine->run(
            computation,
            stage(
                computation,
                name,
                size.m_layers,
                computation.input(inputs, width),
                words,
                computation.input(waves, waves.size())));
    }

    [[nodiscard]] ToolResult<std::vector<float>>
    runScorer(const std::string& name, std::uint32_t layers, std::span<const float> inputs, std::size_t width) {
        using Result = ToolResult<std::vector<float>>;
        if (m_sizes.m_scorerWidth == 0) {
            return Result::success({});
        }
        if (const ToolResult<void> ready = prepare(); !ready) {
            return Result::failure(ready.error());
        }
        Computation computation(*m_weights);
        ToolResult<std::vector<float>> found =
            m_engine->run(computation, scorerHalf(computation, name, layers, computation.input(inputs, width)));
        return found ? Result::success(ofLengthOne(std::move(found).value())) : std::move(found);
    }
};

GgmlMotionNetwork::GgmlMotionNetwork(std::unique_ptr<State> state) : m_state(std::move(state)) {
}

GgmlMotionNetwork::~GgmlMotionNetwork() = default;

ToolResult<std::unique_ptr<GgmlMotionNetwork>> GgmlMotionNetwork::create(
    const std::filesystem::path& path,
    const std::optional<std::string>& hash,
    const NetworkSettings& settings) {
    using Result = ToolResult<std::unique_ptr<GgmlMotionNetwork>>;
    ToolResult<std::unique_ptr<ModelFile>> file = ModelFile::create(path, hash);
    if (!file) {
        return Result::failure(file.error());
    }
    ToolResult<ModelInfo> info = readInfo(*file.value());
    if (!info) {
        return Result::failure(info.error());
    }
    const ToolResult<MotionSizes> sizes = readSizes(*file.value(), info.value());
    if (!sizes) {
        return Result::failure(sizes.error());
    }
    auto state =
        std::make_unique<State>(State{std::move(file).value(), std::move(info).value(), sizes.value(), settings});
    for (const auto& [name, values] :
         {std::pair{"local.scale", &state->m_localScale}, {"local.offset", &state->m_localOffset}}) {
        const ToolResult<std::vector<float>> read = state->m_file->values(name, LOCAL_WIDTH);
        if (!read || read.value().size() != LOCAL_WIDTH) {
            return state->m_file->failure<std::unique_ptr<GgmlMotionNetwork>>(std::string("has no ") + name);
        }
        std::ranges::copy(read.value(), values->begin());
    }
    return Result::success(std::unique_ptr<GgmlMotionNetwork>(new GgmlMotionNetwork(std::move(state))));
}

const ModelInfo& GgmlMotionNetwork::info() const noexcept {
    return m_state->m_info;
}

const std::string& GgmlMotionNetwork::hash() const noexcept {
    return m_state->m_file->hash();
}

ToolResult<void> GgmlMotionNetwork::evaluate(const DenoiserInput& input, std::span<float> finished) {
    State& state = *m_state;
    const std::size_t features = state.m_sizes.m_features;
    const std::size_t values = input.m_frames * features;
    if (input.m_frames == 0 || input.m_noisy.size() != values || finished.size() != values ||
        input.m_targets.size() != input.m_mask.size() || (!input.m_mask.empty() && input.m_mask.size() != values) ||
        (input.m_words != nullptr && static_cast<std::int64_t>(input.m_words->m_width) != state.m_sizes.m_words) ||
        (input.m_style && *input.m_style >= state.m_info.m_styles.size())) {
        return Common::toolFailure<void>(ToolErrorCode::INVALID_ARGUMENT, "the network's input has the wrong shape");
    }
    if (const ToolResult<void> ready = state.prepare(); !ready) {
        return ready;
    }
    std::vector<float> given(input.m_noisy.begin(), input.m_noisy.end());
    std::vector<float> mask(input.m_mask.begin(), input.m_mask.end());
    mask.resize(values, 0.0f);
    const auto held = [&](std::size_t index, float value) {
        return mask[index] == 0.0f ? value : mask[index] * input.m_targets[index] + (1.0f - mask[index]) * value;
    };
    for (std::size_t index = 0; index < values; ++index) {
        given[index] = held(index, given[index]);
    }
    const auto rowsOf = [&](std::size_t first, std::span<const float> extra, std::size_t extraWidth) {
        std::vector<float> rows;
        rows.reserve(input.m_frames * (2 * (features - first) + extraWidth));
        for (std::size_t frame = 0; frame < input.m_frames; ++frame) {
            for (const std::vector<float>* part : {&given, &mask}) {
                const auto start = part->begin() + static_cast<std::ptrdiff_t>(frame * features);
                rows.insert(
                    rows.end(),
                    start + static_cast<std::ptrdiff_t>(first),
                    start + static_cast<std::ptrdiff_t>(features));
            }
            const std::span<const float> more = extra.subspan(frame * extraWidth, extraWidth);
            rows.insert(rows.end(), more.begin(), more.end());
        }
        return rows;
    };
    ToolResult<std::vector<float>> path =
        state.runStage("root", state.m_sizes.m_root, rowsOf(0, {}, 0), 2 * features, input);
    if (!path) {
        return ToolResult<void>::failure(path.error());
    }
    for (std::size_t index = 0; index < path.value().size(); ++index) {
        path.value()[index] = held(index / ROOT_WIDTH * features + index % ROOT_WIDTH, path.value()[index]);
    }
    const std::size_t bodyWidth = features - ROOT_WIDTH;
    const std::vector<float> local = state.localPath(path.value());
    const ToolResult<std::vector<float>> body = state.runStage(
        "body", state.m_sizes.m_body, rowsOf(ROOT_WIDTH, local, LOCAL_WIDTH), 2 * bodyWidth + LOCAL_WIDTH, input);
    if (!body) {
        return ToolResult<void>::failure(body.error());
    }
    for (std::size_t frame = 0; frame < input.m_frames; ++frame) {
        const std::span<float> row = finished.subspan(frame * features, features);
        std::ranges::copy(std::span(path.value()).subspan(frame * ROOT_WIDTH, ROOT_WIDTH), row.begin());
        std::ranges::copy(
            std::span(body.value()).subspan(frame * bodyWidth, bodyWidth), row.subspan(ROOT_WIDTH).begin());
    }
    return ToolResult<void>::success();
}

ToolResult<double> GgmlMotionNetwork::likelySeconds(const EncodedText& words) {
    State& state = *m_state;
    const std::size_t count = words.m_pieces.size();
    if (count < 3 || static_cast<std::int64_t>(words.m_width) != state.m_sizes.m_words ||
        words.m_vectors.size() != count * words.m_width) {
        return Common::toolFailure<double>(ToolErrorCode::INVALID_ARGUMENT, "the words have the wrong shape");
    }
    if (const ToolResult<void> ready = state.prepare(); !ready) {
        return ToolResult<double>::failure(ready.error());
    }
    std::vector<float> mean(words.m_width, 0.0f);
    for (std::size_t piece = 1; piece + 1 < count; ++piece) {
        for (std::size_t index = 0; index < words.m_width; ++index) {
            mean[index] += words.m_vectors[piece * words.m_width + index] / static_cast<float>(count - 2);
        }
    }
    Computation computation(*state.m_weights);
    const ToolResult<std::vector<float>> scores =
        state.m_engine->run(computation, feedForward(computation, "length", computation.input(mean, mean.size())));
    if (!scores) {
        return ToolResult<double>::failure(scores.error());
    }
    const auto best = std::ranges::max_element(scores.value()) - scores.value().begin();
    return ToolResult<double>::success(SHORTEST + LENGTH_STEP * static_cast<double>(best));
}

ToolResult<std::vector<float>> GgmlMotionNetwork::wordsVector(const EncodedText& words) {
    if (static_cast<std::int64_t>(words.m_width) != m_state->m_sizes.m_words || words.m_vectors.empty()) {
        return Common::toolFailure<std::vector<float>>(
            ToolErrorCode::INVALID_ARGUMENT, "the words have the wrong shape");
    }
    return m_state->runScorer("scorer.text", m_state->m_sizes.m_scorerTextLayers, words.m_vectors, words.m_width);
}

ToolResult<std::vector<float>> GgmlMotionNetwork::clipVector(std::span<const float> features, std::size_t frames) {
    const std::size_t width = m_state->m_sizes.m_features;
    if (frames == 0 || features.size() != frames * width) {
        return Common::toolFailure<std::vector<float>>(
            ToolErrorCode::INVALID_ARGUMENT, "the clip's features have the wrong shape");
    }
    std::vector<float> values(features.begin(), features.end());
    faceForward(values, width);
    for (std::size_t index = 0; index < values.size(); ++index) {
        const std::size_t feature = index % width;
        values[index] = (values[index] - m_state->m_info.m_mean[feature]) / m_state->m_info.m_spread[feature];
    }
    return m_state->runScorer("scorer.motion", m_state->m_sizes.m_scorerMotionLayers, values, width);
}

}  // namespace MakersDozen::Tools::MotionModel
