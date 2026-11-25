// StationVisualsComponent.cpp

#include "StationVisualsComponent.h"
#include "DemoSettingsSubsystem.h"
#include "HazardEvidenceComponent.h"
#include "ObservationComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

UStationVisualsComponent::UStationVisualsComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;

    // Engine basic shapes: always present, so these never fail.
    static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneFinder(TEXT("/Engine/BasicShapes/Plane.Plane"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (PlaneFinder.Succeeded())
    {
        RingMesh = PlaneFinder.Object;
    }
    if (SphereFinder.Succeeded())
    {
        PointMesh = SphereFinder.Object;
    }
}

void UStationVisualsComponent::BeginPlay()
{
    Super::BeginPlay();

    if (AActor* Owner = GetOwner())
    {
        Evidence = Owner->FindComponentByClass<UHazardEvidenceComponent>();
    }

    if (!Evidence.IsValid())
    {
        UE_LOG(LogTemp, Warning, TEXT("StationVisualsComponent on %s found no Hazard Evidence component."), *GetNameSafe(GetOwner()));
        return;
    }
    if (!RingMaterial || !MarkerMaterial)
    {
        UE_LOG(LogTemp, Warning, TEXT("StationVisualsComponent on %s: set Ring Material and Marker Material in the Details panel."),
            *GetNameSafe(GetOwner()));
    }

    CreateParts();
}

UStaticMeshComponent* UStationVisualsComponent::MakeRing(const TCHAR* Name, TObjectPtr<UMaterialInstanceDynamic>& OutMid)
{
    UStaticMeshComponent* Ring = NewObject<UStaticMeshComponent>(GetOwner(), Name);
    Ring->SetStaticMesh(RingMesh);

    // A display-only mesh: it must never block the player, traces or navigation,
    // and it stays out of the tablet's photos (step 5).
    Ring->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Ring->SetCastShadow(false);
    Ring->SetCanEverAffectNavigation(false);
    Ring->SetHiddenInSceneCapture(true);

    // Placed in world space every frame: flat on the floor whatever the station's rotation.
    Ring->SetUsingAbsoluteLocation(true);
    Ring->SetUsingAbsoluteRotation(true);
    Ring->SetUsingAbsoluteScale(true);

    Ring->SetupAttachment(this);
    Ring->RegisterComponent();

    if (RingMaterial)
    {
        OutMid = UMaterialInstanceDynamic::Create(RingMaterial, this);
        Ring->SetMaterial(0, OutMid);
    }

    Ring->SetVisibility(false);
    return Ring;
}

void UStationVisualsComponent::CreateParts()
{
    RangeRing = MakeRing(TEXT("DemoRangeRing"), RangeMid);
    SizeRing = MakeRing(TEXT("DemoSizeRing"), SizeMid);

    SamplePoints = NewObject<UInstancedStaticMeshComponent>(GetOwner(), TEXT("DemoSamplePoints"));
    SamplePoints->SetStaticMesh(PointMesh);
    if (MarkerMaterial)
    {
        SamplePoints->SetMaterial(0, MarkerMaterial);
    }
    SamplePoints->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SamplePoints->SetCastShadow(false);
    SamplePoints->SetCanEverAffectNavigation(false);
    SamplePoints->SetHiddenInSceneCapture(true);

    // Instances are given in world space, so keep the component itself at the world origin.
    SamplePoints->SetUsingAbsoluteLocation(true);
    SamplePoints->SetUsingAbsoluteRotation(true);
    SamplePoints->SetUsingAbsoluteScale(true);
    SamplePoints->SetupAttachment(this);
    SamplePoints->RegisterComponent();
    SamplePoints->SetWorldTransform(FTransform::Identity);
    SamplePoints->SetNumCustomDataFloats(3); // R, G, B
}

UObservationComponent* UStationVisualsComponent::ResolveObservation()
{
    if (UObservationComponent* Found = Observation.Get())
    {
        return Found;
    }
    if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
    {
        Observation = Pawn->FindComponentByClass<UObservationComponent>();
    }
    return Observation.Get();
}

void UStationVisualsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    UHazardEvidenceComponent* Ev = Evidence.Get();
    UWorld* World = GetWorld();
    const UDemoSettingsSubsystem* Demo = World ? World->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
    if (!Ev || !Demo || !GetOwner())
    {
        return;
    }

    const bool bShowAll = Demo->GetShowVisuals();
    const FDetectionSettings S = Demo->GetSettings();
    UObservationComponent* Obs = ResolveObservation();

    FObsSample Sample;
    const bool bHasSample = Obs && Obs->GetLatestSample(Ev->StationId, Sample);

    const FVector Centre = Ev->GetComponentLocation();
    const FVector Extent = Ev->GetScaledBoxExtent();
    const double RootZ = GetOwner()->GetActorLocation().Z;
    const double EyeZ = (Obs && Obs->Camera) ? Obs->Camera->GetComponentLocation().Z : RootZ + FallbackEyeHeightCm;
    const FVector RingLocation(Centre.X, Centre.Y, RootZ + FloorOffsetCm);

    // Range ring. The check measures from the eye to the closest point on the box, so the ring is
    // where that 3D distance equals the limit for an eye at the current height. Centred on the box,
    // it is accurate to within the box's horizontal half-size.
    {
        const double Limit = Demo->GetRangeLimitFor(Ev);
        const double VerticalGap = FMath::Max(0.0, FMath::Abs(EyeZ - Centre.Z) - Extent.Z);
        const double Radius = Limit > VerticalGap
            ? FMath::Sqrt(Limit * Limit - VerticalGap * VerticalGap) + FMath::Min(Extent.X, Extent.Y)
            : 0.0;
        const FLinearColor Colour = (bHasSample && Sample.bInRange) ? PassColor : IdleColor;
        UpdateRing(RangeRing, RangeMid, RingLocation, Radius, Colour, bShowAll && bShowRangeRing, false);
        LastRangeRadius = static_cast<float>(Radius);
    }

    // Size ring. The check passes while 2 * atan(r / d) >= MinSizeDeg, i.e. while the eye is within
    // d = r / tan(MinSizeDeg / 2) of the box centre. The ring is that distance at the current eye height.
    {
        double Radius = 0.0;
        if (S.MinSizeDeg > 0.01f && S.MinSizeDeg < 179.f)
        {
            const double D = Ev->GetBoundingRadius() / FMath::Tan(FMath::DegreesToRadians(static_cast<double>(S.MinSizeDeg) * 0.5));
            const double Dz = EyeZ - Centre.Z;
            Radius = D > FMath::Abs(Dz) ? FMath::Sqrt(D * D - Dz * Dz) : 0.0;
        }
        const FLinearColor Colour = (bHasSample && Sample.bBigEnough) ? PassColor : IdleColor;
        UpdateRing(SizeRing, SizeMid, RingLocation, Radius, Colour, bShowAll && bShowSizeRing, true);
        LastSizeRadius = static_cast<float>(Radius);
    }

    // Sample points: rebuilt only when a new sampling round has arrived.
    if (SamplePoints)
    {
        const bool bShowPoints = bShowAll && bShowSamplePoints;
        SamplePoints->SetVisibility(bShowPoints);

        FSightTestResult Sight;
        if (bShowPoints && Obs && Obs->GetSampleRound() != LastSampleRound && Obs->GetLatestSight(Ev->StationId, Sight))
        {
            UpdatePoints(Sight);
            LastSampleRound = Obs->GetSampleRound();
        }
    }

    // Evidence box outline: red when not attended, amber while the episode is under the minimum,
    // green once it counts (step 4).
    if (bShowAll && bShowBoxOutline)
    {
        FLinearColor Colour = IdleColor;
        FStationObsState State;
        if (Obs && Obs->GetStationState(Ev->StationId, State))
        {
            switch (State.CurrentState)
            {
            case EAttendState::Counting: Colour = PassColor;  break;
            case EAttendState::Building: Colour = AmberColor; break;
            default:                     Colour = FailColor;  break;
            }
        }
        DrawDebugBox(World, Centre, Extent, Ev->GetComponentQuat(), Colour.ToFColor(true), false, -1.f, SDPG_World, 1.5f);
    }
}

