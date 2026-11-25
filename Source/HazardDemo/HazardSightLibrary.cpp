// Hazard Detection Demo: line-of-sight test and step 1 test tools.

#include "HazardSightLibrary.h"
#include "DemoSettingsSubsystem.h"
#include "HazardDemo.h"
#include "HazardEvidenceComponent.h"
#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

FSightTestResult UHazardSightLibrary::TraceStation(UHazardEvidenceComponent* Station, FVector Eye, AActor* IgnoredActor)
{
	FSightTestResult Result;

	UWorld* World = Station ? Station->GetWorld() : nullptr;
	if (!World)
	{
		return Result;
	}

	Result.bValid = true;
	Result.StationId = Station->StationId;
	Result.Eye = Eye;
	Result.Distance = Station->GetDistanceTo(Eye);

	// Complex traces test the real triangles, so imported meshes block exactly where they are drawn.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HazardSight), /*bTraceComplex=*/ true);
	if (IgnoredActor)
	{
		Params.AddIgnoredActor(IgnoredActor);
	}

	const TArray<FVector> SamplePoints = Station->GetSamplePoints();
	Result.Points.Reserve(SamplePoints.Num());

	for (const FVector& Point : SamplePoints)
	{
		FSightPointResult& PointResult = Result.Points.AddDefaulted_GetRef();
		PointResult.Point = Point;

		FHitResult Hit;
		PointResult.bHit = World->LineTraceSingleByChannel(Hit, Eye, Point, ECC_HazardSight, Params);
		if (PointResult.bHit)
		{
			PointResult.HitLocation = Hit.ImpactPoint;
			PointResult.HitActor = Hit.GetActor();
		}

		PointResult.bClear = !PointResult.bHit || Station->IsInsideBox(Hit.ImpactPoint, Station->InsideTolerance);
		if (PointResult.bClear)
		{
			++Result.NumClear;
		}
	}

	Result.NumPoints = Result.Points.Num();
	Result.VisibleShare = Result.NumPoints > 0 ? static_cast<float>(Result.NumClear) / Result.NumPoints : 0.f;
	return Result;
}

namespace HazardSightDebug
{
#if ENABLE_DRAW_DEBUG
	/**
	 * Draws one station's sight result: box (red hazardous, green safe), sample points (green clear,
	 * red blocked) and a label. Duration <= 0 draws for a single frame. Returns the label text.
	 */
	static FString DrawResult(UWorld* World, const UHazardEvidenceComponent* Station, const FSightTestResult& Result, int32 StationIndex, float Duration)
	{
		const bool bOneFrame = Duration <= 0.f;
		const float LineLifeTime = bOneFrame ? -1.f : Duration;
		const float TextDuration = bOneFrame ? 0.f : Duration;

		// Foreground depth priority: blocked points stay visible through the obstacle that blocks them.
		const FColor BoxColour = Station->IsHazardous() ? FColor::Red : FColor::Green;
		const FVector Extent = Station->GetScaledBoxExtent().GetAbs();
		DrawDebugBox(World, Station->GetBoxCentre(), Extent, Station->GetComponentQuat(), BoxColour,
			/*bPersistentLines=*/ false, LineLifeTime, SDPG_Foreground, /*Thickness=*/ 1.5f);

		TArray<FString> Blockers;
		for (const FSightPointResult& Point : Result.Points)
		{
			DrawDebugPoint(World, Point.Point, 12.f, Point.bClear ? FColor::Green : FColor::Red,
				/*bPersistentLines=*/ false, LineLifeTime, SDPG_Foreground);

			if (!Point.bClear && Point.HitActor)
			{
				Blockers.AddUnique(Point.HitActor->GetActorNameOrLabel());
			}
		}

		FString Text = FString::Printf(TEXT("Station %s  %s\n%.1f m   visible %d/%d (%.2f)"),
			*Result.StationId.ToString(),
			Station->IsHazardous() ? TEXT("HAZARDOUS") : TEXT("SAFE"),
			Result.Distance / 100.f,
			Result.NumClear, Result.NumPoints, Result.VisibleShare);
		if (Blockers.Num() > 0)
		{
			Text += TEXT("\nblocked by ") + FString::Join(Blockers, TEXT(", "));
		}

		// Label above the box in the box's colour (white would vanish against the white walls),
		// plus the same line at the top of the screen where it is easy to read.
		DrawDebugString(World, Station->GetBoxCentre() + FVector(0.f, 0.f, Extent.Z + 30.f), Text,
			/*TestBaseActor=*/ nullptr, BoxColour, TextDuration, /*bDrawShadow=*/ true, /*FontScale=*/ 1.1f);

		if (GEngine)
		{
			const uint64 MessageKey = 0x48415A00ull + static_cast<uint64>(StationIndex);
			GEngine->AddOnScreenDebugMessage(MessageKey, TextDuration, BoxColour, Text.Replace(TEXT("\n"), TEXT("   ")));
		}

		return Text;
	}
#endif

#if !UE_BUILD_SHIPPING
	/** '+' clear, '-' blocked, in sample point order. Generated points are grouped centre | 6 faces | 8 corners. */
	static FString PointPattern(const UHazardEvidenceComponent* Station, const FSightTestResult& Result)
	{
		FString Pattern;
		const bool bGrouped = Result.NumPoints == 15 && !Station->HasCustomSamplePoints();
		for (int32 Index = 0; Index < Result.Points.Num(); ++Index)
		{
			if (bGrouped && (Index == 1 || Index == 7))
			{
				Pattern += TEXT("|");
			}
			Pattern += Result.Points[Index].bClear ? TEXT("+") : TEXT("-");
		}
		return Pattern;
	}
#endif
}

