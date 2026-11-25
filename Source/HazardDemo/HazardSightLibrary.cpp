// HazardSightLibrary.cpp

#include "HazardSightLibrary.h"
#include "HazardEvidenceComponent.h"
#include "DemoSettingsSubsystem.h"
#include "CollisionQueryParams.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/World.h"

namespace
{
    UWorld* WorldFrom(const UObject* WorldContextObject)
    {
        return GEngine
            ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull)
            : nullptr;
    }

    UDemoSettingsSubsystem* DemoFrom(const UObject* WorldContextObject)
    {
        UWorld* World = WorldFrom(WorldContextObject);
        return World ? World->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
    }
}

FSightTestResult UHazardSightLibrary::TraceStation(const UObject* WorldContextObject, const UHazardEvidenceComponent* Station,
    FVector Eye, const AActor* IgnoredActor, bool bDrawDebug)
{
    FSightTestResult Result;

    UWorld* World = WorldFrom(WorldContextObject);
    if (!World || !Station)
    {
        return Result;
    }

    TArray<FVector> Points;
    Station->GetSamplePoints(Points);

    // Complex traces hit the real mesh triangles, which matters for thin features.
    FCollisionQueryParams Params(SCENE_QUERY_STAT(HazardSight), /*bTraceComplex=*/ true);
    if (IgnoredActor)
    {
        Params.AddIgnoredActor(IgnoredActor);
    }

    for (const FVector& Point : Points)
    {
        FHitResult Hit;
        const bool bHit = World->LineTraceSingleByChannel(Hit, Eye, Point, ECC_HazardSight, Params);
        const bool bClear = !bHit || Station->IsInsideBox(Hit.ImpactPoint);

        if (bClear)
        {
            ++Result.Clear;
        }

        if (bDrawDebug)
        {
            const FColor Colour = bClear ? FColor::Green : FColor::Red;
            const FVector LineEnd = bClear ? Point : FVector(Hit.ImpactPoint);
            DrawDebugLine(World, Eye, LineEnd, Colour, false, -1.f, 0, 0.5f);
            // Foreground, not depth-tested: a blocked point always sits behind its blocker,
            // so a depth-tested red point could never be seen from the eye.
            DrawDebugPoint(World, Point, 10.f, Colour, false, -1.f, SDPG_Foreground);
        }
    }

    Result.Total = Points.Num();
    Result.VisibleShare = Result.Total > 0 ? static_cast<float>(Result.Clear) / Result.Total : 0.f;
    Result.DistanceCm = static_cast<float>(FVector::Dist(Eye, Station->GetClosestPointOnBox(Eye)));
    return Result;
}

void UHazardSightLibrary::DebugTraceAllStations(const UObject* WorldContextObject, FVector Eye, const AActor* IgnoredActor)
{
    UWorld* World = WorldFrom(WorldContextObject);
    UDemoSettingsSubsystem* Demo = DemoFrom(WorldContextObject);
    if (!World || !Demo)
    {
        return;
    }

    for (UHazardEvidenceComponent* Station : Demo->GetStations())
    {
        const FSightTestResult R = TraceStation(WorldContextObject, Station, Eye, IgnoredActor, /*bDrawDebug=*/ true);

        // Foreground like the points, so a box behind an obstacle stays visible with them.
        const bool bHazardous = Station->Variant == EHazardVariant::Hazardous;
        DrawDebugBox(World, Station->GetComponentLocation(), Station->GetScaledBoxExtent(), Station->GetComponentQuat(),
            bHazardous ? FColor(255, 80, 80) : FColor(80, 220, 120), false, -1.f, SDPG_Foreground, 1.f);

        if (GEngine)
        {
            const FString Line = FString::Printf(TEXT("Station %s (%s): visible %d / %d = %.2f, distance %.1f m"),
                *Station->StationId.ToString(),
                *UEnum::GetDisplayValueAsText(Station->Variant).ToString(),
                R.Clear, R.Total, R.VisibleShare, R.DistanceCm / 100.f);

            // One line per station, replaced every frame rather than stacking up.
            GEngine->AddOnScreenDebugMessage(static_cast<uint64>(Station->GetUniqueID()), 0.1f, FColor::White, Line);
        }
    }
}

void UHazardSightLibrary::FlipAllVariants(const UObject* WorldContextObject)
{
    UDemoSettingsSubsystem* Demo = DemoFrom(WorldContextObject);
    if (!Demo)
    {
        return;
    }

    for (UHazardEvidenceComponent* Station : Demo->GetStations())
    {
        Station->SetVariant(Station->Variant == EHazardVariant::Hazardous
            ? EHazardVariant::Safe
            : EHazardVariant::Hazardous);
    }
}
