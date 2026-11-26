// DemoSettingsSubsystem.cpp

#include "DemoSettingsSubsystem.h"
#include "DetectionPresets.h"
#include "HazardEvidenceComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/UnrealType.h"

namespace
{
    /** Reads a float or int field of FDetectionSettings as a double; false for any other type. */
    bool ReadSetting(const FProperty* Property, const FDetectionSettings& From, double& OutValue)
    {
        const void* ValuePtr = Property->ContainerPtrToValuePtr<void>(&From);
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
}

void UDemoSettingsSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    AddLog(EDemoLogCategory::Session, TEXT("Session started"));
}

// ---------------------------------------------------------------------------
// Stations
// ---------------------------------------------------------------------------

void UDemoSettingsSubsystem::RegisterStation(UHazardEvidenceComponent* Station)
{
    if (Station && !Stations.Contains(Station))
    {
        Stations.Add(Station);
        AddLog(EDemoLogCategory::Session, FString::Printf(TEXT("Station %s is %s"),
            *Station->StationId.ToString(), *UEnum::GetDisplayValueAsText(Station->Variant).ToString()));
    }
}

void UDemoSettingsSubsystem::UnregisterStation(UHazardEvidenceComponent* Station)
{
    Stations.Remove(Station);
}

TArray<UHazardEvidenceComponent*> UDemoSettingsSubsystem::GetStations() const
{
    TArray<UHazardEvidenceComponent*> Out;
    Out.Reserve(Stations.Num());

    for (const TObjectPtr<UHazardEvidenceComponent>& Station : Stations)
    {
        if (IsValid(Station))
        {
            Out.Add(Station.Get());
        }
    }

    // Stable order for the panels: A before B.
    Out.Sort([](const UHazardEvidenceComponent& L, const UHazardEvidenceComponent& R)
    {
        return L.StationId.LexicalLess(R.StationId);
    });
    return Out;
}

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------

void UDemoSettingsSubsystem::LogSettingsDiff(const FDetectionSettings& Before, const FDetectionSettings& After)
{
    // One line per field that changed, e.g. "MinSizeDeg 8 -> 12".
    for (TFieldIterator<FProperty> It(FDetectionSettings::StaticStruct()); It; ++It)
    {
        double From = 0.0;
        double To = 0.0;
        if (ReadSetting(*It, Before, From) && ReadSetting(*It, After, To) && !FMath::IsNearlyEqual(From, To))
        {
            AddLog(EDemoLogCategory::Settings, FString::Printf(TEXT("%s %g -> %g"), *It->GetName(), From, To));
        }
    }
}

void UDemoSettingsSubsystem::ApplySettings(const FDetectionSettings& NewSettings)
{
    // During an edit session (a slider being dragged) the net change is logged once, in EndSettingsEdit.
    if (EditDepth == 0)
    {
        LogSettingsDiff(Settings, NewSettings);
    }

    Settings = NewSettings;
    OnSettingsChanged.Broadcast(Settings);
}

void UDemoSettingsSubsystem::BeginSettingsEdit()
{
    if (EditDepth++ == 0)
    {
        EditStart = Settings;
    }
}

void UDemoSettingsSubsystem::EndSettingsEdit()
{
    if (EditDepth > 0 && --EditDepth == 0)
    {
        LogSettingsDiff(EditStart, Settings);
    }
}

bool UDemoSettingsSubsystem::ApplyPreset(FName PresetId)
{
    const FDetectionPreset* Preset = DetectionPresets::Find(PresetId);
    if (!Preset)
    {
        return false;
    }

    AddLog(EDemoLogCategory::Settings, FString::Printf(TEXT("Preset %s: %s"), *Preset->DisplayName, *Preset->Purpose));
    ApplySettings(Preset->Settings);
    return true;
}

bool UDemoSettingsSubsystem::GetSettingByName(FName Name, float& OutValue) const
{
    double Value = 0.0;
    if (DetectionPresets::GetValue(Settings, Name, Value))
    {
        OutValue = static_cast<float>(Value);
        return true;
    }
    return false;
}

