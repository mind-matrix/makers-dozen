#include "PhysicsCommands.h"

namespace MakersDozen::Tools::Cli {

CommandOutcome runPhysicsCheck(const Command&) {
    return CommandOutcome{
        .m_errors =
            {"md motion check-physics needs an md built with MD_BUILD_RUNTIME on; this one was built for an app"},
        .m_exitCode = 1};
}

}  // namespace MakersDozen::Tools::Cli
