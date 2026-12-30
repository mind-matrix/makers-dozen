#pragma once

#include <cstdint>

#include "BoatParts.h"

namespace MakersDozen::Vehicles {

/// How the mast of a boat is made.
struct MastDress {
    Dress m_mast = metal(Metal::ALUMINIUM);
    /// Whether arms spread the shrouds.
    bool m_hasSpreaders = false;
    /// How many battens stiffen the sail behind the mast, and whether they reach over its whole width.
    std::uint32_t m_battens = 4;
    bool m_hasLongBattens = false;
};

/// Puts up the mast with its stays, the boom, and the sails, which belly to the left as in a wind from the right.
void addSails(BoatDraft& boat, const MastDress& dress);

/// Hangs a rudder with a tiller on the stern, or one on each of two hulls with a bar between their tillers: its blade
/// reaches down to the height `foot`, and its tiller `reach` ahead.
void addRudder(BoatDraft& boat, float foot, float chord, float reach, Dress blade);

}  // namespace MakersDozen::Vehicles
