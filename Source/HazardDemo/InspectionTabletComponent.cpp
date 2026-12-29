// InspectionTabletComponent.cpp

#include "InspectionTabletComponent.h"
#include "DemoSettingsSubsystem.h"
#include "HazardEvidenceComponent.h"
#include "HazardSightLibrary.h"
#include "ObservationComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/KismetRenderingLibrary.h"

namespace
{
    // Not called Deg: unity builds merge this file with the overlay, whose local Deg would then hide it (C4459).
    const TCHAR* const TabletDegreeSign = TEXT("°");
}

UInspectionTabletComponent::UInspectionTabletComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

UDemoSettingsSubsystem* UInspectionTabletComponent::GetDemo() const
{
    UWorld* World = GetWorld();
    return World ? World->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
}

float UInspectionTabletComponent::Now() const
{
    const UWorld* World = GetWorld();
    return World ? World->GetTimeSeconds() : 0.f;
}

double UInspectionTabletComponent::ViewportAspect() const
{
    if (GEngine && GEngine->GameViewport)
    {
        FVector2D Size;
        GEngine->GameViewport->GetViewportSize(Size);
        if (Size.Y > 0.0)
        {
            return Size.X / Size.Y;
        }
    }
    return 16.0 / 9.0;
}

void UInspectionTabletComponent::Log(EDemoLogCategory Category, const FString& Message) const
{
    if (UDemoSettingsSubsystem* Demo = GetDemo())
    {
        Demo->AddLog(Category, Message);
    }
}

// ---------------------------------------------------------------------------
// Setup and tick
// ---------------------------------------------------------------------------

void UInspectionTabletComponent::BeginPlay()
{
    Super::BeginPlay();

    AActor* Owner = GetOwner();
    if (!Owner)
    {
        return;
    }

    if (!Camera)
    {
        Camera = Owner->FindComponentByClass<UCameraComponent>();
    }
    Observation = Owner->FindComponentByClass<UObservationComponent>();
    if (ACharacter* Character = Cast<ACharacter>(Owner))
    {
        Movement = Character->GetCharacterMovement();
    }

    if (Camera)
    {
        BaseFov = Camera->FieldOfView;
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("InspectionTabletComponent on %s found no camera."), *GetNameSafe(Owner));
    }
    if (Movement.IsValid())
    {
        BaseWalkSpeed = Movement->MaxWalkSpeed;
    }

    // The photo camera: renders only when a capture is taken.
    PhotoCapture = NewObject<USceneCaptureComponent2D>(Owner, TEXT("TabletPhotoCapture"));
    PhotoCapture->bCaptureEveryFrame = false;
    PhotoCapture->bCaptureOnMovement = false;
    PhotoCapture->bAlwaysPersistRenderingState = true;
    PhotoCapture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
    PhotoCapture->SetupAttachment(Camera ? static_cast<USceneComponent*>(Camera.Get()) : Owner->GetRootComponent());
    PhotoCapture->RegisterComponent();
    PhotoCapture->HideActorComponents(Owner); // the photo shows the scene, not the player's own body
}

void UInspectionTabletComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    if (!Camera || DeltaTime <= 0.f)
    {
        return;
    }

    // Turn rate this frame, measured the same way as the observation component.
    const FQuat CurrentQuat = Camera->GetComponentQuat();
    CurrentTurnRate = bHasPreviousQuat
        ? FMath::RadiansToDegrees(static_cast<float>(CurrentQuat.AngularDistance(PreviousCameraQuat))) / DeltaTime
        : 0.f;
    PreviousCameraQuat = CurrentQuat;
    bHasPreviousQuat = true;

    if (!bHolding)
    {
        return;
    }

    const UDemoSettingsSubsystem* Demo = GetDemo();
    if (!Demo)
    {
        return;
    }
    const FDetectionSettings S = Demo->GetSettings();
    const float T = Now();

    // Turning too fast resets the hold, and with it the point evidence is counted up to.
    if (CurrentTurnRate > S.MaxTurnRateDegPerSec)
    {
        if (HoldElapsed > 0.f && T - LastHoldResetLogTime > 0.5f)
        {
            Log(EDemoLogCategory::Tablet, FString::Printf(TEXT("Hold reset: turning %.0f%s/s > %.0f%s/s"),
                CurrentTurnRate, TabletDegreeSign, S.MaxTurnRateDegPerSec, TabletDegreeSign));
            LastHoldResetLogTime = T;
        }
        HoldElapsed = 0.f;
        HoldStartTime = T;
        return;
    }

    HoldElapsed += DeltaTime;
    if (HoldElapsed >= S.CaptureHoldSec)
    {
        bHolding = false;
        TakeCapture();
    }
}