FString UDemoSettingsSubsystem::DescribeSettingsShort() const
{
    return DetectionPresets::Describe(Settings);
}

void UDemoSettingsSubsystem::SetSettings(const FDetectionSettings& NewSettings)
{
    ApplySettings(NewSettings);
}

void UDemoSettingsSubsystem::ResetSettings()
{
    ApplySettings(FDetectionSettings());
}

bool UDemoSettingsSubsystem::SetSettingByName(FName Name, float Value)
{
    FProperty* Property = FDetectionSettings::StaticStruct()->FindPropertyByName(Name);
    if (!Property)
    {
        return false;
    }

    FDetectionSettings NewSettings = Settings;
    void* ValuePtr = Property->ContainerPtrToValuePtr<void>(&NewSettings);

    if (FFloatProperty* FloatProperty = CastField<FFloatProperty>(Property))
    {
        FloatProperty->SetPropertyValue(ValuePtr, Value);
    }
    else if (FIntProperty* IntProperty = CastField<FIntProperty>(Property))
    {
        IntProperty->SetPropertyValue(ValuePtr, FMath::RoundToInt(Value));
    }
    else
    {
        return false;
    }

    ApplySettings(NewSettings);
    return true;
}

FString UDemoSettingsSubsystem::DescribeSettings() const
{
    FString Out;
    for (TFieldIterator<FProperty> It(FDetectionSettings::StaticStruct()); It; ++It)
    {
        double Value = 0.0;
        if (ReadSetting(*It, Settings, Value))
        {
            Out += FString::Printf(TEXT("%s = %g\n"), *It->GetName(), Value);
        }
    }
    return Out;
}

float UDemoSettingsSubsystem::GetRangeLimitFor(const UHazardEvidenceComponent* Station) const
{
    if (Station && Station->MaxDistanceOverride > 0.f)
    {
        return Station->MaxDistanceOverride;
    }
    return Settings.MaxDistanceCm;
}

void UDemoSettingsSubsystem::SetShowVisuals(bool bShow)
{
    if (bShow != bShowVisuals)
    {
        bShowVisuals = bShow;
        AddLog(EDemoLogCategory::Session, bShow ? TEXT("Visuals shown") : TEXT("Visuals hidden"));
    }
}

// ---------------------------------------------------------------------------
// Event log
// ---------------------------------------------------------------------------

void UDemoSettingsSubsystem::AddLog(EDemoLogCategory Category, const FString& Message)
{
    FDemoLogEntry Entry;
    Entry.Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
    Entry.Category = Category;
    Entry.Message = Message;

    Log.Add(Entry);
    if (Log.Num() > MaxLogEntries)
    {
        Log.RemoveAt(0, Log.Num() - MaxLogEntries);
    }

    UE_LOG(LogTemp, Log, TEXT("[HazardDemo] %s %-8s %s"), *FormatClock(Entry.Time), *CategoryName(Category), *Message);
    OnLogAdded.Broadcast(Entry);
}

void UDemoSettingsSubsystem::ClearLog()
{
    Log.Reset();
}

void UDemoSettingsSubsystem::SetLogCategoryShown(EDemoLogCategory Category, bool bShown)
{
    const uint32 Bit = 1u << static_cast<uint32>(Category);
    LogShownMask = bShown ? (LogShownMask | Bit) : (LogShownMask & ~Bit);
}

bool UDemoSettingsSubsystem::IsLogCategoryShown(EDemoLogCategory Category) const
{
    return (LogShownMask & (1u << static_cast<uint32>(Category))) != 0;
}

