// ScoringComponent.cpp

#include "ScoringComponent.h"
#include "DemoSettingsSubsystem.h"
#include "DetectionEvaluator.h"
#include "MLGraderComponent.h"
#include "HazardEvidenceComponent.h"
#include "InspectionTabletComponent.h"
#include "ObservationComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

UScoringComponent::UScoringComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

UDemoSettingsSubsystem* UScoringComponent::GetDemo() const
{
    UWorld* World = GetWorld();
    return World ? World->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
}

void UScoringComponent::BeginPlay()
{
    Super::BeginPlay();

    if (AActor* Owner = GetOwner())
    {
        Observation = Owner->FindComponentByClass<UObservationComponent>();
        Tablet = Owner->FindComponentByClass<UInspectionTabletComponent>();
    }

    if (UInspectionTabletComponent* T = Tablet.Get())
    {
        T->OnCaptureTaken.AddDynamic(this, &UScoringComponent::HandleCaptureTaken);
        T->OnFlagFiled.AddDynamic(this, &UScoringComponent::HandleFlagFiled);
        T->OnFlagDeleted.AddDynamic(this, &UScoringComponent::HandleFlagDeleted);
        T->OnReportSubmitted.AddDynamic(this, &UScoringComponent::HandleReportSubmitted);
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("ScoringComponent on %s found no Inspection Tablet component."), *GetNameSafe(GetOwner()));
    }
}

// ---------------------------------------------------------------------------
// Running the evaluator
// ---------------------------------------------------------------------------

TArray<FStationTruth> UScoringComponent::CollectTruth() const
{
    TArray<FStationTruth> Out;
    if (const UDemoSettingsSubsystem* Demo = GetDemo())
    {
        for (const UHazardEvidenceComponent* Station : Demo->GetStations())
        {
            FStationTruth Truth;
            Truth.StationId = Station->StationId;
            Truth.Variant = Station->Variant;
            Truth.TrueType = Station->TrueType;
            Truth.TrueConsequence = Station->TrueConsequence;
            Out.Add(Truth);
        }
    }
    return Out;
}

FEvaluationResult UScoringComponent::EvaluateNow() const
{
    const UDemoSettingsSubsystem* Demo = GetDemo();
    const UObservationComponent* Obs = Observation.Get();
    const UInspectionTabletComponent* T = Tablet.Get();
    if (!Demo || !Obs || !T)
    {
        return FEvaluationResult();
    }

    const UWorld* World = GetWorld();
    return FDetectionEvaluator::Evaluate(Demo->GetSettings(), Obs->GetHistory(), T->GetFlagsRef(), CollectTruth(),
        bPracticeMode, World ? World->GetTimeSeconds() : 0.f);
}

void UScoringComponent::RunLive(int32 Slot, bool bAnnounceVerdict)
{
    if (bHasFinal)
    {
        return; // the submitted result stands
    }

    LiveResult = EvaluateNow();
    bHasLive = true;
    UDemoSettingsSubsystem* Demo = GetDemo();

    if (bLivePatternCheck && Demo)
    {
        if (LiveResult.Pattern.bRaised && !bLivePatternWasRaised)
        {
            Demo->AddLog(EDemoLogCategory::Pattern, FString::Printf(TEXT("Live check: %s"), *LiveResult.Pattern.Description));
        }
        bLivePatternWasRaised = LiveResult.Pattern.bRaised;
    }

    if (bAnnounceVerdict && bPracticeMode && Demo)
    {
        if (const FFlagResult* Result = FindFlagResult(Slot))
        {
            Demo->AddLog(EDemoLogCategory::Eval, FString::Printf(TEXT("Practice verdict, flag %d: %s"), Result->Number, *Result->Summary));
            OnPracticeVerdict.Broadcast(Slot);
        }
    }
}

void UScoringComponent::HandleCaptureTaken(int32 Slot)
{
    RunLive(Slot, false);
}

void UScoringComponent::HandleFlagFiled(int32 Slot)
{
    RunLive(Slot, true);
}

void UScoringComponent::HandleFlagDeleted(int32 Slot)
{
    RunLive(Slot, false);
}

void UScoringComponent::HandleReportSubmitted()
{
    FinalResult = EvaluateNow();
    bHasFinal = true;
    LogEvaluation(FinalResult);
    OnReportEvaluated.Broadcast();
}