// ---------------------------------------------------------------------------
// Raise, lower, zoom
// ---------------------------------------------------------------------------

float UInspectionTabletComponent::GetZoomFactor() const
{
    if (bRaised && ZoomLevels.IsValidIndex(ZoomIndex))
    {
        return FMath::Max(ZoomLevels[ZoomIndex], 1.f);
    }
    return 1.f;
}

float UInspectionTabletComponent::GetLookScale() const
{
    return 1.f / GetZoomFactor();
}

void UInspectionTabletComponent::ApplyZoom()
{
    if (!Camera)
    {
        return;
    }

    // A zoom of z narrows the field of view so that tan(FOV / 2) shrinks by z.
    const double HalfBase = FMath::DegreesToRadians(static_cast<double>(BaseFov) * 0.5);
    const double Fov = 2.0 * FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(HalfBase) / GetZoomFactor()));
    Camera->SetFieldOfView(static_cast<float>(Fov));
}

void UInspectionTabletComponent::RaiseTablet()
{
    SetTabletRaised(!(bToggleTablet && bRaised));
}

void UInspectionTabletComponent::LowerTablet()
{
    if (!bToggleTablet)
    {
        SetTabletRaised(false);
    }
}

void UInspectionTabletComponent::SetTabletRaised(bool bUp)
{
    if (bUp == bRaised)
    {
        return;
    }
    if (bUp)
    {
        Raise();
    }
    else
    {
        Lower();
    }
}

void UInspectionTabletComponent::Raise()
{
    bRaised = true;
    ZoomIndex = 0;
    ApplyZoom();

    if (Movement.IsValid())
    {
        Movement->MaxWalkSpeed = BaseWalkSpeed * RaisedWalkSpeedScale;
    }
    if (UObservationComponent* Obs = Observation.Get())
    {
        Obs->bTabletUp = true;
    }

    Log(EDemoLogCategory::Tablet, FString::Printf(TEXT("Tablet raised (%.0fx)"), GetZoomFactor()));
    OnTabletRaised.Broadcast(true);
}

void UInspectionTabletComponent::Lower()
{
    if (bHolding)
    {
        bHolding = false;
        Log(EDemoLogCategory::Tablet, TEXT("Hold cancelled: tablet lowered"));
    }

    bRaised = false;
    if (Camera)
    {
        Camera->SetFieldOfView(BaseFov);
    }
    if (Movement.IsValid())
    {
        Movement->MaxWalkSpeed = BaseWalkSpeed;
    }
    if (UObservationComponent* Obs = Observation.Get())
    {
        Obs->bTabletUp = false;
    }

    Log(EDemoLogCategory::Tablet, TEXT("Tablet lowered"));
    OnTabletRaised.Broadcast(false);
}

void UInspectionTabletComponent::StepZoom(int32 Direction)
{
    if (!bRaised || ZoomLevels.Num() == 0 || Direction == 0)
    {
        return;
    }

    const int32 NewIndex = FMath::Clamp(ZoomIndex + FMath::Sign(Direction), 0, ZoomLevels.Num() - 1);
    if (NewIndex != ZoomIndex)
    {
        ZoomIndex = NewIndex;
        ApplyZoom();
        Log(EDemoLogCategory::Tablet, FString::Printf(TEXT("Zoom %.0fx"), GetZoomFactor()));
    }
}

// ---------------------------------------------------------------------------
// Hold and capture
// ---------------------------------------------------------------------------

int32 UInspectionTabletComponent::GetBudget() const
{
    const UDemoSettingsSubsystem* Demo = GetDemo();
    return Demo ? Demo->GetSettings().FlagBudget : 4;
}

