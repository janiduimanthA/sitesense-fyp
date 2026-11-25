// Hazard Detection Demo: the evidence box of a hazard station.

#include "HazardEvidenceComponent.h"
#include "DemoSettingsSubsystem.h"
#include "Engine/CollisionProfile.h"
#include "GameFramework/Actor.h"

const FName UHazardEvidenceComponent::HazardVisualTag(TEXT("HazardVisual"));
const FName UHazardEvidenceComponent::SafeVisualTag(TEXT("SafeVisual"));
const FName UHazardEvidenceComponent::EvidencePointTag(TEXT("EvidencePoint"));

UHazardEvidenceComponent::UHazardEvidenceComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// Covers a 60 cm edge strip. Size it to the feature with Box Extent and keep the scale at 1.
	InitBoxExtent(FVector(12.5f, 30.f, 12.5f));

	// A measuring volume, not a blocker.
	SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);

	// The outline shows in the editor only; later steps draw their own in-game outline.
	bHiddenInGame = true;
	ShapeColor = FColor(255, 160, 0);
	LineThickness = 1.5f;
}

void UHazardEvidenceComponent::BeginPlay()
{
	Super::BeginPlay();

	ApplyVariant();

	if (UDemoSettingsSubsystem* Settings = UDemoSettingsSubsystem::Get(this))
	{
		Settings->RegisterStation(this);
	}
}

void UHazardEvidenceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UDemoSettingsSubsystem* Settings = UDemoSettingsSubsystem::Get(this))
	{
		Settings->UnregisterStation(this);
	}

	Super::EndPlay(EndPlayReason);
}

#if WITH_EDITOR
void UHazardEvidenceComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	if (PropertyChangedEvent.GetMemberPropertyName() == GET_MEMBER_NAME_CHECKED(UHazardEvidenceComponent, Variant))
	{
		ApplyVariant();
	}
}
#endif

// --- Variant ---

void UHazardEvidenceComponent::ApplyVariant()
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	const bool bHazardous = IsHazardous();

	TInlineComponentArray<USceneComponent*> Components(Owner);
	for (USceneComponent* Component : Components)
	{
		if (Component->ComponentHasTag(HazardVisualTag))
		{
			SetVersionActive(Component, bHazardous);
		}
		else if (Component->ComponentHasTag(SafeVisualTag))
		{
			SetVersionActive(Component, !bHazardous);
		}
	}
}

void UHazardEvidenceComponent::SetVariant(EHazardVariant NewVariant)
{
	const bool bChanged = Variant != NewVariant;
	Variant = NewVariant;
	ApplyVariant();

	if (bChanged)
	{
		OnVariantChanged.Broadcast(this);
	}
}

void UHazardEvidenceComponent::FlipVariant()
{
	SetVariant(IsHazardous() ? EHazardVariant::Safe : EHazardVariant::Hazardous);
}

void UHazardEvidenceComponent::SetVersionActive(USceneComponent* VersionRoot, bool bActive)
{
	VersionRoot->SetVisibility(bActive, /*bPropagateToChildren=*/ true);

	TArray<USceneComponent*> Parts;
	VersionRoot->GetChildrenComponents(/*bIncludeAllDescendants=*/ true, Parts);
	Parts.Add(VersionRoot);

	for (USceneComponent* Part : Parts)
	{
		UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Part);
		if (!Primitive || Primitive == this)
		{
			continue;
		}

		const ECollisionEnabled::Type Current = Primitive->GetCollisionEnabled();

		if (!bActive)
		{
			if (Current != ECollisionEnabled::NoCollision)
			{
				SavedCollision.Add(Primitive, Current);
				Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			}
			continue;
		}

		// Showing: restore what this component switched off. A version that was already hidden when the
		// level was loaded or copied for Play In Editor has no saved value, so fall back to the authored
		// setting on the Blueprint's component template.
		if (const TEnumAsByte<ECollisionEnabled::Type>* Saved = SavedCollision.Find(Primitive))
		{
			Primitive->SetCollisionEnabled(*Saved);
			SavedCollision.Remove(Primitive);
		}
		else if (Current == ECollisionEnabled::NoCollision)
		{
			if (const UPrimitiveComponent* Template = Cast<UPrimitiveComponent>(Primitive->GetArchetype()))
			{
				Primitive->SetCollisionEnabled(Template->GetCollisionEnabled());
			}
		}
	}
}

// --- Geometry ---

FVector UHazardEvidenceComponent::GetBoxCentre() const
{
	return GetComponentLocation();
}