void UScoringComponent::LogEvaluation(const FEvaluationResult& R) const
{
    UDemoSettingsSubsystem* Demo = GetDemo();
    if (!Demo)
    {
        return;
    }

    Demo->AddLog(EDemoLogCategory::Eval, FString::Printf(TEXT("Evaluated with rule %s, %s%s"),
        *R.RuleVersion, *R.SettingsLabel, R.bPractice ? TEXT(" (practice)") : TEXT("")));

    for (const FFlagResult& Flag : R.Flags)
    {
        Demo->AddLog(EDemoLogCategory::Eval, FString::Printf(TEXT("Flag %d: %s"), Flag.Number, *Flag.Summary));
    }
    for (const FStationResult& Station : R.Stations)
    {
        Demo->AddLog(EDemoLogCategory::Eval, Station.Reason);
    }

    Demo->AddLog(EDemoLogCategory::Eval, FString::Printf(TEXT("Grade %.1f of %.1f; d' %.2f, c %.2f (illustration only); coverage %.0f%%"),
        R.Grade, R.MaxGrade, R.DPrime, R.Criterion, R.SearchCoverage * 100.f));

    if (R.Pattern.bRaised)
    {
        Demo->AddLog(EDemoLogCategory::Pattern, FString::Printf(TEXT("Raised: %s. Grade unchanged; marked for instructor review."), *R.Pattern.Description));
    }
}

void UScoringComponent::SetPracticeMode(bool bOn)
{
    if (bOn == bPracticeMode)
    {
        return;
    }
    bPracticeMode = bOn;
    if (UDemoSettingsSubsystem* Demo = GetDemo())
    {
        Demo->AddLog(EDemoLogCategory::Session, bOn ? TEXT("Practice mode on: verdicts shown at once, results labelled practice")
            : TEXT("Practice mode off"));
    }
}

void UScoringComponent::ClearResults()
{
    FinalResult = FEvaluationResult();
    LiveResult = FEvaluationResult();
    bHasFinal = false;
    bHasLive = false;
    bLivePatternWasRaised = false;
}

// ---------------------------------------------------------------------------
// Reading results
// ---------------------------------------------------------------------------

const FEvaluationResult* UScoringComponent::GetLatestResult() const
{
    if (bHasFinal)
    {
        return &FinalResult;
    }
    return bHasLive ? &LiveResult : nullptr;
}

const FFlagResult* UScoringComponent::FindFlagResult(int32 Slot) const
{
    const FEvaluationResult* Result = GetLatestResult();
    if (!Result)
    {
        return nullptr;
    }
    const int32 Number = Slot + 1;
    for (const FFlagResult& Flag : Result->Flags)
    {
        if (Flag.Number == Number)
        {
            return &Flag;
        }
    }
    return nullptr;
}

bool UScoringComponent::GetFlagResult(int32 Slot, FFlagResult& OutResult) const
{
    if (const FFlagResult* Result = FindFlagResult(Slot))
    {
        OutResult = *Result;
        return true;
    }
    return false;
}

FText UScoringComponent::GetVerdictText(int32 Slot) const
{
    // Students see verdicts only in practice mode, or once the report is submitted.
    if (!bHasFinal && !bPracticeMode)
    {
        return FText::GetEmpty();
    }
    const FFlagResult* Result = FindFlagResult(Slot);
    if (!Result || Result->Outcome == EFlagOutcome::Pending)
    {
        return FText::GetEmpty();
    }
    return FText::FromString(FDetectionEvaluator::OutcomeName(Result->Outcome).ToUpper() + (Result->bDuplicate ? TEXT(" (duplicate)") : TEXT("")));
}

FLinearColor UScoringComponent::GetVerdictColour(int32 Slot) const
{
    const FFlagResult* Result = FindFlagResult(Slot);
    return Result ? OutcomeColour(Result->Outcome) : FLinearColor::White;
}

FText UScoringComponent::GetFlagSummaryText(int32 Slot) const
{
    const FFlagResult* Result = FindFlagResult(Slot);
    return Result ? FText::FromString(Result->Summary) : FText::GetEmpty();
}

FText UScoringComponent::GetFlagChainText(int32 Slot) const
{
    const FFlagResult* Result = FindFlagResult(Slot);
    return Result ? FText::FromString(FDetectionEvaluator::FormatFlagChain(*Result)) : FText::GetEmpty();
}

FText UScoringComponent::GetHeaderText() const
{
    const FEvaluationResult* R = GetLatestResult();
    if (!R)
    {
        return FText::GetEmpty();
    }
    return FText::FromString(FString::Printf(TEXT("Rule %s   %s   evaluated at %s%s"), *R->RuleVersion, *R->SettingsLabel,
        *FDetectionEvaluator::Clock(R->EvaluatedAt), R->bPractice ? TEXT("   PRACTICE (not research data)") : TEXT("")));
}

FText UScoringComponent::GetStationsText() const
{
    const FEvaluationResult* R = GetLatestResult();
    return R ? FText::FromString(FDetectionEvaluator::FormatStations(*R)) : FText::GetEmpty();
}

FText UScoringComponent::GetMeasuresText() const
{
    const FEvaluationResult* R = GetLatestResult();
    if (!R)
    {
        return FText::GetEmpty();
    }

    FString Out = FDetectionEvaluator::FormatMeasures(*R);
    // The ML grade, when one was asked for, goes under the rule grade.
    const UMLGraderComponent* Grader = GetOwner() ? GetOwner()->FindComponentByClass<UMLGraderComponent>() : nullptr;
    const FString MLLine = Grader ? Grader->GetStatusLine() : FString();
    if (!MLLine.IsEmpty())
    {
        Out.TrimEndInline();
        Out += TEXT("\n") + MLLine;
    }
    return FText::FromString(Out);
}

