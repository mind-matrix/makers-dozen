#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"
#include "MakersDozen/Tools/Motion/MotionSource.h"
#include "MakersDozen/Tools/Motion/TakePreparation.h"

namespace MakersDozen::Tools::Motion {

/// The version of the dataset manifest and captions formats.
inline constexpr std::uint32_t DATASET_FORMAT_VERSION = 2;

/// The fewest captions a segment needs, about HumanML3D's ratio of captions to motions.
inline constexpr std::size_t MINIMUM_CAPTIONS = 3;

/// The set a segment belongs to.
enum class DatasetSplit : std::uint8_t {
    TRAINING,
    VALIDATION,
    TEST,
};

/// The name of `split` as the manifest writes it: `training`, `validation` or `test`.
[[nodiscard]] std::string_view datasetSplitName(DatasetSplit split) noexcept;

/// The set every segment of the take `take` of `source` belongs to: 80 % training, 15 % validation and 5 % test,
/// chosen by a hash of the two names so that a take's segments and their mirror images always land in the same set
/// and a take keeps its set when others are added. For a source that keeps its performers apart, `take` is the
/// performer's name, so that all takes of one share a set.
[[nodiscard]] DatasetSplit splitForTake(std::string_view source, std::string_view take) noexcept;

/// Who wrote a caption.
enum class CaptionAuthor : std::uint8_t {
    /// A person, who wrote it from watching the motion.
    PERSON,
    /// A language model: a draft, or another wording of a caption.
    MODEL,
    /// A template that joins phrases a person wrote, one for the style and one for the movement of a take.
    TEMPLATE,
};

/// One description of a segment's motion.
struct Caption {
    std::string m_text;
    CaptionAuthor m_author = CaptionAuthor::PERSON;
    /// Who wrote it: a person's name or handle, or the model's name and version.
    std::string m_by;
    /// Whether a person has approved it: read it and kept it, or, for a template's, approved its phrases. A person's
    /// own caption counts as approved.
    bool m_reviewed = true;
    /// The text of the caption this one says in other words. It must be approved; this one need not be.
    std::optional<std::string> m_rewrites;
};

/// The captions of one segment.
struct SegmentCaptions {
    std::string m_segment;
    std::vector<Caption> m_captions;
};

/// `caption` for the mirror image of its motion: each whole word `left` and `right` swaps with the other, in any of the
/// casings `left`, `Left` and `LEFT`, and so do `clockwise` and `counterclockwise` (or `anticlockwise`).
[[nodiscard]] std::string mirrorCaption(std::string_view caption);

/// What is wrong with `captions`, each a sentence: fewer than `MINIMUM_CAPTIONS`, none that a person has approved, an
/// empty caption, a model's or a template's own caption no person has approved, or a rewrite of a caption that is not
/// there or not approved. Empty when they are fit to train on.
[[nodiscard]] std::vector<std::string> captionProblems(const SegmentCaptions& captions);

/// The JSON text of a captions file:
/// `{"formatVersion", "segments": {name: [{"text", "author", "by", "reviewed", "rewrites"}]}}`.
[[nodiscard]] std::string writeCaptionsJson(const std::vector<SegmentCaptions>& captions);

/// Parses a captions file. Fails with `INVALID_DATA` naming what is wrong.
[[nodiscard]] Common::ToolResult<std::vector<SegmentCaptions>> parseCaptionsJson(std::string_view text);

/// A segment of the dataset.
struct ManifestEntry {
    std::string m_segment;
    /// The clip file and the feature file, relative to the manifest.
    std::string m_clipFile;
    std::string m_featureFile;
    ClipProvenance m_provenance;
    DatasetSplit m_split = DatasetSplit::TRAINING;
    /// The segment this one is the mirror image of; its captions are that segment's, mirrored.
    std::optional<std::string> m_mirrorOf;
    std::uint32_t m_frames = 0;
    std::vector<Caption> m_captions;
    /// Who performed it, for a source that keeps its performers apart.
    std::optional<std::string> m_performer;
    /// The style it is performed in, for a source of styles.
    std::optional<std::string> m_style;
};

/// A source of the dataset and what its terms allow.
struct ManifestSource {
    std::string m_id;
    std::string m_licence;
    std::string m_attribution;
    SourceTerms m_terms = SourceTerms::PENDING;
};

/// The account of one take: how long it is and what of it the dataset does not hold.
struct ManifestTake {
    std::string m_source;
    std::string m_take;
    /// What is done in it, as its source file says.
    std::string m_action;
    double m_readSeconds = 0.0;
    std::vector<LostTime> m_lost;
};

/// The record of a dataset: every segment with its source, licence, set and captions, so that a model trained on it
/// can list what it learned from.
struct DatasetManifest {
    double m_frameSeconds = DATASET_FRAME_SECONDS;
    /// The values a frame of features holds.
    std::uint32_t m_featureWidth = 0;
    /// The skeleton's bone names, in feature order.
    std::vector<std::string> m_bones;
    std::vector<ManifestSource> m_sources;
    std::vector<ManifestTake> m_takes;
    std::vector<ManifestEntry> m_entries;
};

/// The JSON text of `manifest`.
[[nodiscard]] std::string writeManifestJson(const DatasetManifest& manifest);

/// Parses a manifest. Fails with `INVALID_DATA` naming what is wrong; one of an earlier version has to be prepared
/// again.
[[nodiscard]] Common::ToolResult<DatasetManifest> parseManifestJson(std::string_view text);

/// Puts each segment's captions from `captions` into `manifest`, and each mirror image's from the segment it mirrors,
/// with `left` and `right` swapped. Returns the segments still without captions, counting a segment the captions file
/// lists with none, as `md motion prepare` lists new segments for a person to caption.
[[nodiscard]] std::vector<std::string> attachCaptions(
    DatasetManifest& manifest,
    const std::vector<SegmentCaptions>& captions);

/// What makes `manifest` unfit to train on, each a sentence: a segment without a licence or whose source is not listed,
/// with caption problems, in another set than the rest of its take or performer, or whose mirror image is missing, and
/// a source for demonstrations only.
[[nodiscard]] std::vector<std::string> manifestProblems(const DatasetManifest& manifest);

/// The account of `manifest`'s hours, a line each: what was read and what was kept of every source, what was lost for
/// each reason, and what was kept of each action.
[[nodiscard]] std::vector<std::string> hoursAudit(const DatasetManifest& manifest);

}  // namespace MakersDozen::Tools::Motion