FString UDemoSettingsSubsystem::SaveLogCsv() const
{
    FString Csv = TEXT("time_s,clock,category,message\n");
    for (const FDemoLogEntry& Entry : Log)
    {
        const FString Quoted = Entry.Message.Replace(TEXT("\""), TEXT("\"\""));
        Csv += FString::Printf(TEXT("%.3f,%s,%s,\"%s\"\n"),
            Entry.Time, *FormatClock(Entry.Time), *CategoryName(Entry.Category), *Quoted);
    }

    const FString Directory = FPaths::ProjectSavedDir() / TEXT("HazardDemo");
    IFileManager::Get().MakeDirectory(*Directory, /*Tree=*/ true);

    const FString Path = Directory / FString::Printf(TEXT("Log_%s.csv"), *FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")));
    if (!FFileHelper::SaveStringToFile(Csv, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    {
        return FString();
    }
    return FPaths::ConvertRelativePathToFull(Path);
}

FString UDemoSettingsSubsystem::CategoryName(EDemoLogCategory Category)
{
    switch (Category)
    {
    case EDemoLogCategory::Session:  return TEXT("SESSION");
    case EDemoLogCategory::Settings: return TEXT("SETTINGS");
    case EDemoLogCategory::Check:    return TEXT("CHECK");
    case EDemoLogCategory::Obs:      return TEXT("OBS");
    case EDemoLogCategory::Tablet:   return TEXT("TABLET");
    case EDemoLogCategory::Flag:     return TEXT("FLAG");
    case EDemoLogCategory::Eval:     return TEXT("EVAL");
    case EDemoLogCategory::Pattern:  return TEXT("PATTERN");
    default:                         return TEXT("?");
    }
}

FString UDemoSettingsSubsystem::FormatClock(float Seconds)
{
    const float Clamped = FMath::Max(0.f, Seconds);
    const int32 Minutes = FMath::FloorToInt(Clamped / 60.f);
    const float Rest = Clamped - Minutes * 60.f;
    return FString::Printf(TEXT("%02d:%04.1f"), Minutes, Rest);
}

// ---------------------------------------------------------------------------
// Console commands: hd.Set, hd.Get, hd.Reset, hd.Preset, hd.Visuals, hd.Log, hd.SaveLog
// (hd.Verify lives in ObservationComponent.cpp; the step 6 and 7 commands in their own components.)
// Typed into the in-game console (backtick key) during Play In Editor.
// ---------------------------------------------------------------------------

namespace
{
    void Report(const FString& Message)
    {
        UE_LOG(LogTemp, Display, TEXT("%s"), *Message);
        if (GEngine)
        {
            GEngine->AddOnScreenDebugMessage(-1, 6.f, FColor::Cyan, Message);
        }
    }

    UDemoSettingsSubsystem* DemoIn(UWorld* World)
    {
        return World ? World->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
    }

    FAutoConsoleCommandWithWorldAndArgs GHazardSetCommand(
        TEXT("hd.Set"),
        TEXT("Set a detection setting: hd.Set <Name> <Value>, for example hd.Set MaxDistanceCm 400"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            UDemoSettingsSubsystem* Demo = DemoIn(World);
            if (!Demo || Args.Num() < 2)
            {
                Report(TEXT("Usage: hd.Set <Name> <Value>. Type hd.Get to list the names."));
                return;
            }

            const float Value = FCString::Atof(*Args[1]);
            if (Demo->SetSettingByName(FName(*Args[0]), Value))
            {
                Report(FString::Printf(TEXT("%s set to %g"), *Args[0], Value));
            }
            else
            {
                Report(FString::Printf(TEXT("Unknown setting '%s'. Type hd.Get to list the names."), *Args[0]));
            }
        }));

    FAutoConsoleCommandWithWorldAndArgs GHazardGetCommand(
        TEXT("hd.Get"),
        TEXT("List every detection setting and its current value"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (UDemoSettingsSubsystem* Demo = DemoIn(World))
            {
                Report(Demo->DescribeSettings());
            }
        }));

    FAutoConsoleCommandWithWorldAndArgs GHazardResetCommand(
        TEXT("hd.Reset"),
        TEXT("Put every detection setting back to its default"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (UDemoSettingsSubsystem* Demo = DemoIn(World))
            {
                Demo->ResetSettings();
                Report(TEXT("Detection settings reset to defaults"));
            }
        }));

    FAutoConsoleCommandWithWorldAndArgs GHazardPresetCommand(
        TEXT("hd.Preset"),
        TEXT("Apply a settings preset: hd.Preset <Name>, e.g. hd.Preset Strict. hd.Preset on its own lists them."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            UDemoSettingsSubsystem* Demo = DemoIn(World);
            if (!Demo)
            {
                return;
            }

            if (Args.Num() < 1)
            {
                FString List;
                for (const FDetectionPreset& Preset : DetectionPresets::All())
                {
                    List += FString::Printf(TEXT("%s (%s)  "), *Preset.Id.ToString(), *Preset.Purpose);
                }
                Report(FString::Printf(TEXT("Now: %s. Presets: %s"), *Demo->DescribeSettingsShort(), *List));
                return;
            }

            if (Demo->ApplyPreset(FName(*Args[0])))
            {
                Report(FString::Printf(TEXT("Preset %s applied"), *Args[0]));
            }
            else
            {
                Report(FString::Printf(TEXT("Unknown preset '%s'. Type hd.Preset to list them."), *Args[0]));
            }
        }));

    FAutoConsoleCommandWithWorldAndArgs GHazardVisualsCommand(
        TEXT("hd.Visuals"),
        TEXT("Show or hide the demo visuals: hd.Visuals 1, hd.Visuals 0, or hd.Visuals on its own to toggle"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (UDemoSettingsSubsystem* Demo = DemoIn(World))
            {
                const bool bShow = Args.Num() > 0 ? (FCString::Atoi(*Args[0]) != 0) : !Demo->GetShowVisuals();
                Demo->SetShowVisuals(bShow);
                Report(FString::Printf(TEXT("Demo visuals %s"), bShow ? TEXT("shown") : TEXT("hidden")));
            }
        }));

    FAutoConsoleCommandWithWorldAndArgs GHazardLogCommand(
        TEXT("hd.Log"),
        TEXT("Show or hide a category in the on-screen log: hd.Log <Category> 0|1, e.g. hd.Log CHECK 0. hd.Log on its own lists them."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            UDemoSettingsSubsystem* Demo = DemoIn(World);
            if (!Demo)
            {
                return;
            }

            const UEnum* Enum = StaticEnum<EDemoLogCategory>();
            if (Args.Num() < 2)
            {
                FString List;
                for (int32 Index = 0; Index < Enum->NumEnums() - 1; ++Index) // last entry is the hidden _MAX
                {
                    const EDemoLogCategory Category = static_cast<EDemoLogCategory>(Enum->GetValueByIndex(Index));
                    List += FString::Printf(TEXT("%s=%d  "), *UDemoSettingsSubsystem::CategoryName(Category), Demo->IsLogCategoryShown(Category) ? 1 : 0);
                }
                Report(FString::Printf(TEXT("Usage: hd.Log <Category> 0|1.  %s"), *List));
                return;
            }

            for (int32 Index = 0; Index < Enum->NumEnums() - 1; ++Index)
            {
                const EDemoLogCategory Category = static_cast<EDemoLogCategory>(Enum->GetValueByIndex(Index));
                if (UDemoSettingsSubsystem::CategoryName(Category).Equals(Args[0], ESearchCase::IgnoreCase))
                {
                    const bool bShown = FCString::Atoi(*Args[1]) != 0;
                    Demo->SetLogCategoryShown(Category, bShown);
                    Report(FString::Printf(TEXT("Log category %s %s"), *UDemoSettingsSubsystem::CategoryName(Category), bShown ? TEXT("shown") : TEXT("hidden")));
                    return;
                }
            }
            Report(FString::Printf(TEXT("Unknown log category '%s'"), *Args[0]));
        }));

    FAutoConsoleCommandWithWorldAndArgs GHazardSaveLogCommand(
        TEXT("hd.SaveLog"),
        TEXT("Write the whole event log to Saved/HazardDemo/Log_<date>_<time>.csv"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (UDemoSettingsSubsystem* Demo = DemoIn(World))
            {
                const FString Path = Demo->SaveLogCsv();
                Report(Path.IsEmpty() ? FString(TEXT("Could not save the log")) : FString::Printf(TEXT("Log saved to %s"), *Path));
            }
        }));
}
