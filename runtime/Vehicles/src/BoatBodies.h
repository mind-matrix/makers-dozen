#pragma once

#include "BoatParts.h"

namespace MakersDozen::Vehicles {

/// Each of these adds everything that a boat of its style has.
void addRowingBoat(BoatDraft& boat);
void addKayak(BoatDraft& boat);
void addJetSki(BoatDraft& boat);
void addInflatableBoat(BoatDraft& boat);
void addMotorBoat(BoatDraft& boat);
void addSailingDinghy(BoatDraft& boat);
void addCatamaran(BoatDraft& boat);
void addSailingYacht(BoatDraft& boat);

}  // namespace MakersDozen::Vehicles