float UInspectionTabletComponent::GetCooldownRemaining() const
{
    const UDemoSettingsSubsystem* Demo = GetDemo();
    const float Cooldown = Demo ? Demo->GetSettings().CooldownSec : 2.f;
    return FMath::Max(0.f, Cooldown - (Now() - LastCaptureTime));
}

float UInspectionTabletComponent::GetHoldProgress() const
{
    if (!bHolding)
    {
        return 0.f;
    }
    const UDemoSettingsSubsystem* Demo = GetDemo();
    const float Hold = Demo ? Demo->GetSettings().CaptureHoldSec : 0.5f;
    return FMath::Clamp(HoldElapsed / FMath::Max(Hold, 0.01f), 0.f, 1.f);
}

void UInspectionTabletComponent::Refuse(const FString& Reason)
{
    LastRefusal = Reason;
    LastRefusalTime = Now();
    Log(EDemoLogCategory::Tablet, FString::Printf(TEXT("Capture refused: %s"), *Reason));
    OnCaptureRefused.Broadcast(Reason);
}

void UInspectionTabletComponent::BeginHold()
{
    if (!bRaised)
    {
        Refuse(TEXT("raise the tablet first (right mouse)"));
        return;
    }
    if (bSubmitted)
    {
        Refuse(TEXT("the report has been submitted"));
        return;
    }
    if (PendingSlot >= 0)
    {
        Refuse(TEXT("classify the last photo first"));
        return;
    }
    if (FlagsUsed >= GetBudget())
    {
        Refuse(FString::Printf(TEXT("flag budget used (%d / %d)"), FlagsUsed, GetBudget()));
        return;
    }
    const float Cooldown = GetCooldownRemaining();
    if (Cooldown > 0.f)
    {
        Refuse(FString::Printf(TEXT("cooldown, %.1f s left"), Cooldown));
        return;
    }

    bHolding = true;
    HoldStartTime = Now();
    HoldElapsed = 0.f;
    Log(EDemoLogCategory::Tablet, TEXT("Hold started"));
}

void UInspectionTabletComponent::EndHold()
{
    if (!bHolding)
    {
        return;
    }

    bHolding = false;
    const UDemoSettingsSubsystem* Demo = GetDemo();
    const float Hold = Demo ? Demo->GetSettings().CaptureHoldSec : 0.5f;
    Log(EDemoLogCategory::Tablet, FString::Printf(TEXT("Hold released early at %.2f s of %.2f s"), HoldElapsed, Hold));
}

FFramingTerms UInspectionTabletComponent::ComputeFraming(const UObject* WorldContextObject, const UHazardEvidenceComponent* Station,
    const FVector& ViewLocation, const FQuat& ViewRotation, double TanHalfHorizontalFov, double AspectRatio,
    float TargetFrameShare, const AActor* IgnoredActor)
{
    FFramingTerms Terms;
    if (!Station)
    {
        return Terms;
    }
    Terms.StationId = Station->StationId;

    auto Project = [&](const FVector& Point, FVector2D& OutUV)
    {
        return UHazardSightLibrary::ProjectToViewport01(ViewLocation, ViewRotation, TanHalfHorizontalFov, AspectRatio, Point, OutUV);
    };
    auto InsideFrame = [](const FVector2D& UV)
    {
        return UV.X >= 0.0 && UV.X <= 1.0 && UV.Y >= 0.0 && UV.Y <= 1.0;
    };

    // i: share of the sample points inside the photo.
    TArray<FVector> Points;
    Station->GetSamplePoints(Points);
    int32 Inside = 0;
    for (const FVector& Point : Points)
    {
        FVector2D UV;
        if (Project(Point, UV) && InsideFrame(UV))
        {
            ++Inside;
        }
    }
    Terms.InFrame = Points.Num() > 0 ? static_cast<float>(Inside) / Points.Num() : 0.f;

    // v: the same line-of-sight rule as the observation check.
    Terms.Visible = UHazardSightLibrary::TraceStation(WorldContextObject, Station, ViewLocation, IgnoredActor, /*bDrawDebug=*/ false).VisibleShare;

    // A: the projected box rectangle, clipped to the photo. In 0..1 coordinates its area is already a share.
    TArray<FVector> Corners;
    Station->GetCorners(Corners);
    FVector2D Min(TNumericLimits<double>::Max());
    FVector2D Max(-TNumericLimits<double>::Max());
    bool bAnyInFront = false;
    for (const FVector& Corner : Corners)
    {
        FVector2D UV;
        if (Project(Corner, UV))
        {
            bAnyInFront = true;
            Min = Min.ComponentMin(UV);
            Max = Max.ComponentMax(UV);
        }
    }
    if (bAnyInFront)
    {
        const double Width = FMath::Clamp(Max.X, 0.0, 1.0) - FMath::Clamp(Min.X, 0.0, 1.0);
        const double Height = FMath::Clamp(Max.Y, 0.0, 1.0) - FMath::Clamp(Min.Y, 0.0, 1.0);
        Terms.AreaShare = static_cast<float>(FMath::Max(0.0, Width) * FMath::Max(0.0, Height));
    }
    Terms.SizeTerm = TargetFrameShare > 0.f ? FMath::Min(1.f, Terms.AreaShare / TargetFrameShare) : 1.f;

    // Centring: distance from the box centre to the photo centre, against half the photo diagonal (in pixel proportions).
    FVector2D CentreUV;
    if (Project(Station->GetComponentLocation(), CentreUV))
    {
        const double Dx = (CentreUV.X - 0.5) * AspectRatio;
        const double Dy = CentreUV.Y - 0.5;
        const double HalfDiagonal = 0.5 * FMath::Sqrt(AspectRatio * AspectRatio + 1.0);
        Terms.Centring = static_cast<float>(FMath::Clamp(1.0 - FMath::Sqrt(Dx * Dx + Dy * Dy) / HalfDiagonal, 0.0, 1.0));
    }

    Terms.Score = Terms.InFrame * Terms.Visible * Terms.SizeTerm * Terms.Centring;
    return Terms;
}

