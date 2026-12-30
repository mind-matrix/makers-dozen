#pragma once

#include "AircraftParts.h"

namespace MakersDozen::Vehicles {

/// Each of these builds an aircraft of one body style.
void addLightHelicopter(AircraftDraft& aircraft);
void addTransportHelicopter(AircraftDraft& aircraft);
void addAirliner(AircraftDraft& aircraft);
void addRegionalAirliner(AircraftDraft& aircraft);
void addFighter(AircraftDraft& aircraft);
void addTwinFighter(AircraftDraft& aircraft);
void addFloatplane(AircraftDraft& aircraft);
void addFlyingBoat(AircraftDraft& aircraft);

}  // namespace MakersDozen::Vehicles