void UHazardSightLibrary::DebugTraceAllStations(const UObject* WorldContextObject, FVector Eye, AActor* IgnoredActor)
{
#if ENABLE_DRAW_DEBUG
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	UDemoSettingsSubsystem* Settings = UDemoSettingsSubsystem::Get(WorldContextObject);
	if (!World || !Settings)
	{
		return;
	}

	const TArray<UHazardEvidenceComponent*> Stations = Settings->GetStations();
	for (int32 Index = 0; Index < Stations.Num(); ++Index)
	{
		const FSightTestResult Result = TraceStation(Stations[Index], Eye, IgnoredActor);
		if (Result.bValid)
		{
			HazardSightDebug::DrawResult(World, Stations[Index], Result, Index, /*Duration=*/ 0.f);
		}
	}
#endif
}

void UHazardSightLibrary::FlipAllVariants(const UObject* WorldContextObject)
{
	UDemoSettingsSubsystem* Settings = UDemoSettingsSubsystem::Get(WorldContextObject);
	if (!Settings)
	{
		return;
	}

	TArray<FString> Parts;
	for (UHazardEvidenceComponent* Station : Settings->GetStations())
	{
		Station->FlipVariant();
		Parts.Add(FString::Printf(TEXT("%s %s"), *Station->StationId.ToString(), Station->IsHazardous() ? TEXT("HAZARDOUS") : TEXT("SAFE")));
	}

	const FString Message = TEXT("Variants flipped: ") + FString::Join(Parts, TEXT(", "));
	UE_LOG(LogHazardDemo, Log, TEXT("%s"), *Message);

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(INDEX_NONE, 3.f, FColor::Yellow, Message);
	}
}

// --- Console command: Hazard.TraceTest [X Y Z [Seconds]] ---
// Developer tool, not part of the demo UI. Logs each station's sight result and draws it for a few
// seconds, from the player camera or from a given eye position. Handy for checking an obstacle or a
// newly imported station mesh without holding T.