void UInspectionTabletComponent::TakeCapture()
{
    UDemoSettingsSubsystem* Demo = GetDemo();
    if (!Demo || !Camera)
    {
        return;
    }

    const FDetectionSettings S = Demo->GetSettings();
    const float T = Now();

    FFlagRecord Flag;
    Flag.Number = Flags.Num() + 1;
    Flag.Time = T;
    Flag.HoldStartTime = HoldStartTime;
    Flag.CameraLocation = Camera->GetComponentLocation();
    Flag.CameraRotation = Camera->GetComponentRotation();
    Flag.FieldOfView = Camera->FieldOfView;
    Flag.ZoomFactor = GetZoomFactor();

    const FQuat ViewRotation = Camera->GetComponentQuat();
    const double TanH = FMath::Tan(FMath::DegreesToRadians(static_cast<double>(Camera->FieldOfView) * 0.5));
    const double Aspect = ViewportAspect();
    const UObservationComponent* Obs = Observation.Get();

    // Score the framing of every station, and record the evidence each had before the hold began.
    FString Summary;
    for (const UHazardEvidenceComponent* Station : Demo->GetStations())
    {
        FFramingTerms Terms = ComputeFraming(this, Station, Flag.CameraLocation, ViewRotation, TanH, Aspect, S.TargetFrameShare, GetOwner());
        Terms.bCandidate = Terms.Score >= S.FramingMin;

        if (Obs)
        {
            if (const FEpisodeTracker* Tracker = Obs->FindTracker(Station->StationId))
            {
                Terms.EvidenceSec = Tracker->GetAttendedSecBefore(HoldStartTime, S.EpisodeMinSec);
            }
        }

        Summary += FString::Printf(TEXT("  %s F %.2f%s, evidence %.1f s;"), *Terms.StationId.ToString(), Terms.Score,
            Terms.bCandidate ? TEXT(" (candidate)") : TEXT(""), Terms.EvidenceSec);
        Flag.Framing.Add(Terms);
    }

    // The photo, into a render target of its own so earlier photos are never overwritten.
    Flag.Photo = UKismetRenderingLibrary::CreateRenderTarget2D(this, PhotoWidth, PhotoHeight, RTF_RGBA8);
    if (PhotoCapture && Flag.Photo)
    {
        PhotoCapture->TextureTarget = Flag.Photo;
        PhotoCapture->FOVAngle = Camera->FieldOfView;
        PhotoCapture->SetWorldLocationAndRotation(Flag.CameraLocation, ViewRotation);
        PhotoCapture->CaptureScene();
    }

    Flags.Add(Flag);
    ++FlagsUsed;
    LastCaptureTime = T;
    PendingSlot = Flags.Num() - 1;

    Log(EDemoLogCategory::Flag, FString::Printf(TEXT("Flag %d captured at %.0fx (%d / %d used):%s"),
        Flag.Number, Flag.ZoomFactor, FlagsUsed, GetBudget(), *Summary));

    SetMenuOpen(TEXT("Classify"), true);
    OnCaptureTaken.Broadcast(PendingSlot);
}

