// HazardSightChannel.h
// The trace channel used for every visibility check, kept in its own file so that
// replacing other files in later steps never resets it.
//
// Must match the slot Unreal assigned to "HazardSight": open Config/DefaultEngine.ini,
// find Name="HazardSight" under [/Script/Engine.CollisionProfile], and copy its Channel value here.
// In this project slot 1 is taken by the template's Projectile channel, so HazardSight is slot 2.

#pragma once

#include "Engine/EngineTypes.h"

#define ECC_HazardSight ECC_GameTraceChannel2
