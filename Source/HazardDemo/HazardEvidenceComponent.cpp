// HazardEvidenceComponent.cpp

#include "HazardEvidenceComponent.h"
#include "DemoSettingsSubsystem.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

UHazardEvidenceComponent::UHazardEvidenceComponent()
{
    PrimaryComponentTick.bCanEverTick = false;

    // A measuring volume only: it never blocks, overlaps or gets hit by traces.
    SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
    SetGenerateOverlapEvents(false);
    SetCanEverAffectNavigation(false);

    // Default size: a strip along a 60 cm edge, 25 cm deep and 25 cm tall.
    InitBoxExtent(FVector(12.5f, 30.f, 12.5f));
    ShapeColor = FColor(255, 170, 0);
}

void UHazardEvidenceComponent::BeginPlay()
{
    Super::BeginPlay();

    ApplyVariant();

    if (UWorld* World = GetWorld())
    {
        if (UDemoSettingsSubsystem* Demo = World->GetSubsystem<UDemoSettingsSubsystem>())
        {
            Demo->RegisterStation(this);
        }
    }
}

void UHazardEvidenceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (UWorld* World = GetWorld())
    {
        if (UDemoSettingsSubsystem* Demo = World->GetSubsystem<UDemoSettingsSubsystem>())
        {
            Demo->UnregisterStation(this);
        }
    }

    Super::EndPlay(EndPlayReason);
}

void UHazardEvidenceComponent::ApplyVariant()
{
    AActor* Owner = GetOwner();
    if (!Owner)
    {
        return;
    }

    TArray<USceneComponent*> Components;
    Owner->GetComponents<USceneComponent>(Components);

    for (USceneComponent* Group : Components)
    {
        const bool bHazardGroup = Group->ComponentHasTag(HazardVisualTag);
        const bool bSafeGroup = Group->ComponentHasTag(SafeVisualTag);
        if (!bHazardGroup && !bSafeGroup)
        {
            continue;
        }

        const bool bShow = bHazardGroup
            ? (Variant == EHazardVariant::Hazardous)
            : (Variant == EHazardVariant::Safe);

        Group->SetVisibility(bShow, /*bPropagateToChildren=*/ true);

        // Hidden meshes still collide, so switch collision off on the hidden version and everything under it.
        TArray<USceneComponent*> Subtree;
        Group->GetChildrenComponents(/*bIncludeAllDescendants=*/ true, Subtree);
        Subtree.Add(Group);

        for (USceneComponent* Child : Subtree)
        {
            if (UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Child))
            {
                Primitive->SetCollisionEnabled(bShow ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
            }
        }
    }
}

void UHazardEvidenceComponent::PostApplyToComponent()
{
    Super::PostApplyToComponent();

    // When the editor re-runs the Construction Script, values set on this placed instance (Variant included)
    // are copied back only after the script has run, so the script's ApplyVariant used the Blueprint default.
    // Apply again now that the instance's own Variant is in place.
    ApplyVariant();
}

void UHazardEvidenceComponent::SetVariant(EHazardVariant NewVariant)
{
    Variant = NewVariant;
    ApplyVariant();
}

void UHazardEvidenceComponent::GetSamplePoints(TArray<FVector>& OutPoints) const
{
    OutPoints.Reset();

    // Manual points win: any child scene component tagged EvidencePoint.
    TArray<USceneComponent*> Children;
    GetChildrenComponents(/*bIncludeAllDescendants=*/ true, Children);
    for (const USceneComponent* Child : Children)
    {
        if (Child && Child->ComponentHasTag(TEXT("EvidencePoint")))
        {
            OutPoints.Add(Child->GetComponentLocation());
        }
    }
    if (OutPoints.Num() > 0)
    {
        return;
    }

    // Generated points, built in the box's local (unscaled) space, then transformed to world.
    const FTransform& T = GetComponentTransform();
    const FVector E = GetUnscaledBoxExtent();
    const double K = 1.0 - CornerInset;

    OutPoints.Reserve(15);

    // Centre
    OutPoints.Add(T.TransformPosition(FVector::ZeroVector));

    // 6 face centres
    OutPoints.Add(T.TransformPosition(FVector( E.X, 0.0, 0.0)));
    OutPoints.Add(T.TransformPosition(FVector(-E.X, 0.0, 0.0)));
    OutPoints.Add(T.TransformPosition(FVector(0.0,  E.Y, 0.0)));
    OutPoints.Add(T.TransformPosition(FVector(0.0, -E.Y, 0.0)));
    OutPoints.Add(T.TransformPosition(FVector(0.0, 0.0,  E.Z)));
    OutPoints.Add(T.TransformPosition(FVector(0.0, 0.0, -E.Z)));

    // 8 corners, pulled towards the centre
    for (int32 SX = -1; SX <= 1; SX += 2)
    {
        for (int32 SY = -1; SY <= 1; SY += 2)
        {
            for (int32 SZ = -1; SZ <= 1; SZ += 2)
            {
                OutPoints.Add(T.TransformPosition(FVector(SX * E.X * K, SY * E.Y * K, SZ * E.Z * K)));
            }
        }
    }
}

void UHazardEvidenceComponent::GetCorners(TArray<FVector>& OutCorners) const
{
    OutCorners.Reset(8);

    const FTransform& T = GetComponentTransform();
    const FVector E = GetUnscaledBoxExtent();

    for (int32 SX = -1; SX <= 1; SX += 2)
    {
        for (int32 SY = -1; SY <= 1; SY += 2)
        {
            for (int32 SZ = -1; SZ <= 1; SZ += 2)
            {
                OutCorners.Add(T.TransformPosition(FVector(SX * E.X, SY * E.Y, SZ * E.Z)));
            }
        }
    }
}

float UHazardEvidenceComponent::GetBoundingRadius() const
{
    return static_cast<float>(GetScaledBoxExtent().Size());
}

FVector UHazardEvidenceComponent::GetClosestPointOnBox(const FVector& WorldLocation) const
{
    // Clamp in local space, where the box is axis-aligned, then transform back.
    const FTransform& T = GetComponentTransform();
    const FVector Local = T.InverseTransformPosition(WorldLocation);
    const FVector E = GetUnscaledBoxExtent();

    const FVector Clamped(
        FMath::Clamp(Local.X, -E.X, E.X),
        FMath::Clamp(Local.Y, -E.Y, E.Y),
        FMath::Clamp(Local.Z, -E.Z, E.Z));

    return T.TransformPosition(Clamped);
}

bool UHazardEvidenceComponent::IsInsideBox(const FVector& WorldLocation, float ToleranceCm) const
{
    const FTransform& T = GetComponentTransform();
    const FVector Local = T.InverseTransformPosition(WorldLocation);
    const FVector E = GetUnscaledBoxExtent();

    // Convert the world-space tolerance into local units on each axis.
    const FVector S = T.GetScale3D().GetAbs();
    const double MinScale = static_cast<double>(UE_KINDA_SMALL_NUMBER);
    const double TolX = ToleranceCm / FMath::Max(S.X, MinScale);
    const double TolY = ToleranceCm / FMath::Max(S.Y, MinScale);
    const double TolZ = ToleranceCm / FMath::Max(S.Z, MinScale);

    return FMath::Abs(Local.X) <= E.X + TolX
        && FMath::Abs(Local.Y) <= E.Y + TolY
        && FMath::Abs(Local.Z) <= E.Z + TolZ;
}