// ---------------------------------------------------------------------------
// Classify, delete, submit
// ---------------------------------------------------------------------------

TArray<FText> UInspectionTabletComponent::GetHazardTypeChoices()
{
    TArray<FText> Out;
    const UEnum* Enum = StaticEnum<EHazardType>();
    for (int32 Index = 0; Index < Enum->NumEnums() - 1; ++Index) // the last entry is the hidden _MAX
    {
        Out.Add(Enum->GetDisplayNameTextByIndex(Index));
    }
    return Out;
}

TArray<FText> UInspectionTabletComponent::GetConsequenceChoices()
{
    TArray<FText> Out;
    const UEnum* Enum = StaticEnum<EHazardConsequence>();
    for (int32 Index = 0; Index < Enum->NumEnums() - 1; ++Index)
    {
        Out.Add(Enum->GetDisplayNameTextByIndex(Index));
    }
    return Out;
}

bool UInspectionTabletComponent::Classify(int32 TypeIndex, int32 ConsequenceIndex)
{
    if (!Flags.IsValidIndex(PendingSlot))
    {
        return false;
    }

    const UEnum* TypeEnum = StaticEnum<EHazardType>();
    const UEnum* ConsequenceEnum = StaticEnum<EHazardConsequence>();
    if (TypeIndex < 0 || TypeIndex >= TypeEnum->NumEnums() - 1 || ConsequenceIndex < 0 || ConsequenceIndex >= ConsequenceEnum->NumEnums() - 1)
    {
        return false;
    }

    FFlagRecord& Flag = Flags[PendingSlot];
    Flag.ChosenType = static_cast<EHazardType>(TypeEnum->GetValueByIndex(TypeIndex));
    Flag.ChosenConsequence = static_cast<EHazardConsequence>(ConsequenceEnum->GetValueByIndex(ConsequenceIndex));
    Flag.bClassified = true;

    // Resolve the target: the best candidate whose true type matches the answer, otherwise the best candidate.
    const UDemoSettingsSubsystem* Demo = GetDemo();
    auto FindStation = [Demo](FName Id) -> const UHazardEvidenceComponent*
    {
        if (Demo)
        {
            for (const UHazardEvidenceComponent* Station : Demo->GetStations())
            {
                if (Station->StationId == Id)
                {
                    return Station;
                }
            }
        }
        return nullptr;
    };

    const FFramingTerms* Best = nullptr;
    const FFramingTerms* BestMatching = nullptr;
    int32 Candidates = 0;
    for (const FFramingTerms& Terms : Flag.Framing)
    {
        if (!Terms.bCandidate)
        {
            continue;
        }
        ++Candidates;
        if (!Best || Terms.Score > Best->Score)
        {
            Best = &Terms;
        }
        const UHazardEvidenceComponent* Station = FindStation(Terms.StationId);
        if (Station && Station->TrueType == Flag.ChosenType && (!BestMatching || Terms.Score > BestMatching->Score))
        {
            BestMatching = &Terms;
        }
    }

    const FFramingTerms* Target = BestMatching ? BestMatching : Best;
    Flag.TargetStation = Target ? Target->StationId : NAME_None;
    Flag.bAmbiguous = Candidates > 1;

    FString Outcome;
    if (!Target)
    {
        Outcome = TEXT("no station framed well enough (unframed flag)");
    }
    else
    {
        Outcome = FString::Printf(TEXT("target %s (F %.2f)"), *Target->StationId.ToString(), Target->Score);
        if (Flag.bAmbiguous)
        {
            Outcome += BestMatching ? TEXT(", ambiguous: chosen by type match") : TEXT(", ambiguous: chosen by highest F");
        }
    }

    Log(EDemoLogCategory::Flag, FString::Printf(TEXT("Flag %d classified: %s / %s -> %s"), Flag.Number,
        *UEnum::GetDisplayValueAsText(Flag.ChosenType).ToString(),
        *UEnum::GetDisplayValueAsText(Flag.ChosenConsequence).ToString(), *Outcome));

    const int32 FiledSlot = PendingSlot;
    PendingSlot = -1;
    SetMenuOpen(TEXT("Classify"), false);
    OnFlagFiled.Broadcast(FiledSlot);
    return true;
}

