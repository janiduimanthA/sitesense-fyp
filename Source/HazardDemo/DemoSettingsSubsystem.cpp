// DemoSettingsSubsystem.cpp

#include "DemoSettingsSubsystem.h"
#include "HazardEvidenceComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UnrealType.h"

// ---------------------------------------------------------------------------
// Stations
// ---------------------------------------------------------------------------

void UDemoSettingsSubsystem::RegisterStation(UHazardEvidenceComponent* Station)
{
    if (Station)
    {
        Stations.AddUnique(Station);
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

    // Stable order for the readout: A before B.
    Out.Sort([](const UHazardEvidenceComponent& L, const UHazardEvidenceComponent& R)
    {
        return L.StationId.LexicalLess(R.StationId);
    });
    return Out;
}

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------

void UDemoSettingsSubsystem::SetSettings(const FDetectionSettings& NewSettings)
{
    Settings = NewSettings;
    OnSettingsChanged.Broadcast(Settings);
}

void UDemoSettingsSubsystem::ResetSettings()
{
    SetSettings(FDetectionSettings());
}

bool UDemoSettingsSubsystem::SetSettingByName(FName Name, float Value)
{
    FProperty* Property = FDetectionSettings::StaticStruct()->FindPropertyByName(Name);
    if (!Property)
    {
        return false;
    }

    void* ValuePtr = Property->ContainerPtrToValuePtr<void>(&Settings);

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

    OnSettingsChanged.Broadcast(Settings);
    return true;
}

FString UDemoSettingsSubsystem::DescribeSettings() const
{
    FString Out;
    for (TFieldIterator<FProperty> It(FDetectionSettings::StaticStruct()); It; ++It)
    {
        const FProperty* Property = *It;
        const void* ValuePtr = Property->ContainerPtrToValuePtr<void>(&Settings);

        if (const FFloatProperty* FloatProperty = CastField<FFloatProperty>(Property))
        {
            Out += FString::Printf(TEXT("%s = %g\n"), *Property->GetName(), FloatProperty->GetPropertyValue(ValuePtr));
        }
        else if (const FIntProperty* IntProperty = CastField<FIntProperty>(Property))
        {
            Out += FString::Printf(TEXT("%s = %d\n"), *Property->GetName(), IntProperty->GetPropertyValue(ValuePtr));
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

// ---------------------------------------------------------------------------
// Console commands: hd.Set, hd.Get, hd.Reset, hd.Visuals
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
}
