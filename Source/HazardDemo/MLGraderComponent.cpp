// MLGraderComponent.cpp

#include "MLGraderComponent.h"
#include "DemoSettingsSubsystem.h"
#include "HazardDemo.h"
#include "ScoringComponent.h"
#include "SessionExportComponent.h"
#include "Blueprint/UserWidget.h"
#include "Components/TextBlock.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/UObjectIterator.h"

UMLGraderComponent::UMLGraderComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false; // only while a request runs
    PrimaryComponentTick.bTickEvenWhenPaused = true;
}

void UMLGraderComponent::BeginPlay()
{
    Super::BeginPlay();

    if (AActor* Owner = GetOwner())
    {
        Scoring = Owner->FindComponentByClass<UScoringComponent>();
        Exporter = Owner->FindComponentByClass<USessionExportComponent>();
        if (USessionExportComponent* E = Exporter.Get())
        {
            E->OnSessionExported.AddDynamic(this, &UMLGraderComponent::HandleSessionExported);
            E->OnSessionUploaded.AddUObject(this, &UMLGraderComponent::HandleSessionUploaded);
        }
    }
}

void UMLGraderComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    StopProcess();
    if (USessionExportComponent* E = Exporter.Get())
    {
        E->OnSessionExported.RemoveDynamic(this, &UMLGraderComponent::HandleSessionExported);
        E->OnSessionUploaded.RemoveAll(this);
    }
    Super::EndPlay(EndPlayReason);
}

void UMLGraderComponent::HandleSessionExported(const FString& Reason, const FString& Folder)
{
    // Only a submitted report is shown in the result panel; reset and end-of-play exports are for the dataset.
    if (Reason != TEXT("submit"))
    {
        return;
    }
    const USessionExportComponent* E = Exporter.Get();
    if (bEnabled && E && E->IsUploadEnabled())
    {
        StopProcess();
        ResetGrade();
        AwaitedSessionId = E->GetSessionId();
        AwaitedFolder = Folder;
        SetState(EMLGradeState::Working);
        return;
    }
    RequestGrade(Folder);
}

void UMLGraderComponent::HandleSessionUploaded(const FString& SessionId, const FString& Reason, bool bOk, const FString& Response)
{
    if (Reason != TEXT("submit") || AwaitedSessionId.IsEmpty() || SessionId != AwaitedSessionId)
    {
        return; // reset or resubmitted meanwhile
    }
    AwaitedSessionId.Reset();

    TSharedPtr<FJsonObject> Json;
    if (!bOk || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response), Json) || !Json.IsValid())
    {
        Log(TEXT("ML grade: no answer from the backend, grading on this PC instead"));
        RequestGrade(AwaitedFolder);
        return;
    }

    const TSharedPtr<FJsonObject>* Grade = nullptr;
    if (Json->TryGetObjectField(TEXT("mlGrade"), Grade))
    {
        ApplyResult(**Grade);
        return;
    }
    FString Why;
    Json->TryGetStringField(TEXT("mlReason"), Why);
    SetState(EMLGradeState::Unavailable, Why.IsEmpty() ? FString(TEXT("the backend has no grade")) : Why.Left(160));
}

// ---------------------------------------------------------------------------
// Paths
// ---------------------------------------------------------------------------

FString UMLGraderComponent::ResolvePipelineDir() const
{
    return FPaths::ConvertRelativePathToFull(PipelineDir.IsEmpty() ? FPaths::ProjectDir() / TEXT("ml_pipeline") : PipelineDir);
}

FString UMLGraderComponent::ResolvePython() const
{
    return PythonExe.IsEmpty() ? ResolvePipelineDir() / TEXT(".venv/Scripts/python.exe") : PythonExe;
}

FString UMLGraderComponent::ResolveModelDir() const
{
    return FPaths::ConvertRelativePathToFull(ModelDir.IsEmpty() ? ResolvePipelineDir() / TEXT("out/model") : ModelDir);
}

// ---------------------------------------------------------------------------
// Request
// ---------------------------------------------------------------------------

