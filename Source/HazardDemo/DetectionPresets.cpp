// DetectionPresets.cpp

#include "DetectionPresets.h"
#include "UObject/UnrealType.h"

namespace
{
    FDetectionPreset MakeDefault()
    {
        FDetectionPreset P;
        P.Id = TEXT("Default");
        P.DisplayName = TEXT("Default");
        P.Purpose = TEXT("The demo defaults");
        return P; // FDetectionSettings() is the defaults
    }

    FDetectionPreset MakeLenient()
    {
        FDetectionPreset P;
        P.Id = TEXT("Lenient");
        P.DisplayName = TEXT("Lenient");
        P.Purpose = TEXT("Every limit relaxed: more looks count, more framings pass");
        FDetectionSettings& S = P.Settings;
        S.MaxDistanceCm = 1500.f;
        S.CentreConeDeg = 15.f;
        S.MinSizeDeg = 4.f;
        S.MinVisibleShare = 0.3f;
        S.MaxTurnRateDegPerSec = 60.f;
        S.EpisodeMinSec = 0.2f;
        S.AttendedMinSec = 0.5f;
        S.CaptureHoldSec = 0.3f;
        S.CooldownSec = 1.f;
        S.FlagBudget = 6;
        S.FramingMin = 0.2f;
        S.TargetFrameShare = 0.03f;
        return P;
    }

    FDetectionPreset MakeStrict()
    {
        FDetectionPreset P;
        P.Id = TEXT("Strict");
        P.DisplayName = TEXT("Strict");
        P.Purpose = TEXT("Every limit tightened: closer, steadier, longer looks and better framing");
        FDetectionSettings& S = P.Settings;
        S.MaxDistanceCm = 600.f;
        S.CentreConeDeg = 5.f;
        S.MinSizeDeg = 10.f;
        S.MinVisibleShare = 0.7f;
        S.MaxTurnRateDegPerSec = 20.f;
        S.EpisodeMinSec = 0.5f;
        S.AttendedMinSec = 2.f;
        S.CaptureHoldSec = 0.8f;
        S.CooldownSec = 3.f;
        S.FlagBudget = 3;
        S.FramingMin = 0.5f;
        S.TargetFrameShare = 0.08f;
        return P;
    }

    FDetectionPreset MakeNoEvidence()
    {
        FDetectionPreset P;
        P.Id = TEXT("NoEvidence");
        P.DisplayName = TEXT("No evidence");
        P.Purpose = TEXT("Ablation: defaults with the attended-time requirement off, so a snap shot counts as a verified hit");
        P.Settings.AttendedMinSec = 0.f;
        return P;
    }

    FDetectionPreset MakeNoSpamLimits()
    {
        FDetectionPreset P;
        P.Id = TEXT("NoSpamLimits");
        P.DisplayName = TEXT("No spam limits");
        P.Purpose = TEXT("Ablation: defaults with a short hold, no cooldown and a large budget, so rapid tagging is possible");
        P.Settings.CaptureHoldSec = 0.1f;
        P.Settings.CooldownSec = 0.f;
        P.Settings.FlagBudget = 10;
        return P;
    }
}

namespace DetectionPresets
{
    const TArray<FDetectionPreset>& All()
    {
        static const TArray<FDetectionPreset> Presets = {
            MakeLenient(), MakeDefault(), MakeStrict(), MakeNoEvidence(), MakeNoSpamLimits()
        };
        return Presets;
    }

    const FDetectionPreset* Find(FName Id)
    {
        for (const FDetectionPreset& Preset : All())
        {
            if (Preset.Id == Id)
            {
                return &Preset;
            }
        }
        return nullptr;
    }

    bool GetValue(const FDetectionSettings& Settings, FName Field, double& OutValue)
    {
        const FProperty* Property = FDetectionSettings::StaticStruct()->FindPropertyByName(Field);
        if (!Property)
        {
            return false;
        }
        const void* ValuePtr = Property->ContainerPtrToValuePtr<void>(&Settings);
        if (const FFloatProperty* FloatProperty = CastField<FFloatProperty>(Property))
        {
            OutValue = FloatProperty->GetPropertyValue(ValuePtr);
            return true;
        }
        if (const FIntProperty* IntProperty = CastField<FIntProperty>(Property))
        {
            OutValue = IntProperty->GetPropertyValue(ValuePtr);
            return true;
        }
        return false;
    }

    bool SameSettings(const FDetectionSettings& A, const FDetectionSettings& B)
    {
        for (TFieldIterator<FProperty> It(FDetectionSettings::StaticStruct()); It; ++It)
        {
            double ValueA = 0.0;
            double ValueB = 0.0;
            if (GetValue(A, It->GetFName(), ValueA) && GetValue(B, It->GetFName(), ValueB)
                && !FMath::IsNearlyEqual(ValueA, ValueB, 1e-4))
            {
                return false;
            }
        }
        return true;
    }

    const FDetectionPreset* FindMatching(const FDetectionSettings& Settings)
    {
        for (const FDetectionPreset& Preset : All())
        {
            if (SameSettings(Preset.Settings, Settings))
            {
                return &Preset;
            }
        }
        return nullptr;
    }

    int32 CountChangedFromDefaults(const FDetectionSettings& Settings)
    {
        const FDetectionSettings Defaults;
        int32 Changed = 0;
        for (TFieldIterator<FProperty> It(FDetectionSettings::StaticStruct()); It; ++It)
        {
            double Value = 0.0;
            double Default = 0.0;
            if (GetValue(Settings, It->GetFName(), Value) && GetValue(Defaults, It->GetFName(), Default)
                && !FMath::IsNearlyEqual(Value, Default, 1e-4))
            {
                ++Changed;
            }
        }
        return Changed;
    }

    FString Describe(const FDetectionSettings& Settings)
    {
        if (const FDetectionPreset* Preset = FindMatching(Settings))
        {
            // Same wording as the evaluator's settings label for the defaults.
            return Preset->Id == TEXT("Default") ? FString(TEXT("Demo defaults"))
                : FString::Printf(TEXT("Preset %s"), *Preset->DisplayName);
        }
        return FString::Printf(TEXT("Custom (%d changed)"), CountChangedFromDefaults(Settings));
    }
}
