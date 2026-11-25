// ObservationComponent.cpp

#include "ObservationComponent.h"
#include "DemoSettingsSubsystem.h"
#include "HazardEvidenceComponent.h"
#include "HazardSightLibrary.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

UObservationComponent::UObservationComponent()
{
    PrimaryComponentTick.bCanEverTick = true;

    // Run after movement and camera updates, so each sample sees this frame's view.
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UObservationComponent::BeginPlay()
{
    Super::BeginPlay();

    if (!Camera && GetOwner())
    {
        Camera = GetOwner()->FindComponentByClass<UCameraComponent>();
    }

    if (!Camera)
    {
        UE_LOG(LogTemp, Warning, TEXT("ObservationComponent on %s found no camera; nothing will be sampled."),
            *GetNameSafe(GetOwner()));
    }
}

void UObservationComponent::SetPaused(bool bInPaused)
{
    bPaused = bInPaused;
    TimeSinceSample = 0.f;
    PeakTurnRateSinceSample = 0.f;
}

void UObservationComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    if (!Camera || DeltaTime <= 0.f)
    {
        return;
    }

    // Turn rate is measured every frame and the peak kept until the next sample.
    // Reading rotation only at sample time would miss a quick flick and back.
    const FQuat CurrentQuat = Camera->GetComponentQuat();
    if (bHasPreviousQuat)
    {
        const float DegreesThisFrame = FMath::RadiansToDegrees(static_cast<float>(CurrentQuat.AngularDistance(PreviousCameraQuat)));
        PeakTurnRateSinceSample = FMath::Max(PeakTurnRateSinceSample, DegreesThisFrame / DeltaTime);
    }
    PreviousCameraQuat = CurrentQuat;
    bHasPreviousQuat = true;

    if (bPaused)
    {
        PeakTurnRateSinceSample = 0.f;
        return;
    }

    const UDemoSettingsSubsystem* Demo = GetWorld() ? GetWorld()->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
    if (!Demo)
    {
        return;
    }

    const float Interval = 1.f / FMath::Max(Demo->GetSettings().SampleRateHz, 1.f);

    TimeSinceSample += DeltaTime;
    if (TimeSinceSample >= Interval)
    {
        // Drop any backlog after a hitch rather than firing a burst of catch-up samples.
        TimeSinceSample = FMath::Fmod(TimeSinceSample, Interval);
        TakeSamples();
        PeakTurnRateSinceSample = 0.f;
    }
}

void UObservationComponent::TakeSamples()
{
    UWorld* World = GetWorld();
    UDemoSettingsSubsystem* Demo = World ? World->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
    if (!Demo || !Camera)
    {
        return;
    }

    // Cache this camera's own view. Never use the player controller's current view target:
    // in observer view (step 7) that is a different camera.
    ViewLocation = Camera->GetComponentLocation();
    ViewRotation = Camera->GetComponentQuat();
    TanHalfHorizontalFov = FMath::Tan(FMath::DegreesToRadians(static_cast<double>(Camera->FieldOfView) * 0.5));

    ViewAspectRatio = 16.0 / 9.0;
    if (GEngine && GEngine->GameViewport)
    {
        FVector2D ViewportSize;
        GEngine->GameViewport->GetViewportSize(ViewportSize);
        if (ViewportSize.Y > 0.0)
        {
            ViewAspectRatio = ViewportSize.X / ViewportSize.Y;
        }
    }

    const FDetectionSettings Settings = Demo->GetSettings();
    const float Now = World->GetTimeSeconds();

    for (const UHazardEvidenceComponent* Station : Demo->GetStations())
    {
        const FObsSample Sample = MeasureStation(Station, Settings, Demo->GetRangeLimitFor(Station), Now);
        Latest.Add(Station->StationId, Sample);
        History.Add(Sample);
    }

    ++SampleRounds;
    OnSampled.Broadcast();
}

