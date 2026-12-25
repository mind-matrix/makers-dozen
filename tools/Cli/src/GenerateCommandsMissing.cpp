#include "GenerateCommands.h"

namespace MakersDozen::Tools::Cli {
namespace {

[[nodiscard]] CommandOutcome refuse() {
    CommandOutcome outcome;
    outcome.m_errors.push_back("this md was built without the motion model; build it with MD_BUILD_MOTION_MODEL on");
    outcome.m_exitCode = 1;
    return outcome;
}

}  // namespace

CommandOutcome runGenerate(const Command&) {
    return refuse();
}

CommandOutcome runFetchModel(const Command&) {
    return refuse();
}

}  // namespace MakersDozen::Tools::Cli
