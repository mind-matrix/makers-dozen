#include "MakersDozen/Tools/Common/ToolError.h"

namespace MakersDozen::Tools::Common {

std::string_view toolErrorCodeName(ToolErrorCode code) noexcept {
    switch (code) {
        case ToolErrorCode::INVALID_ARGUMENT:
            return "invalidArgument";
        case ToolErrorCode::IO_FAILED:
            return "ioFailed";
        case ToolErrorCode::INVALID_DATA:
            return "invalidData";
        case ToolErrorCode::UNSUPPORTED:
            return "unsupported";
    }
    return "unknown";
}

}  // namespace MakersDozen::Tools::Common
