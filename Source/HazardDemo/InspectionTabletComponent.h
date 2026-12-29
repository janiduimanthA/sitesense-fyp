// InspectionTabletComponent.h
// Goes on the player character. The only way to flag a hazard: raise the tablet, frame, hold steady,
// capture, classify, file. Owns the flag records and their photos, the budget, the cooldown and the
// report. Evaluation of flags is step 6; this component only records what happened.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HazardDemoTypes.h"
#include "InspectionTabletComponent.generated.h"

class UCameraComponent;
class UCharacterMovementComponent;
class UHazardEvidenceComponent;
class UObservationComponent;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class UDemoSettingsSubsystem;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTabletRaised, bool, bRaised);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTabletFlagEvent, int32, Slot);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTabletCaptureRefused, const FString&, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnTabletReportSubmitted);

UCLASS(ClassGroup = (HazardDemo), meta = (BlueprintSpawnableComponent))
class HAZARDDEMO_API UInspectionTabletComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UInspectionTabletComponent();

    // ---- Setup ----

    /** Camera to zoom and capture from. Left empty, the first camera component on the owner is used. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tablet")
    TObjectPtr<UCameraComponent> Camera;

    /** Zoom factors the mouse wheel steps through while the tablet is up. The first is used on raising. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tablet")
    TArray<float> ZoomLevels = { 2.f, 4.f };

    /** Click the tablet button to raise and again to lower. Off: the tablet is up only while the button is held. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tablet")
    bool bToggleTablet = true;

    /** Walking speed multiplier while the tablet is up. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tablet", meta = (ClampMin = "0.05", ClampMax = "1"))
    float RaisedWalkSpeedScale = 0.4f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tablet", meta = (ClampMin = "64"))
    int32 PhotoWidth = 640;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tablet", meta = (ClampMin = "36"))
    int32 PhotoHeight = 360;

    // ---- Actions (bind these to input) ----

    /** Tablet button pressed: raises the tablet or, with bToggleTablet, lowers it when it is already up. */
    UFUNCTION(BlueprintCallable, Category = "Tablet")
    void RaiseTablet();

    /** Tablet button released: lowers the tablet, unless bToggleTablet keeps it up until the next press. */
    UFUNCTION(BlueprintCallable, Category = "Tablet")
    void LowerTablet();

    /** Puts the tablet up or down whatever the button mode (session reset, dev commands). */
    UFUNCTION(BlueprintCallable, Category = "Tablet")
    void SetTabletRaised(bool bUp);

    /** +1 zooms in a level, -1 zooms out. Only while the tablet is up. */
    UFUNCTION(BlueprintCallable, Category = "Tablet")
    void StepZoom(int32 Direction);

    /** Capture button pressed: start the steady hold, or refuse with a reason. */
    UFUNCTION(BlueprintCallable, Category = "Tablet")
    void BeginHold();

    /** Capture button released: cancels a hold that has not completed. */
    UFUNCTION(BlueprintCallable, Category = "Tablet")
    void EndHold();

    /**
     * Answers the pending flag's questions. Indexes follow GetHazardTypeChoices and GetConsequenceChoices.
     * Resolves the target station, files the flag and resumes sampling. False if nothing is pending or an index is invalid.
     */
    UFUNCTION(BlueprintCallable, Category = "Tablet")
    bool Classify(int32 TypeIndex, int32 ConsequenceIndex);

    /** Marks a filed flag deleted. Logged; the budget is not refunded. */
    UFUNCTION(BlueprintCallable, Category = "Tablet")
    bool DeleteFlag(int32 Slot);

    /** Locks the report. Step 6 evaluates it. False while a classification is pending. */
    UFUNCTION(BlueprintCallable, Category = "Tablet")
    bool SubmitReport();

    /** Tells the tablet a menu (e.g. "Report") has focus or not; sampling pauses while any menu is open. */
    UFUNCTION(BlueprintCallable, Category = "Tablet")
    void SetMenuOpen(FName Menu, bool bOpen);

    /** Clears every flag and its photo and resets the budget (session reset, step 7). */
    UFUNCTION(BlueprintCallable, Category = "Tablet")
    void ResetFlags();

    // ---- State ----

    UFUNCTION(BlueprintPure, Category = "Tablet")
    bool IsRaised() const { return bRaised; }

    UFUNCTION(BlueprintPure, Category = "Tablet")
    float GetZoomFactor() const;

    UFUNCTION(BlueprintPure, Category = "Tablet")
    bool IsHolding() const { return bHolding; }

    /** 0..1 progress of the steady hold. */
    UFUNCTION(BlueprintPure, Category = "Tablet")
    float GetHoldProgress() const;

    UFUNCTION(BlueprintPure, Category = "Tablet")
    float GetHoldStartTime() const { return HoldStartTime; }

    /** Seconds until another capture is allowed; 0 when ready. */
    UFUNCTION(BlueprintPure, Category = "Tablet")
    float GetCooldownRemaining() const;

    UFUNCTION(BlueprintPure, Category = "Tablet")
    float GetLastCaptureTime() const { return LastCaptureTime; }

    UFUNCTION(BlueprintPure, Category = "Tablet")
    int32 GetFlagsUsed() const { return FlagsUsed; }

    UFUNCTION(BlueprintPure, Category = "Tablet")
    int32 GetBudget() const;

    /** Slot of the flag waiting for classification, or -1. */
    UFUNCTION(BlueprintPure, Category = "Tablet")
    int32 GetPendingSlot() const { return PendingSlot; }

    UFUNCTION(BlueprintPure, Category = "Tablet")
    bool IsSubmitted() const { return bSubmitted; }

    /** The latest refusal and when it happened, for the on-screen message. */
    UFUNCTION(BlueprintPure, Category = "Tablet")
    FString GetLastRefusal(float& OutTime) const { OutTime = LastRefusalTime; return LastRefusal; }

    /** Look-input multiplier: 1 / zoom while the tablet is up, so aiming feels the same at every zoom. */
    UFUNCTION(BlueprintPure, Category = "Tablet")
    float GetLookScale() const;

    UFUNCTION(BlueprintCallable, Category = "Tablet")
    TArray<FFlagRecord> GetFlags() const { return Flags; }

    const TArray<FFlagRecord>& GetFlagsRef() const { return Flags; }

    UFUNCTION(BlueprintPure, Category = "Tablet")
    int32 GetFlagCount() const { return Flags.Num(); }

    UFUNCTION(BlueprintCallable, Category = "Tablet")
    bool GetFlag(int32 Slot, FFlagRecord& OutFlag) const;

    UFUNCTION(BlueprintPure, Category = "Tablet")
    UTextureRenderTarget2D* GetFlagPhoto(int32 Slot) const;

    /** "#2  00:41.6  Falling object / Head strike", with "(deleted)" when deleted. */
    UFUNCTION(BlueprintPure, Category = "Tablet")
    FText DescribeFlag(int32 Slot) const;

    /** Display names of the hazard types, in enum order: the classification panel's first list. */
    UFUNCTION(BlueprintPure, Category = "Tablet")
    static TArray<FText> GetHazardTypeChoices();

    /** Display names of the consequences, in enum order: the classification panel's second list. */
    UFUNCTION(BlueprintPure, Category = "Tablet")
    static TArray<FText> GetConsequenceChoices();

    /**
     * Framing of one station from a view: F = i * v * min(1, A / A*) * centring.
     * Used at capture and, live, by the overlay's framing cards. EvidenceSec and bCandidate are left for the caller.
     */
    static FFramingTerms ComputeFraming(const UObject* WorldContextObject, const UHazardEvidenceComponent* Station,
        const FVector& ViewLocation, const FQuat& ViewRotation, double TanHalfHorizontalFov, double AspectRatio,
        float TargetFrameShare, const AActor* IgnoredActor);

    // ---- Events ----

    UPROPERTY(BlueprintAssignable, Category = "Tablet")
    FOnTabletRaised OnTabletRaised;

    /** A photo was taken; open the classification panel for this slot. */
    UPROPERTY(BlueprintAssignable, Category = "Tablet")
    FOnTabletFlagEvent OnCaptureTaken;

    /** A flag was classified and filed; refresh the report. */
    UPROPERTY(BlueprintAssignable, Category = "Tablet")
    FOnTabletFlagEvent OnFlagFiled;

    UPROPERTY(BlueprintAssignable, Category = "Tablet")
    FOnTabletFlagEvent OnFlagDeleted;

    UPROPERTY(BlueprintAssignable, Category = "Tablet")
    FOnTabletCaptureRefused OnCaptureRefused;

    UPROPERTY(BlueprintAssignable, Category = "Tablet")
    FOnTabletReportSubmitted OnReportSubmitted;