FText UScoringComponent::GetPatternText() const
{
    const FEvaluationResult* R = GetLatestResult();
    return R ? FText::FromString(FDetectionEvaluator::FormatPattern(*R)) : FText::GetEmpty();
}

bool UScoringComponent::IsPatternRaised() const
{
    const FEvaluationResult* R = GetLatestResult();
    return R && R->Pattern.bRaised;
}

FLinearColor UScoringComponent::OutcomeColour(EFlagOutcome Outcome)
{
    switch (Outcome)
    {
    case EFlagOutcome::VerifiedHit:      return FLinearColor(0.10f, 0.85f, 0.30f);
    case EFlagOutcome::MisclassifiedHit: return FLinearColor(1.00f, 0.65f, 0.05f);
    case EFlagOutcome::UnsupportedHit:   return FLinearColor(1.00f, 0.45f, 0.10f);
    case EFlagOutcome::FalseAlarm:       return FLinearColor(0.95f, 0.20f, 0.15f);
    case EFlagOutcome::Unframed:         return FLinearColor(0.60f, 0.60f, 0.60f);
    case EFlagOutcome::Deleted:          return FLinearColor(0.40f, 0.40f, 0.40f);
    default:                             return FLinearColor::White;
    }
}

FString UScoringComponent::SaveEvaluationText() const
{
    const FEvaluationResult* R = GetLatestResult();
    const FEvaluationResult Fresh = R ? FEvaluationResult() : EvaluateNow();
    const FString Text = FDetectionEvaluator::FormatReport(R ? *R : Fresh);

    const FString Directory = FPaths::ProjectSavedDir() / TEXT("HazardDemo");
    IFileManager::Get().MakeDirectory(*Directory, /*Tree=*/ true);
    const FString Path = Directory / FString::Printf(TEXT("Evaluation_%s.txt"), *FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")));

    if (!FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    {
        return FString();
    }
    return FPaths::ConvertRelativePathToFull(Path);
}

// ---------------------------------------------------------------------------
// Console commands: hd.Evaluate, hd.Practice, hd.SaveEval
// ---------------------------------------------------------------------------

namespace
{
    UScoringComponent* ScoringIn(UWorld* World)
    {
        APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
        APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
        return Pawn ? Pawn->FindComponentByClass<UScoringComponent>() : nullptr;
    }

    // Not called Report: unity builds merge this file with DemoSettingsSubsystem.cpp, whose own Report(Message)
    // would make every one-argument call ambiguous.
    void ScoringReport(const FString& Message, float Seconds = 8.f)
    {
        UE_LOG(LogTemp, Display, TEXT("%s"), *Message);
        if (GEngine)
        {
            GEngine->AddOnScreenDebugMessage(-1, Seconds, FColor::Cyan, Message);
        }
    }

    FAutoConsoleCommandWithWorldAndArgs GHazardEvaluateCommand(
        TEXT("hd.Evaluate"),
        TEXT("Evaluate the current report under the current settings and print the full result (nothing is stored)"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (UScoringComponent* Scoring = ScoringIn(World))
            {
                ScoringReport(FDetectionEvaluator::FormatReport(Scoring->EvaluateNow()), 20.f);
            }
            else
            {
                ScoringReport(TEXT("hd.Evaluate: no Scoring component on the player pawn."));
            }
        }));

    FAutoConsoleCommandWithWorldAndArgs GHazardPracticeCommand(
        TEXT("hd.Practice"),
        TEXT("Practice mode: hd.Practice 1 shows each verdict at once, hd.Practice 0 hides them, hd.Practice on its own toggles"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (UScoringComponent* Scoring = ScoringIn(World))
            {
                const bool bOn = Args.Num() > 0 ? (FCString::Atoi(*Args[0]) != 0) : !Scoring->bPracticeMode;
                Scoring->SetPracticeMode(bOn);
                ScoringReport(FString::Printf(TEXT("Practice mode %s"), bOn ? TEXT("on") : TEXT("off")));
            }
        }));

    FAutoConsoleCommandWithWorldAndArgs GHazardSaveEvalCommand(
        TEXT("hd.SaveEval"),
        TEXT("Write the latest evaluation to Saved/HazardDemo/Evaluation_<date>_<time>.txt"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (UScoringComponent* Scoring = ScoringIn(World))
            {
                const FString Path = Scoring->SaveEvaluationText();
                ScoringReport(Path.IsEmpty() ? FString(TEXT("Could not save the evaluation")) : FString::Printf(TEXT("Evaluation saved to %s"), *Path));
            }
        }));
}