#if !UE_BUILD_SHIPPING
namespace HazardSightDebug
{
	/** The playing world: the one the command came from if it is playing, otherwise the first PIE or game world. */
	static UWorld* FindPlayWorld(UWorld* GivenWorld)
	{
		if (GivenWorld && (GivenWorld->WorldType == EWorldType::PIE || GivenWorld->WorldType == EWorldType::Game))
		{
			return GivenWorld;
		}
		if (GEngine)
		{
			for (const FWorldContext& Context : GEngine->GetWorldContexts())
			{
				if (Context.World() && (Context.WorldType == EWorldType::PIE || Context.WorldType == EWorldType::Game))
				{
					return Context.World();
				}
			}
		}
		return nullptr;
	}

	static void RunTraceTest(const TArray<FString>& Args, UWorld* GivenWorld)
	{
		UWorld* World = FindPlayWorld(GivenWorld);
		UDemoSettingsSubsystem* Settings = UDemoSettingsSubsystem::Get(World);
		if (!World || !Settings)
		{
			UE_LOG(LogHazardDemo, Warning, TEXT("Hazard.TraceTest only works while playing (Play In Editor or a game build)."));
			return;
		}

		APlayerController* PlayerController = World->GetFirstPlayerController();
		APawn* Pawn = PlayerController ? PlayerController->GetPawn() : nullptr;

		FVector Eye;
		if (Args.Num() >= 3)
		{
			Eye = FVector(FCString::Atod(*Args[0]), FCString::Atod(*Args[1]), FCString::Atod(*Args[2]));
		}
		else if (Pawn)
		{
			// The camera the player renders from, as every measure must use.
			const UCameraComponent* Camera = Pawn->FindComponentByClass<UCameraComponent>();
			Eye = Camera ? Camera->GetComponentLocation() : Pawn->GetPawnViewLocation();
		}
		else
		{
			UE_LOG(LogHazardDemo, Warning, TEXT("Hazard.TraceTest: no player pawn; pass an eye position: Hazard.TraceTest X Y Z"));
			return;
		}

		const float Seconds = Args.Num() >= 4 ? FCString::Atof(*Args[3]) : 5.f;

		UE_LOG(LogHazardDemo, Display, TEXT("Hazard.TraceTest from eye (%.0f, %.0f, %.0f)"), Eye.X, Eye.Y, Eye.Z);

		const TArray<UHazardEvidenceComponent*> Stations = Settings->GetStations();
		for (int32 Index = 0; Index < Stations.Num(); ++Index)
		{
			UHazardEvidenceComponent* Station = Stations[Index];
			const FSightTestResult Result = UHazardSightLibrary::TraceStation(Station, Eye, Pawn);

			FString Text = FString::Printf(TEXT("Station %s  %s   %.1f m   visible %d/%d (%.2f)"),
				*Result.StationId.ToString(), Station->IsHazardous() ? TEXT("HAZARDOUS") : TEXT("SAFE"),
				Result.Distance / 100.f, Result.NumClear, Result.NumPoints, Result.VisibleShare);
#if ENABLE_DRAW_DEBUG
			Text = DrawResult(World, Station, Result, Index, Seconds).Replace(TEXT("\n"), TEXT("   "));
#endif
			UE_LOG(LogHazardDemo, Display, TEXT("  %s   points %s"), *Text, *PointPattern(Station, Result));
		}
	}

	static FAutoConsoleCommandWithWorldAndArgs TraceTestCommand(
		TEXT("Hazard.TraceTest"),
		TEXT("Traces every station from the player camera, or from X Y Z if given, logs the result and draws it. Usage: Hazard.TraceTest [X Y Z [Seconds]]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&RunTraceTest));

	static void RunFlipVariants(UWorld* GivenWorld)
	{
		UHazardSightLibrary::FlipAllVariants(FindPlayWorld(GivenWorld));
	}

	static FAutoConsoleCommandWithWorld FlipVariantsCommand(
		TEXT("Hazard.FlipVariants"),
		TEXT("Flips the variant of every station, the same as the V key."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&RunFlipVariants));
}
#endif
