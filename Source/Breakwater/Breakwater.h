#pragma once

#include "CoreMinimal.h"

BREAKWATER_API DECLARE_LOG_CATEGORY_EXTERN(LogBreakwater, Log, All);

/** Bullets use their own trace channel so they hit bodies limb by limb instead of the movement capsule. */
#define ECC_BWBullet ECC_GameTraceChannel1