void UMLGraderComponent::RequestGrade(const FString& SessionFolder)
{
    StopProcess();
    ResetGrade();

    if (!bEnabled)
    {
        return;
    }

    const FString Python = ResolvePython();
    const FString Model = ResolveModelDir();
    if (!FPaths::FileExists(Python))
    {
        SetState(EMLGradeState::Unavailable, TEXT("no Python at ml_pipeline/.venv (see ml_pipeline/README.md)"));
        return;
    }
    if (!FPaths::FileExists(Model / TEXT("model_meta.json")))
    {
        SetState(EMLGradeState::Unavailable, TEXT("no trained model in ml_pipeline/out/model"));
        return;
    }

    const FString Folder = FPaths::ConvertRelativePathToFull(SessionFolder);
    ResultPath = Folder / TEXT("ml_grade.json");
    IFileManager::Get().Delete(*ResultPath, /*RequireExists=*/ false, /*EvenReadOnly=*/ true, /*Quiet=*/ true);

    const FString Args = FString::Printf(TEXT("-m sitesense_ml predict-session --session \"%s\" --model-dir \"%s\" --out \"%s\""),
        *Folder, *Model, *ResultPath);
    Process = FPlatformProcess::CreateProc(*Python, *Args, /*bLaunchDetached=*/ false, /*bLaunchHidden=*/ true,
        /*bLaunchReallyHidden=*/ true, nullptr, 0, *ResolvePipelineDir(), nullptr);
    if (!Process.IsValid())
    {
        SetState(EMLGradeState::Failed, TEXT("could not start Python"));
        return;
    }

    StartedSeconds = FPlatformTime::Seconds();
    SetComponentTickEnabled(true);
    SetState(EMLGradeState::Working);
}

void UMLGraderComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    if (State != EMLGradeState::Working || !Process.IsValid())
    {
        SetComponentTickEnabled(false);
        return;
    }

    if (FPlatformProcess::IsProcRunning(Process))
    {
        if (FPlatformTime::Seconds() - StartedSeconds > TimeoutSec)
        {
            StopProcess();
            SetState(EMLGradeState::Failed, FString::Printf(TEXT("timed out after %.0f s"), TimeoutSec));
        }
        return;
    }

    Finish();
}

void UMLGraderComponent::Finish()
{
    int32 ReturnCode = -1;
    FPlatformProcess::GetProcReturnCode(Process, &ReturnCode);
    FPlatformProcess::CloseProc(Process);
    Process.Reset();
    SetComponentTickEnabled(false);

    // The pipeline writes ml_grade.json on success and on error (with an "Error" field), so read it either way.
    if (!ReadResult(ResultPath))
    {
        SetState(EMLGradeState::Failed, FString::Printf(TEXT("Python exited with code %d and wrote no result"), ReturnCode));
    }
}

bool UMLGraderComponent::ReadResult(const FString& Path)
{
    FString Text;
    if (!FFileHelper::LoadFileToString(Text, *Path))
    {
        return false;
    }

    TSharedPtr<FJsonObject> Json;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) || !Json.IsValid())
    {
        SetState(EMLGradeState::Failed, TEXT("ml_grade.json is not valid JSON"));
        return true;
    }
    ApplyResult(*Json);
    return true;
}

void UMLGraderComponent::ApplyResult(const FJsonObject& Json)
{
    FString Error;
    if (Json.TryGetStringField(TEXT("Error"), Error))
    {
        SetState(EMLGradeState::Failed, Error.Left(160));
        return;
    }

    SessionGrade = static_cast<int32>(Json.GetNumberField(TEXT("SessionGrade")));
    SessionExpected = static_cast<float>(Json.GetNumberField(TEXT("SessionExpected")));
    Json.TryGetBoolField(TEXT("ModelSynthetic"), bModelSynthetic);

    const TArray<TSharedPtr<FJsonValue>>* Stations = nullptr;
    if (Json.TryGetArrayField(TEXT("Stations"), Stations))
    {
        for (const TSharedPtr<FJsonValue>& Value : *Stations)
        {
            const TSharedPtr<FJsonObject> Station = Value->AsObject();
            if (Station.IsValid())
            {
                FMLStationGrade& G = StationGrades.AddDefaulted_GetRef();
                G.StationId = Station->GetStringField(TEXT("StationId"));
                G.Grade = static_cast<int32>(Station->GetNumberField(TEXT("Grade")));
                G.Expected = static_cast<float>(Station->GetNumberField(TEXT("Expected")));
            }
        }
    }

    if (SessionGrade < 1 || SessionGrade > 4)
    {
        SetState(EMLGradeState::Failed, TEXT("ml_grade.json has no session grade"));
        return;
    }

    SetState(EMLGradeState::Ready);
}

