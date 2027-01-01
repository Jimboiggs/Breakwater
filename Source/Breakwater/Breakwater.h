#pragma once

#include "CoreMinimal.h"
#include "ProfilingDebugging/CsvProfiler.h"

BREAKWATER_API DECLARE_LOG_CATEGORY_EXTERN(LogBreakwater, Log, All);

/** Bullets use their own trace channel so they hit bodies limb by limb instead of the movement capsule. */
#define ECC_BWBullet ECC_GameTraceChannel1

/** Times the rest of the block it is in, for SlowFrames.csv. See BWSpeedTest. It comes to nothing in the finished game. */
CSV_DECLARE_CATEGORY_MODULE_EXTERN(BREAKWATER_API, BW);
#define BW_TIME(Name) CSV_SCOPED_TIMING_STAT(BW, Name)
