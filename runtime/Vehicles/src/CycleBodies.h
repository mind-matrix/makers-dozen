#pragma once

#include "CycleParts.h"
#include "CyclePlan.h"

namespace MakersDozen::Vehicles {

/// Each of these adds everything that a cycle of its style has but its wheels.
void addRacingBike(CycleDraft& cycle, const CyclePlan& plan);
void addDirtBike(CycleDraft& cycle, const CyclePlan& plan);
void addScooter(CycleDraft& cycle, const CyclePlan& plan);
void addQuadBike(CycleDraft& cycle, const CyclePlan& plan);
void addBicycle(CycleDraft& cycle, const CyclePlan& plan);

}  // namespace MakersDozen::Vehicles