protected:
    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
    void TakeCapture();
    void ApplyZoom();
    void Refuse(const FString& Reason);
    void Log(EDemoLogCategory Category, const FString& Message) const;
    UDemoSettingsSubsystem* GetDemo() const;
    float Now() const;
    double ViewportAspect() const;

    bool bRaised = false;

    void Raise();
    void Lower();
    int32 ZoomIndex = 0;
    float BaseFov = 90.f;
    float BaseWalkSpeed = 0.f;

    bool bHolding = false;
    float HoldStartTime = 0.f;
    float HoldElapsed = 0.f;
    float LastHoldResetLogTime = -1000.f;

    float LastCaptureTime = -1000.f;
    int32 FlagsUsed = 0;
    int32 PendingSlot = -1;
    bool bSubmitted = false;

    FString LastRefusal;
    float LastRefusalTime = -1000.f;

    FQuat PreviousCameraQuat = FQuat::Identity;
    bool bHasPreviousQuat = false;
    float CurrentTurnRate = 0.f;

    /** A UPROPERTY so the photos (render targets) are kept alive by the garbage collector. */
    UPROPERTY(Transient)
    TArray<FFlagRecord> Flags;

    UPROPERTY(Transient)
    TObjectPtr<USceneCaptureComponent2D> PhotoCapture;

    TWeakObjectPtr<UObservationComponent> Observation;
    TWeakObjectPtr<UCharacterMovementComponent> Movement;
};