void UStationVisualsComponent::UpdateRing(UStaticMeshComponent* Ring, UMaterialInstanceDynamic* Mid, const FVector& Location,
    double HorizontalRadius, const FLinearColor& Colour, bool bShow, bool bDashed)
{
    if (!Ring)
    {
        return;
    }

    // Named bShouldShow, not bVisible: USceneComponent already has a bVisible member, and shadowing it is a build error.
    const bool bShouldShow = bShow && Mid && HorizontalRadius > 1.0;
    Ring->SetVisibility(bShouldShow);
    if (!bShouldShow)
    {
        return;
    }

    // The engine plane is 100 cm across, so scale = diameter / 100.
    const double Scale = HorizontalRadius * 2.0 / 100.0;
    Ring->SetWorldLocationAndRotation(Location, FRotator::ZeroRotator);
    Ring->SetWorldScale3D(FVector(Scale, Scale, 1.0));

    Mid->SetScalarParameterValue(TEXT("Radius"), static_cast<float>(HorizontalRadius));
    Mid->SetScalarParameterValue(TEXT("LineWidth"), RingLineWidthCm);
    Mid->SetScalarParameterValue(TEXT("Dashed"), bDashed ? 1.f : 0.f);
    Mid->SetScalarParameterValue(TEXT("DashCount"), SizeRingDashCount);
    Mid->SetVectorParameterValue(TEXT("Color"), Colour);
}

void UStationVisualsComponent::UpdatePoints(const FSightTestResult& Sight)
{
    const int32 Count = Sight.Points.Num();

    if (SamplePoints->GetInstanceCount() != Count)
    {
        SamplePoints->ClearInstances();
        for (int32 Index = 0; Index < Count; ++Index)
        {
            SamplePoints->AddInstance(FTransform::Identity, /*bWorldSpace=*/ true);
        }
    }

    const FVector Scale(PointDiameterCm / 100.0); // engine sphere is 100 cm across

    for (int32 Index = 0; Index < Count; ++Index)
    {
        SamplePoints->UpdateInstanceTransform(Index, FTransform(FQuat::Identity, Sight.Points[Index], Scale),
            /*bWorldSpace=*/ true, /*bMarkRenderStateDirty=*/ false, /*bTeleport=*/ true);

        const bool bClear = Sight.PointClear.IsValidIndex(Index) && Sight.PointClear[Index];
        const FLinearColor Colour = bClear ? PassColor : FailColor;
        const float Data[3] = { Colour.R, Colour.G, Colour.B };
        SamplePoints->SetCustomData(Index, MakeArrayView(Data, 3), /*bMarkRenderStateDirty=*/ false);
    }

    SamplePoints->MarkRenderStateDirty();
}
