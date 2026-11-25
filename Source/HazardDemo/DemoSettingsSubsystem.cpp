// DemoSettingsSubsystem.cpp

#include "DemoSettingsSubsystem.h"
#include "HazardEvidenceComponent.h"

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
    return Out;
}
