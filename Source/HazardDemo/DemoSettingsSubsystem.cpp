// Hazard Detection Demo: per-world hub for stations, settings and the event log.

#include "DemoSettingsSubsystem.h"
#include "HazardDemo.h"
#include "HazardEvidenceComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"

UDemoSettingsSubsystem* UDemoSettingsSubsystem::Get(const UObject* WorldContextObject)
{
	if (!WorldContextObject || !GEngine)
	{
		return nullptr;
	}

	const UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
	return World ? World->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
}

bool UDemoSettingsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	// Only worlds that actually play: the packaged game and Play In Editor.
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDemoSettingsSubsystem::RegisterStation(UHazardEvidenceComponent* Station)
{
	if (!Station || Stations.Contains(Station))
	{
		return;
	}

	for (const UHazardEvidenceComponent* Existing : Stations)
	{
		if (Existing && Existing->StationId == Station->StationId)
		{
			UE_LOG(LogHazardDemo, Warning, TEXT("Two stations share the ID '%s' (%s and %s). Give each station its own Station Id."),
				*Station->StationId.ToString(), *GetNameSafe(Existing->GetOwner()), *GetNameSafe(Station->GetOwner()));
		}
	}

	Stations.Add(Station);
	// TArray::Sort hands the predicate dereferenced elements for arrays of object pointers.
	Stations.Sort([](const UHazardEvidenceComponent& A, const UHazardEvidenceComponent& B)
	{
		return A.StationId.LexicalLess(B.StationId);
	});

	UE_LOG(LogHazardDemo, Log, TEXT("Station %s registered (%s, %s)"),
		*Station->StationId.ToString(), *GetNameSafe(Station->GetOwner()), Station->IsHazardous() ? TEXT("hazardous") : TEXT("safe"));

	OnStationsChanged.Broadcast();
}

void UDemoSettingsSubsystem::UnregisterStation(UHazardEvidenceComponent* Station)
{
	if (Stations.Remove(Station) > 0)
	{
		OnStationsChanged.Broadcast();
	}
}

TArray<UHazardEvidenceComponent*> UDemoSettingsSubsystem::GetStations() const
{
	TArray<UHazardEvidenceComponent*> Result;
	Result.Reserve(Stations.Num());
	for (UHazardEvidenceComponent* Station : Stations)
	{
		if (IsValid(Station))
		{
			Result.Add(Station);
		}
	}
	return Result;
}

UHazardEvidenceComponent* UDemoSettingsSubsystem::FindStation(FName StationId) const
{
	for (UHazardEvidenceComponent* Station : Stations)
	{
		if (IsValid(Station) && Station->StationId == StationId)
		{
			return Station;
		}
	}
	return nullptr;
}
