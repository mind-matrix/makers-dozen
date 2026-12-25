#include <algorithm>
#include <numeric>
#include <utility>

#include "Engine.h"
#include "MakersDozen/Tools/MotionModel/GgmlNetworks.h"
#include "MakersDozen/Tools/MotionModel/WordPieces.h"
#include "ModelFile.h"

namespace MakersDozen::Tools::MotionModel {
namespace {

using Common::ToolResult;

constexpr std::uint32_t FORMAT = 1;
/// What the norms add to a spread before they divide by it.
constexpr float SMALLEST_SPREAD = 1e-12f;

/// The sizes of the encoder in a text model file.
struct TextSizes {
    std::int64_t m_pieces = 0;
    std::int64_t m_places = 0;
    std::uint32_t m_layers = 0;
    std::int64_t m_width = 0;
};

[[nodiscard]] std::string layerName(std::uint32_t layer) {
    return "layer." + std::to_string(layer);
}

[[nodiscard]] std::vector<WeightShape> shapesOf(const TextSizes& sizes) {
    std::vector<WeightShape> shapes{
        {"embeddings.word.weight", sizes.m_width, sizes.m_pieces},
        {"embeddings.position.weight", sizes.m_width, sizes.m_places}};
    const auto addNorm = [&](const std::string& name) {
        shapes.push_back({name + ".weight", sizes.m_width});
        shapes.push_back({name + ".bias", sizes.m_width});
    };
    addNorm("embeddings.norm");
    for (std::uint32_t layer = 0; layer < sizes.m_layers; ++layer) {
        const std::string name = layerName(layer);
        for (const char* part : {".attn.q", ".attn.k", ".attn.v", ".attn.o"}) {
            addLinear(shapes, name + part, sizes.m_width, sizes.m_width, true);
        }
        addNorm(name + ".norm1");
        addLinear(shapes, name + ".ff.1", sizes.m_width, 4 * sizes.m_width, true);
        addLinear(shapes, name + ".ff.2", 4 * sizes.m_width, sizes.m_width, true);
        addNorm(name + ".norm2");
    }
    return shapes;
}

[[nodiscard]] ToolResult<TextSizes> readSizes(const ModelFile& file) {
    if (file.number("md.text.format") != FORMAT) {
        return file.failure<TextSizes>("not a text model of format " + std::to_string(FORMAT));
    }
    const ggml_tensor* places = file.tensor("embeddings.position.weight");
    TextSizes sizes{
        .m_pieces = static_cast<std::int64_t>(file.texts("md.text.word_pieces").size()),
        .m_places = places == nullptr ? 0 : places->ne[1],
        .m_layers = file.number("md.text.layers").value_or(0),
        .m_width = file.number("md.text.width").value_or(0)};
    if (sizes.m_layers == 0 || sizes.m_layers > MOST_LAYERS || sizes.m_width == 0 || sizes.m_width % HEAD_WIDTH != 0 ||
        sizes.m_places < static_cast<std::int64_t>(MOST_PIECES)) {
        return file.failure<TextSizes>("its text encoder has sizes this program cannot run");
    }
    return ToolResult<TextSizes>::success(sizes);
}

}  // namespace

struct GgmlTextEncoder::State {
    std::unique_ptr<ModelFile> m_file;
    TextSizes m_sizes;
    WordPieces m_words;
    NetworkSettings m_settings;
};

GgmlTextEncoder::GgmlTextEncoder(std::unique_ptr<State> state) : m_state(std::move(state)) {
}

GgmlTextEncoder::~GgmlTextEncoder() = default;

ToolResult<std::unique_ptr<GgmlTextEncoder>>
GgmlTextEncoder::create(const std::filesystem::path& path, const std::string& hash, const NetworkSettings& settings) {
    using Result = ToolResult<std::unique_ptr<GgmlTextEncoder>>;
    ToolResult<std::unique_ptr<ModelFile>> file = ModelFile::create(path, hash);
    if (!file) {
        return Result::failure(file.error());
    }
    const ToolResult<TextSizes> sizes = readSizes(*file.value());
    if (!sizes) {
        return Result::failure(sizes.error());
    }
    ToolResult<WordPieces> words = WordPieces::create(file.value()->texts("md.text.word_pieces"));
    if (!words) {
        return file.value()->failure<std::unique_ptr<GgmlTextEncoder>>(words.error().m_message);
    }
    return Result::success(std::unique_ptr<GgmlTextEncoder>(new GgmlTextEncoder(
        std::make_unique<State>(State{std::move(file).value(), sizes.value(), std::move(words).value(), settings}))));
}

ToolResult<EncodedText> GgmlTextEncoder::encode(std::string_view prompt) {
    using Result = ToolResult<EncodedText>;
    ToolResult<SplitPrompt> split = m_state->m_words.split(prompt);
    if (!split) {
        return Result::failure(split.error());
    }
    const ToolResult<std::unique_ptr<Engine>> engine = Engine::create(m_state->m_settings);
    if (!engine) {
        return Result::failure(engine.error());
    }
    const TextSizes& sizes = m_state->m_sizes;
    const ToolResult<std::unique_ptr<Weights>> weights = engine.value()->load(*m_state->m_file, shapesOf(sizes));
    if (!weights) {
        return Result::failure(weights.error());
    }
    Computation computation(*weights.value());
    ggml_context* c = computation.context();
    const auto norm = [&](const std::string& name, ggml_tensor* values) {
        ggml_tensor* scaled =
            ggml_mul(c, computation.normalised(values, SMALLEST_SPREAD), computation.weight(name + ".weight"));
        return ggml_add(c, scaled, computation.weight(name + ".bias"));
    };
    std::vector<std::int32_t> places(split.value().m_pieces.size());
    std::iota(places.begin(), places.end(), 0);
    ggml_tensor* values = ggml_add(
        c,
        ggml_get_rows(c, computation.weight("embeddings.word.weight"), computation.input(split.value().m_pieces)),
        ggml_get_rows(c, computation.weight("embeddings.position.weight"), computation.input(std::move(places))));
    values = norm("embeddings.norm", values);
    for (std::uint32_t layer = 0; layer < sizes.m_layers; ++layer) {
        const std::string name = layerName(layer);
        values =
            norm(name + ".norm1", ggml_add(c, values, computation.attention(name + ".attn", values, values, nullptr)));
        ggml_tensor* inner = ggml_gelu_erf(c, computation.linear(name + ".ff.1", values));
        values = norm(name + ".norm2", ggml_add(c, values, computation.linear(name + ".ff.2", inner)));
    }
    ToolResult<std::vector<float>> vectors = engine.value()->run(computation, values);
    if (!vectors) {
        return Result::failure(vectors.error());
    }
    return Result::success(
        {.m_pieces = std::move(split.value().m_pieces),
         .m_vectors = std::move(vectors).value(),
         .m_width = static_cast<std::size_t>(sizes.m_width),
         .m_left = std::move(split.value().m_left)});
}

}  // namespace MakersDozen::Tools::MotionModel