bool UInspectionTabletComponent::DeleteFlag(int32 Slot)
{
    if (bSubmitted || !Flags.IsValidIndex(Slot) || Slot == PendingSlot || Flags[Slot].bDeleted)
    {
        return false;
    }

    FFlagRecord& Flag = Flags[Slot];
    Flag.bDeleted = true;
    Flag.DeletedTime = Now();

    Log(EDemoLogCategory::Flag, FString::Printf(TEXT("Flag %d deleted (budget not refunded: %d / %d used)"),
        Flag.Number, FlagsUsed, GetBudget()));
    OnFlagDeleted.Broadcast(Slot);
    return true;
}

bool UInspectionTabletComponent::SubmitReport()
{
    if (bSubmitted || PendingSlot >= 0)
    {
        return false;
    }

    if (bHolding)
    {
        bHolding = false;
    }
    bSubmitted = true;

    int32 Deleted = 0;
    for (const FFlagRecord& Flag : Flags)
    {
        Deleted += Flag.bDeleted ? 1 : 0;
    }

    Log(EDemoLogCategory::Flag, FString::Printf(TEXT("Report submitted: %d flags filed, %d deleted"), Flags.Num() - Deleted, Deleted));
    OnReportSubmitted.Broadcast();
    return true;
}

void UInspectionTabletComponent::SetMenuOpen(FName Menu, bool bOpen)
{
    if (bOpen && bHolding)
    {
        bHolding = false;
        Log(EDemoLogCategory::Tablet, TEXT("Hold cancelled: menu opened"));
    }
    if (UObservationComponent* Obs = Observation.Get())
    {
        Obs->SetPauseReason(Menu, bOpen);
    }
}

void UInspectionTabletComponent::ResetFlags()
{
    if (PendingSlot >= 0)
    {
        SetMenuOpen(TEXT("Classify"), false);
    }

    Flags.Reset();
    FlagsUsed = 0;
    PendingSlot = -1;
    bSubmitted = false;
    bHolding = false;
    LastCaptureTime = -1000.f;
    Log(EDemoLogCategory::Session, TEXT("Flags and report cleared"));
}

// ---------------------------------------------------------------------------
// Reading flags
// ---------------------------------------------------------------------------

bool UInspectionTabletComponent::GetFlag(int32 Slot, FFlagRecord& OutFlag) const
{
    if (Flags.IsValidIndex(Slot))
    {
        OutFlag = Flags[Slot];
        return true;
    }
    return false;
}

UTextureRenderTarget2D* UInspectionTabletComponent::GetFlagPhoto(int32 Slot) const
{
    return Flags.IsValidIndex(Slot) ? Flags[Slot].Photo.Get() : nullptr;
}

FText UInspectionTabletComponent::DescribeFlag(int32 Slot) const
{
    if (!Flags.IsValidIndex(Slot))
    {
        return FText::GetEmpty();
    }

    const FFlagRecord& Flag = Flags[Slot];
    FString Answer = Flag.bClassified
        ? FString::Printf(TEXT("%s / %s"), *UEnum::GetDisplayValueAsText(Flag.ChosenType).ToString(),
            *UEnum::GetDisplayValueAsText(Flag.ChosenConsequence).ToString())
        : FString(TEXT("awaiting classification"));

    return FText::FromString(FString::Printf(TEXT("#%d  %s  %s%s"), Flag.Number,
        *UDemoSettingsSubsystem::FormatClock(Flag.Time), *Answer, Flag.bDeleted ? TEXT("  (deleted)") : TEXT("")));
}