FObsSample UObservationComponent::MeasureStation(const UHazardEvidenceComponent* Station, const FDetectionSettings& Settings,
    float RangeLimitCm, float Now) const
{
    FObsSample Out;
    Out.Time = Now;
    Out.StationId = Station->StationId;
    Out.bTabletUp = bTabletUp;
    Out.RangeLimitCm = RangeLimitCm;
    Out.TurnRateDegPerSec = PeakTurnRateSinceSample;

    const FVector Centre = Station->GetComponentLocation();
    const FVector ToCentre = Centre - ViewLocation;
    const double CentreDistance = ToCentre.Size();

    // 1. In range: distance to the closest point on the box, so large boxes behave sensibly.
    Out.DistanceCm = static_cast<float>(FVector::Dist(ViewLocation, Station->GetClosestPointOnBox(ViewLocation)));
    Out.bInRange = Out.DistanceCm <= RangeLimitCm;

    // 2. On screen: the centre or any corner projects inside the viewport.
    TArray<FVector> Corners;
    Station->GetCorners(Corners);
    Corners.Add(Centre);

    bool bAnyInFront = false;
    bool bAnyInside = false;
    FVector2D RectMin(TNumericLimits<double>::Max());
    FVector2D RectMax(-TNumericLimits<double>::Max());

    for (const FVector& Point : Corners)
    {
        FVector2D UV;
        if (ProjectToViewport(Point, UV))
        {
            bAnyInFront = true;
            RectMin = RectMin.ComponentMin(UV);
            RectMax = RectMax.ComponentMax(UV);
            bAnyInside |= (UV.X >= 0.0 && UV.X <= 1.0 && UV.Y >= 0.0 && UV.Y <= 1.0);
        }
    }

    Out.bOnScreen = bAnyInside;
    if (bAnyInFront)
    {
        Out.ScreenRectMin = RectMin;
        Out.ScreenRectMax = RectMax;
    }

    FVector2D CentreUV;
    Out.ScreenCentre = ProjectToViewport(Centre, CentreUV) ? CentreUV : FVector2D(-1.0, -1.0);

    // 3. Near centre: angle between the camera's forward direction and the box centre.
    const double CosTheta = CentreDistance > UE_KINDA_SMALL_NUMBER
        ? FVector::DotProduct(ViewRotation.GetForwardVector(), ToCentre / CentreDistance)
        : 1.0;
    Out.ThetaDeg = static_cast<float>(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(CosTheta, -1.0, 1.0))));
    Out.bCentred = Out.ThetaDeg <= Settings.CentreConeDeg;

    // 4. Big enough: apparent size 2 * atan(r / d), with r = half the box diagonal.
    const double Radius = Station->GetBoundingRadius();
    Out.AlphaDeg = CentreDistance > Radius
        ? static_cast<float>(FMath::RadiansToDegrees(2.0 * FMath::Atan(Radius / CentreDistance)))
        : 180.f;
    Out.bBigEnough = Out.AlphaDeg >= Settings.MinSizeDeg;

    // 5. Not blocked: share of sample points with a clear line of sight (step 1 rule).
    const FSightTestResult Sight = UHazardSightLibrary::TraceStation(this, Station, ViewLocation, GetOwner(), /*bDrawDebug=*/ false);
    Out.VisibleShare = Sight.VisibleShare;
    Out.bVisible = Out.VisibleShare >= Settings.MinVisibleShare;

    // 6. Steady: peak turn rate since the previous sample.
    Out.bSteady = Out.TurnRateDegPerSec <= Settings.MaxTurnRateDegPerSec;

    Out.bAttended = Out.bInRange && Out.bOnScreen && Out.bCentred && Out.bBigEnough && Out.bVisible && Out.bSteady;
    return Out;
}