void UMLGraderComponent::ResetGrade()
{
    AwaitedSessionId.Reset();
    SessionGrade = 0;
    SessionExpected = 0.f;
    StationGrades.Reset();
    bModelSynthetic = false;
}

void UMLGraderComponent::Clear()
{
    StopProcess();
    ResetGrade();
    StatusDetail.Reset();
    if (State != EMLGradeState::None)
    {
        State = EMLGradeState::None;
        OnGradeChanged.Broadcast(State);
    }
}

void UMLGraderComponent::StopProcess()
{
    if (Process.IsValid())
    {
        if (FPlatformProcess::IsProcRunning(Process))
        {
            FPlatformProcess::TerminateProc(Process, /*KillTree=*/ true);
        }
        FPlatformProcess::CloseProc(Process);
        Process.Reset();
    }
    SetComponentTickEnabled(false);
}

// ---------------------------------------------------------------------------
// Display
// ---------------------------------------------------------------------------

FString UMLGraderComponent::GetStatusLine() const
{
    // Same 18-character label column as the "Grade (rule R1)" line above it.
    const TCHAR* Label = TEXT("ML grade (model)  ");
    switch (State)
    {
    case EMLGradeState::Working:
        return FString::Printf(TEXT("%sworking..."), Label);
    case EMLGradeState::Ready:
    {
        TArray<FString> PerStation;
        for (const FMLStationGrade& G : StationGrades)
        {
            PerStation.Add(FString::Printf(TEXT("%s %d"), *G.StationId, G.Grade));
        }
        return FString::Printf(TEXT("%s%d of 4   (expected %.1f; %s)%s"), Label, SessionGrade, SessionExpected,
            *FString::Join(PerStation, TEXT(", ")),
            bModelSynthetic ? TEXT("   DEMO MODEL: trained on synthetic data") : TEXT(""));
    }
    case EMLGradeState::Failed:
        return FString::Printf(TEXT("%sfailed: %s"), Label, *StatusDetail);
    case EMLGradeState::Unavailable:
        return FString::Printf(TEXT("%sunavailable: %s"), Label, *StatusDetail);
    default:
        return FString();
    }
}

void UMLGraderComponent::SetState(EMLGradeState NewState, const FString& Detail)
{
    State = NewState;
    StatusDetail = Detail;

    if (NewState != EMLGradeState::Working)
    {
        Log(GetStatusLine().TrimStartAndEnd());
    }

    RefreshOpenPanels();
    OnGradeChanged.Broadcast(State);
}

void UMLGraderComponent::RefreshOpenPanels() const
{
    const UScoringComponent* S = Scoring.Get();
    const UWorld* World = GetWorld();
    if (!S || !World)
    {
        return;
    }

    // The result panel (WBP_Summary) shows GetMeasuresText in its "MeasuresText" text block.
    int32 Refreshed = 0;
    for (TObjectIterator<UUserWidget> It; It; ++It)
    {
        UUserWidget* Widget = *It;
        if (Widget->GetWorld() != World || !Widget->IsInViewport() || !Widget->GetClass()->GetName().StartsWith(TEXT("WBP_Summary")))
        {
            continue;
        }
        if (UTextBlock* Measures = Cast<UTextBlock>(Widget->GetWidgetFromName(TEXT("MeasuresText"))))
        {
            Measures->SetText(S->GetMeasuresText());
            ++Refreshed;
        }
    }
    UE_LOG(LogHazardDemo, Verbose, TEXT("ML grader: updated %d open result panel(s)"), Refreshed);
    if (State == EMLGradeState::Ready || State == EMLGradeState::Failed)
    {
        UE_LOG(LogHazardDemo, Display, TEXT("ML grader: result shown in %d open result panel(s)"), Refreshed);
    }
}

void UMLGraderComponent::Log(const FString& Message) const
{
    UE_LOG(LogHazardDemo, Display, TEXT("%s"), *Message);
    if (const UWorld* World = GetWorld())
    {
        if (UDemoSettingsSubsystem* Demo = World->GetSubsystem<UDemoSettingsSubsystem>())
        {
            Demo->AddLog(EDemoLogCategory::Eval, Message);
        }
    }
}
