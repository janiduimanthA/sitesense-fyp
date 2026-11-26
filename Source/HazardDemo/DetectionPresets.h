// DetectionPresets.h
// Step 7: named sets of detection settings for the settings panel and hd.Preset.
//   Lenient, Default, Strict: three operating points on the same rules.
//   NoEvidence, NoSpamLimits: ablations. Each starts from the defaults and switches off one safeguard,
//   so the demo (and the paper) can show what that safeguard prevents.
// Also small helpers to compare and describe settings. Plain C++, no world access.

#pragma once

#include "CoreMinimal.h"
#include "HazardDemoTypes.h"

struct HAZARDDEMO_API FDetectionPreset
{
    /** Used by hd.Preset and the log, e.g. "Strict". FName comparison ignores case. */
    FName Id;

    /** Button label, e.g. "No evidence". */
    FString DisplayName;

    /** One line on what the preset is for, shown as the button's tooltip and in the log. */
    FString Purpose;

    FDetectionSettings Settings;
};

namespace DetectionPresets
{
    /** Every preset, in button order. */
    HAZARDDEMO_API const TArray<FDetectionPreset>& All();

    /** The preset with this Id, or null. */
    HAZARDDEMO_API const FDetectionPreset* Find(FName Id);

    /** The first preset whose every value equals Settings, or null. */
    HAZARDDEMO_API const FDetectionPreset* FindMatching(const FDetectionSettings& Settings);

    /** True when every float and int field is equal (to 1e-4). */
    HAZARDDEMO_API bool SameSettings(const FDetectionSettings& A, const FDetectionSettings& B);

    /** How many fields differ from the defaults. */
    HAZARDDEMO_API int32 CountChangedFromDefaults(const FDetectionSettings& Settings);

    /** "Demo defaults", "Preset Strict", or "Custom (3 changed)". */
    HAZARDDEMO_API FString Describe(const FDetectionSettings& Settings);

    /** Reads one float or int field by name. False if the name is unknown. */
    HAZARDDEMO_API bool GetValue(const FDetectionSettings& Settings, FName Field, double& OutValue);
}