bool UObservationComponent::ProjectToViewport(const FVector& WorldPoint, FVector2D& OutUV) const
{
    // Into camera space: X forward, Y right, Z up.
    const FVector Local = ViewRotation.UnrotateVector(WorldPoint - ViewLocation);
    if (Local.X <= 1.0)
    {
        return false; // behind, or at, the camera
    }

    // Unreal keeps the horizontal field of view fixed by default, so the vertical one follows the aspect ratio.
    const double TanHalfVerticalFov = TanHalfHorizontalFov / ViewAspectRatio;

    OutUV.X = 0.5 + 0.5 * (Local.Y / Local.X) / TanHalfHorizontalFov;
    OutUV.Y = 0.5 - 0.5 * (Local.Z / Local.X) / TanHalfVerticalFov;
    return true;
}

TArray<FObsSample> UObservationComponent::GetLatestSamples() const
{
    TArray<FObsSample> Out;
    const UDemoSettingsSubsystem* Demo = GetWorld() ? GetWorld()->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
    if (!Demo)
    {
        return Out;
    }

    for (const UHazardEvidenceComponent* Station : Demo->GetStations())
    {
        if (const FObsSample* Sample = Latest.Find(Station->StationId))
        {
            Out.Add(*Sample);
        }
    }
    return Out;
}

void UObservationComponent::ClearHistory()
{
    History.Reset();
    Latest.Reset();
    SampleRounds = 0;
}

FText UObservationComponent::BuildReadout() const
{
    const UDemoSettingsSubsystem* Demo = GetWorld() ? GetWorld()->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
    if (!Demo)
    {
        return FText::FromString(TEXT("No demo subsystem in this world."));
    }

    const FDetectionSettings S = Demo->GetSettings();
    auto PassFail = [](bool bPass) { return bPass ? TEXT("PASS") : TEXT("FAIL"); };

    FString Out = FString::Printf(TEXT("OBSERVATION   %.0f Hz   round %d   samples %d%s\n"),
        S.SampleRateHz, SampleRounds, History.Num(), bPaused ? TEXT("   PAUSED") : TEXT(""));

    for (const UHazardEvidenceComponent* Station : Demo->GetStations())
    {
        const FObsSample* Sample = Latest.Find(Station->StationId);

        Out += FString::Printf(TEXT("\nStation %s (%s)%s\n"),
            *Station->StationId.ToString(),
            *UEnum::GetDisplayValueAsText(Station->Variant).ToString(),
            (Sample && Sample->bAttended) ? TEXT("   ATTENDED") : TEXT(""));

        if (!Sample)
        {
            Out += TEXT("  no sample yet\n");
            continue;
        }

        Out += FString::Printf(TEXT("  In range    %7.1f m    <= %6.1f m      %s\n"),
            Sample->DistanceCm / 100.f, Sample->RangeLimitCm / 100.f, PassFail(Sample->bInRange));
        Out += FString::Printf(TEXT("  On screen   %-9s                    %s\n"),
            Sample->bOnScreen ? TEXT("yes") : TEXT("no"), PassFail(Sample->bOnScreen));
        Out += FString::Printf(TEXT("  Centred     %7.1f deg  <= %6.1f deg    %s\n"),
            Sample->ThetaDeg, S.CentreConeDeg, PassFail(Sample->bCentred));
        Out += FString::Printf(TEXT("  Big enough  %7.1f deg  >= %6.1f deg    %s\n"),
            Sample->AlphaDeg, S.MinSizeDeg, PassFail(Sample->bBigEnough));
        Out += FString::Printf(TEXT("  Visible     %7.2f      >= %6.2f        %s\n"),
            Sample->VisibleShare, S.MinVisibleShare, PassFail(Sample->bVisible));
        Out += FString::Printf(TEXT("  Steady      %7.0f d/s  <= %6.0f d/s    %s\n"),
            Sample->TurnRateDegPerSec, S.MaxTurnRateDegPerSec, PassFail(Sample->bSteady));
    }

    return FText::FromString(Out);
}