float UHazardEvidenceComponent::GetHalfDiagonal() const
{
	return GetScaledBoxExtent().GetAbs().Size();
}

TArray<FVector> UHazardEvidenceComponent::GetCorners() const
{
	const FTransform& Transform = GetComponentTransform();
	const FVector Extent = GetUnscaledBoxExtent();

	TArray<FVector> Corners;
	Corners.Reserve(8);
	for (int32 Index = 0; Index < 8; ++Index)
	{
		const FVector Local(
			(Index & 1) ? Extent.X : -Extent.X,
			(Index & 2) ? Extent.Y : -Extent.Y,
			(Index & 4) ? Extent.Z : -Extent.Z);
		Corners.Add(Transform.TransformPosition(Local));
	}
	return Corners;
}

void UHazardEvidenceComponent::GetCustomSamplePoints(TArray<FVector>& OutPoints) const
{
	TArray<USceneComponent*> Children;
	GetChildrenComponents(/*bIncludeAllDescendants=*/ true, Children);
	for (const USceneComponent* Child : Children)
	{
		if (Child && Child->ComponentHasTag(EvidencePointTag))
		{
			OutPoints.Add(Child->GetComponentLocation());
		}
	}
}

bool UHazardEvidenceComponent::HasCustomSamplePoints() const
{
	TArray<FVector> Custom;
	GetCustomSamplePoints(Custom);
	return Custom.Num() > 0;
}

TArray<FVector> UHazardEvidenceComponent::GetSamplePoints() const
{
	TArray<FVector> Points;

	// Hand-placed points replace the generated ones.
	GetCustomSamplePoints(Points);
	if (Points.Num() > 0)
	{
		return Points;
	}

	// Built from the current extent each call, so resizing the box (even while playing) is always reflected.
	const FTransform& Transform = GetComponentTransform();
	const FVector E = GetUnscaledBoxExtent();
	const float Keep = 1.f - FMath::Clamp(CornerPull, 0.f, 1.f);

	Points.Reserve(15);

	// Centre.
	Points.Add(Transform.TransformPosition(FVector::ZeroVector));

	// 6 face centres.
	Points.Add(Transform.TransformPosition(FVector( E.X, 0.f, 0.f)));
	Points.Add(Transform.TransformPosition(FVector(-E.X, 0.f, 0.f)));
	Points.Add(Transform.TransformPosition(FVector(0.f,  E.Y, 0.f)));
	Points.Add(Transform.TransformPosition(FVector(0.f, -E.Y, 0.f)));
	Points.Add(Transform.TransformPosition(FVector(0.f, 0.f,  E.Z)));
	Points.Add(Transform.TransformPosition(FVector(0.f, 0.f, -E.Z)));

	// 8 corners, pulled towards the centre.
	for (int32 Index = 0; Index < 8; ++Index)
	{
		const FVector Corner(
			(Index & 1) ? E.X : -E.X,
			(Index & 2) ? E.Y : -E.Y,
			(Index & 4) ? E.Z : -E.Z);
		Points.Add(Transform.TransformPosition(Corner * Keep));
	}

	return Points;
}

FVector UHazardEvidenceComponent::GetClosestPoint(const FVector& WorldPoint) const
{
	// Work in the box's rotated frame at world scale, so non-uniform scale is handled correctly.
	const FQuat Rotation = GetComponentQuat();
	const FVector Centre = GetComponentLocation();
	const FVector Extent = GetScaledBoxExtent().GetAbs();
	const FVector Local = Rotation.UnrotateVector(WorldPoint - Centre);

	const FVector Clamped(
		FMath::Clamp(Local.X, -Extent.X, Extent.X),
		FMath::Clamp(Local.Y, -Extent.Y, Extent.Y),
		FMath::Clamp(Local.Z, -Extent.Z, Extent.Z));

	return Centre + Rotation.RotateVector(Clamped);
}

float UHazardEvidenceComponent::GetDistanceTo(const FVector& WorldPoint) const
{
	return FVector::Dist(WorldPoint, GetClosestPoint(WorldPoint));
}

bool UHazardEvidenceComponent::IsInsideBox(const FVector& WorldPoint, float Tolerance) const
{
	const FVector Local = GetComponentQuat().UnrotateVector(WorldPoint - GetComponentLocation());
	const FVector Limit = GetScaledBoxExtent().GetAbs() + FVector(FMath::Max(Tolerance, 0.f));

	return FMath::Abs(Local.X) <= Limit.X
		&& FMath::Abs(Local.Y) <= Limit.Y
		&& FMath::Abs(Local.Z) <= Limit.Z;
}
