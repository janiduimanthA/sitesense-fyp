// SessionExportComponent.cpp

#include "SessionExportComponent.h"
#include "HazardDemo.h"
#include "DemoSettingsSubsystem.h"
#include "DetectionEvaluator.h"
#include "HazardEvidenceComponent.h"
#include "InspectionTabletComponent.h"
#include "ObservationComponent.h"
#include "PresenterComponent.h"
#include "ScoringComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "HAL/IConsoleManager.h"
#include "JsonObjectConverter.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
    /** Any USTRUCT to a JSON object, keys exactly as the C++ field names; Transient fields (the photo) are left out. */
    template <typename T>
    TSharedRef<FJsonObject> StructToJson(const T& Value)
    {
        TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
        FJsonObjectConverter::UStructToJsonObject(T::StaticStruct(), &Value, Object, /*CheckFlags=*/ 0, /*SkipFlags=*/ CPF_Transient,
            nullptr, EJsonObjectConversionFlags::SkipStandardizeCase);
        return Object;
    }

    template <typename T>
    TArray<TSharedPtr<FJsonValue>> StructArrayToJson(const TArray<T>& Values)
    {
        TArray<TSharedPtr<FJsonValue>> Out;
        Out.Reserve(Values.Num());
        for (const T& Value : Values)
        {
            Out.Add(MakeShared<FJsonValueObject>(StructToJson(Value)));
        }
        return Out;
    }

    /** Quotes a CSV field only when it needs it. */
    FString CsvField(const FString& Value)
    {
        if (Value.Contains(TEXT(",")) || Value.Contains(TEXT("\"")) || Value.Contains(TEXT("\n")))
        {
            return TEXT("\"") + Value.Replace(TEXT("\""), TEXT("\"\"")) + TEXT("\"");
        }
        return Value;
    }

    const TCHAR* Bit(bool bValue)
    {
        return bValue ? TEXT("1") : TEXT("0");
    }

    bool SaveUtf8(const FString& Text, const FString& Path)
    {
        return FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    }
}

USessionExportComponent::USessionExportComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

void USessionExportComponent::BeginPlay()
{
    Super::BeginPlay();

    // Command-line values win over the Details panel, so one packaged build can serve every participant and room.
    FString Value;
    if (FParse::Value(FCommandLine::Get(), TEXT("Participant="), Value))
    {
        ParticipantId = Value;
    }
    if (FParse::Value(FCommandLine::Get(), TEXT("Room="), Value))
    {
        RoomId = Value;
    }
    if (FParse::Value(FCommandLine::Get(), TEXT("Backend="), Value))
    {
        BackendUrl = Value;
    }
    BackendUrl.RemoveFromEnd(TEXT("/"));

    if (AActor* Owner = GetOwner())
    {
        Observation = Owner->FindComponentByClass<UObservationComponent>();
        Tablet = Owner->FindComponentByClass<UInspectionTabletComponent>();
        Scoring = Owner->FindComponentByClass<UScoringComponent>();
        Presenter = Owner->FindComponentByClass<UPresenterComponent>();
    }

    if (UScoringComponent* S = Scoring.Get())
    {
        S->OnReportEvaluated.AddDynamic(this, &USessionExportComponent::HandleReportEvaluated);
    }
    if (UObservationComponent* Obs = Observation.Get())
    {
        Obs->OnSampled.AddDynamic(this, &USessionExportComponent::HandleSampled);
    }
    if (UDemoSettingsSubsystem* Demo = GetDemo())
    {
        Demo->OnSettingsChanged.AddDynamic(this, &USessionExportComponent::HandleSettingsChanged);
    }

    BeginSession();
}

void USessionExportComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (bExportOnEndPlay)
    {
        ExportSession(TEXT("end_play"));
    }

    if (UScoringComponent* S = Scoring.Get())
    {
        S->OnReportEvaluated.RemoveDynamic(this, &USessionExportComponent::HandleReportEvaluated);
    }
    if (UObservationComponent* Obs = Observation.Get())
    {
        Obs->OnSampled.RemoveDynamic(this, &USessionExportComponent::HandleSampled);
    }
    if (UDemoSettingsSubsystem* Demo = GetDemo())
    {
        Demo->OnSettingsChanged.RemoveDynamic(this, &USessionExportComponent::HandleSettingsChanged);
    }

    Super::EndPlay(EndPlayReason);
}

void USessionExportComponent::BeginSession()
{
    SessionStartUtc = FDateTime::UtcNow();
    SessionId = FString::Printf(TEXT("%s_%s"), *SessionStartUtc.ToString(TEXT("%Y%m%dT%H%M%SZ")),
        *FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(8).ToLower());
    ++SessionIndex;

    const UWorld* World = GetWorld();
    SessionStartWorldTime = World ? World->GetTimeSeconds() : 0.f;

    SettingsHistory.Reset();
    if (const UDemoSettingsSubsystem* Demo = GetDemo())
    {
        FSettingsChange Initial;
        Initial.Time = SessionStartWorldTime;
        Initial.Settings = Demo->GetSettings();
        SettingsHistory.Add(Initial);
    }

    StationSnapshot.Reset();
    SnapshotStationCount = -1;
    SnapshotNewStations();

    if (UDemoSettingsSubsystem* Demo = GetDemo())
    {
        Demo->AddLog(EDemoLogCategory::Session, FString::Printf(TEXT("Export session id %s (participant \"%s\", room \"%s\")"),
            *SessionId, *ParticipantId, *RoomId));
    }
}

// ---------------------------------------------------------------------------
// Event handlers
// ---------------------------------------------------------------------------

void USessionExportComponent::HandleSettingsChanged(const FDetectionSettings& NewSettings)
{
    const UWorld* World = GetWorld();
    const float Now = World ? World->GetTimeSeconds() : 0.f;

    // A slider drag broadcasts every frame: fold changes less than 0.25 s apart into one entry.
    // Observation is paused while the settings panel is open, so no sample falls inside a drag.
    if (SettingsHistory.Num() > 1 && Now - SettingsHistory.Last().Time < 0.25f)
    {
        SettingsHistory.Last().Time = Now;
        SettingsHistory.Last().Settings = NewSettings;
        return;
    }

    FSettingsChange Change;
    Change.Time = Now;
    Change.Settings = NewSettings;
    SettingsHistory.Add(Change);
}

void USessionExportComponent::HandleReportEvaluated()
{
    if (bExportOnSubmit)
    {
        ExportSession(TEXT("submit"));
    }
}

void USessionExportComponent::HandleSampled()
{
    // Stations register at their own BeginPlay, which may come after ours; pick up late arrivals.
    const UDemoSettingsSubsystem* Demo = GetDemo();
    if (Demo && Demo->GetStations().Num() != SnapshotStationCount)
    {
        SnapshotNewStations();
    }
}

void USessionExportComponent::SnapshotNewStations()
{
    const UDemoSettingsSubsystem* Demo = GetDemo();
    if (!Demo)
    {
        return;
    }

    const TArray<UHazardEvidenceComponent*> Stations = Demo->GetStations();
    SnapshotStationCount = Stations.Num();
    for (const UHazardEvidenceComponent* Station : Stations)
    {
        if (!Station || StationSnapshot.ContainsByPredicate([Station](const FExportedStation& S) { return S.StationId == Station->StationId; }))
        {
            continue;
        }

        FExportedStation Entry;
        Entry.StationId = Station->StationId;
        Entry.Variant = Station->Variant;
        Entry.TrueType = Station->TrueType;
        Entry.TrueConsequence = Station->TrueConsequence;
        Entry.MaxDistanceOverrideCm = Station->MaxDistanceOverride > 0.f ? Station->MaxDistanceOverride : 0.f;
        Entry.BoundingRadiusCm = Station->GetBoundingRadius();
        Entry.BoxCentre = Station->GetComponentLocation();
        Entry.BoxExtent = Station->GetScaledBoxExtent();
        Entry.BoxRotation = Station->GetComponentRotation();
        StationSnapshot.Add(Entry);
    }
    StationSnapshot.Sort([](const FExportedStation& A, const FExportedStation& B) { return A.StationId.LexicalLess(B.StationId); });
}

// ---------------------------------------------------------------------------
// Export
// ---------------------------------------------------------------------------

FString USessionExportComponent::GetSessionFolder() const
{
    return FPaths::ProjectSavedDir() / TEXT("HazardDemo") / FolderName / SessionId;
}

bool USessionExportComponent::HasContent() const
{
    const UObservationComponent* Obs = Observation.Get();
    const UInspectionTabletComponent* T = Tablet.Get();
    return (Obs && Obs->GetHistoryCount() > 0) || (T && T->GetFlagCount() > 0);
}

FString USessionExportComponent::ExportSession(const FString& Reason, bool bEvenIfEmpty)
{
    if (SessionId.IsEmpty() || (!bEvenIfEmpty && !HasContent()))
    {
        return FString();
    }

    SnapshotNewStations();

    const FString Folder = GetSessionFolder();
    IFileManager::Get().MakeDirectory(*Folder, /*Tree=*/ true);

    // session.json last: its presence marks a complete export.
    const FString SamplesCsv = BuildSamplesCsv();
    const FString EventsCsv = BuildEventsCsv();
    const FString SessionJson = BuildSessionJson(Reason);
    const bool bSaved = SaveUtf8(SamplesCsv, Folder / TEXT("samples.csv"))
        && SaveUtf8(EventsCsv, Folder / TEXT("events.csv"))
        && SaveUtf8(SessionJson, Folder / TEXT("session.json"));

    const FString FullPath = FPaths::ConvertRelativePathToFull(Folder);
    if (!bSaved)
    {
        UE_LOG(LogHazardDemo, Warning, TEXT("Session export (%s) failed writing to %s"), *Reason, *FullPath);
        if (!IsUploadEnabled())
        {
            return FString();
        }
    }
    else
    {
        UE_LOG(LogHazardDemo, Display, TEXT("Session %s exported (%s) to %s"), *SessionId, *Reason, *FullPath);
    }

    if (IsUploadEnabled())
    {
        UploadSession(Reason, SessionJson, SamplesCsv, EventsCsv);
    }
    OnSessionExported.Broadcast(Reason, FullPath);
    return FullPath;
}

void USessionExportComponent::UploadSession(const FString& Reason, const FString& SessionJson, const FString& SamplesCsv, const FString& EventsCsv)
{
    const FString Boundary = TEXT("----SiteSense") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    TArray<uint8> Body;
    Body.Reserve(SessionJson.Len() + SamplesCsv.Len() + EventsCsv.Len() + 1024);
    const auto Append = [&Body](const FString& Text)
    {
        const FTCHARToUTF8 Utf8(*Text, Text.Len());
        Body.Append(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
    };
    const auto AppendFile = [&](const TCHAR* Name, const TCHAR* FileName, const FString& Content)
    {
        Append(FString::Printf(TEXT("--%s\r\nContent-Disposition: form-data; name=\"%s\"; filename=\"%s\"\r\nContent-Type: application/octet-stream\r\n\r\n"),
            *Boundary, Name, FileName));
        Append(Content);
        Append(TEXT("\r\n"));
    };
    AppendFile(TEXT("session"), TEXT("session.json"), SessionJson);
    AppendFile(TEXT("samples"), TEXT("samples.csv"), SamplesCsv);
    AppendFile(TEXT("events"), TEXT("events.csv"), EventsCsv);
    Append(FString::Printf(TEXT("--%s--\r\n"), *Boundary));

    const FHttpRequestRef Request = FHttpModule::Get().CreateRequest();
    Request->SetVerb(TEXT("POST"));
    Request->SetURL(BackendUrl + TEXT("/api/sessions/upload"));
    Request->SetHeader(TEXT("Content-Type"), TEXT("multipart/form-data; boundary=") + Boundary);
    Request->SetHeader(TEXT("X-SiteSense-Client"), TEXT("game"));
    Request->SetTimeout(UploadTimeoutSec);
    Request->SetActivityTimeout(UploadTimeoutSec); // no bytes arrive while the backend grades
    Request->SetContent(MoveTemp(Body));

    // The session may have been reset, or play ended, by the time the answer comes: carry its id along.
    Request->OnProcessRequestComplete().BindLambda(
        [WeakThis = TWeakObjectPtr<USessionExportComponent>(this), Id = SessionId, Reason](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
        {
            const int32 Code = bConnected && Response.IsValid() ? Response->GetResponseCode() : 0;
            const bool bOk = Code == 200;
            if (bOk)
            {
                UE_LOG(LogHazardDemo, Display, TEXT("Session %s sent to the backend (%s)"), *Id, *Reason);
            }
            else
            {
                UE_LOG(LogHazardDemo, Warning, TEXT("Session %s was not accepted by the backend (%s): %s. Use Import sessions on the website to add it from Saved."),
                    *Id, *Reason, Code == 0 ? TEXT("no answer") : *FString::Printf(TEXT("HTTP %d"), Code));
            }
            if (USessionExportComponent* Self = WeakThis.Get())
            {
                Self->OnSessionUploaded.Broadcast(Id, Reason, bOk, bOk ? Response->GetContentAsString() : FString());
            }
        });
    Request->ProcessRequest();
}

FString USessionExportComponent::BuildSamplesCsv() const
{
    FString Out = TEXT("SessionId,Time,SessionTime,StationId,DistanceCm,RangeLimitCm,RangeOverrideCm,IntervalSec,bFirstAfterPause,")
        TEXT("ThetaDeg,AlphaDeg,VisibleShare,TurnRateDegPerSec,bTabletUp,")
        TEXT("ScreenCentreX,ScreenCentreY,ScreenRectMinX,ScreenRectMinY,ScreenRectMaxX,ScreenRectMaxY,")
        TEXT("bInRange,bOnScreen,bCentred,bBigEnough,bVisible,bSteady,bAttended\n");

    const UObservationComponent* Obs = Observation.Get();
    if (!Obs)
    {
        return Out;
    }

    const TArray<FObsSample>& History = Obs->GetHistory();
    Out.Reserve(Out.Len() + History.Num() * 200);
    const FString Session = CsvField(SessionId);
    for (const FObsSample& S : History)
    {
        Out.Appendf(TEXT("%s,%.4f,%.4f,%s,%.2f,%.2f,%.2f,%.4f,%s,%.4f,%.4f,%.4f,%.3f,%s,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%s,%s,%s,%s,%s,%s,%s\n"),
            *Session, S.Time, S.Time - SessionStartWorldTime, *CsvField(S.StationId.ToString()),
            S.DistanceCm, S.RangeLimitCm, S.RangeOverrideCm, S.IntervalSec, Bit(S.bFirstAfterPause),
            S.ThetaDeg, S.AlphaDeg, S.VisibleShare, S.TurnRateDegPerSec, Bit(S.bTabletUp),
            S.ScreenCentre.X, S.ScreenCentre.Y, S.ScreenRectMin.X, S.ScreenRectMin.Y, S.ScreenRectMax.X, S.ScreenRectMax.Y,
            Bit(S.bInRange), Bit(S.bOnScreen), Bit(S.bCentred), Bit(S.bBigEnough), Bit(S.bVisible), Bit(S.bSteady), Bit(S.bAttended));
    }
    return Out;
}

FString USessionExportComponent::BuildEventsCsv() const
{
    FString Out = TEXT("SessionId,Time,SessionTime,Category,Message\n");

    const UDemoSettingsSubsystem* Demo = GetDemo();
    if (!Demo)
    {
        return Out;
    }

    const FString Session = CsvField(SessionId);
    for (const FDemoLogEntry& Entry : Demo->GetLogRef())
    {
        // Always quoted, like Log_*.csv: messages contain commas.
        Out.Appendf(TEXT("%s,%.4f,%.4f,%s,\"%s\"\n"), *Session, Entry.Time, Entry.Time - SessionStartWorldTime,
            *UDemoSettingsSubsystem::CategoryName(Entry.Category), *Entry.Message.Replace(TEXT("\""), TEXT("\"\"")));
    }
    return Out;
}

TArray<FStationTruth> USessionExportComponent::SnapshotTruth() const
{
    TArray<FStationTruth> Out;
    for (const FExportedStation& Station : StationSnapshot)
    {
        FStationTruth Truth;
        Truth.StationId = Station.StationId;
        Truth.Variant = Station.Variant;
        Truth.TrueType = Station.TrueType;
        Truth.TrueConsequence = Station.TrueConsequence;
        Out.Add(Truth);
    }
    return Out;
}

FString USessionExportComponent::BuildSessionJson(const FString& Reason) const
{
    const UWorld* World = GetWorld();
    const UDemoSettingsSubsystem* Demo = GetDemo();
    const UObservationComponent* Obs = Observation.Get();
    const UInspectionTabletComponent* T = Tablet.Get();
    const UScoringComponent* S = Scoring.Get();
    const UPresenterComponent* P = Presenter.Get();
    const float Now = World ? World->GetTimeSeconds() : 0.f;

    TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();

    // ---- Identity ----
    Root->SetNumberField(TEXT("SchemaVersion"), SchemaVersion);
    Root->SetStringField(TEXT("SessionId"), SessionId);
    Root->SetNumberField(TEXT("SessionIndex"), SessionIndex);
    Root->SetNumberField(TEXT("PresenterSessionNumber"), P ? P->GetSessionNumber() : 0);
    Root->SetStringField(TEXT("ParticipantId"), ParticipantId);
    Root->SetStringField(TEXT("RoomId"), RoomId);
    Root->SetStringField(TEXT("Map"), World ? UWorld::RemovePIEPrefix(World->GetMapName()) : FString());
    Root->SetStringField(TEXT("EngineVersion"), FEngineVersion::Current().ToString());
    Root->SetStringField(TEXT("BuildConfiguration"), LexToString(FApp::GetBuildConfiguration()));
    Root->SetBoolField(TEXT("bEditor"), GIsEditor);

    // ---- Time ----
    Root->SetStringField(TEXT("StartedUtc"), SessionStartUtc.ToIso8601());
    Root->SetStringField(TEXT("ExportedUtc"), FDateTime::UtcNow().ToIso8601());
    Root->SetStringField(TEXT("ExportReason"), Reason);
    Root->SetNumberField(TEXT("WorldTimeStart"), SessionStartWorldTime);
    Root->SetNumberField(TEXT("WorldTimeEnd"), Now);

    // ---- Rules and settings ----
    Root->SetStringField(TEXT("RuleVersion"), FDetectionEvaluator::RuleVersion);
    Root->SetBoolField(TEXT("bPracticeMode"), S && S->bPracticeMode);
    if (Demo)
    {
        Root->SetStringField(TEXT("SettingsLabel"), FDetectionEvaluator::SettingsLabel(Demo->GetSettings()));
        Root->SetObjectField(TEXT("SettingsFinal"), StructToJson(Demo->GetSettings()));
    }
    Root->SetArrayField(TEXT("SettingsHistory"), StructArrayToJson(SettingsHistory));

    // ---- Stations: answer key as at session start, plus how each was looked at ----
    TArray<TSharedPtr<FJsonValue>> StationsJson;
    for (const FExportedStation& Station : StationSnapshot)
    {
        TSharedRef<FJsonObject> StationJson = StructToJson(Station);
        if (Obs)
        {
            FStationObsState State;
            if (Obs->GetStationState(Station.StationId, State))
            {
                StationJson->SetObjectField(TEXT("ObsState"), StructToJson(State));
            }
            StationJson->SetArrayField(TEXT("Episodes"), StructArrayToJson(Obs->GetEpisodes(Station.StationId)));
        }
        StationsJson.Add(MakeShared<FJsonValueObject>(StationJson));
    }
    Root->SetArrayField(TEXT("Stations"), StationsJson);

    // ---- Flags (photos are not exported) ----
    static const TArray<FFlagRecord> NoFlags;
    const TArray<FFlagRecord>& Flags = T ? T->GetFlagsRef() : NoFlags;
    Root->SetArrayField(TEXT("Flags"), StructArrayToJson(Flags));
    Root->SetNumberField(TEXT("FlagsUsed"), T ? T->GetFlagsUsed() : 0);

    // ---- Evaluation: the submitted one if there is one, otherwise judged now against the session-start truth ----
    const bool bSubmitted = S && S->HasFinalResult();
    Root->SetBoolField(TEXT("bSubmitted"), bSubmitted);
    if (bSubmitted)
    {
        Root->SetObjectField(TEXT("Evaluation"), StructToJson(S->GetFinalResult()));
    }
    else if (Demo && Obs)
    {
        const FEvaluationResult Live = FDetectionEvaluator::Evaluate(Demo->GetSettings(), Obs->GetHistory(), Flags, SnapshotTruth(),
            S && S->bPracticeMode, Now);
        Root->SetObjectField(TEXT("Evaluation"), StructToJson(Live));
    }

    // ---- Counts and companion files ----
    TSharedRef<FJsonObject> Counts = MakeShared<FJsonObject>();
    Counts->SetNumberField(TEXT("Samples"), Obs ? Obs->GetHistoryCount() : 0);
    Counts->SetNumberField(TEXT("Events"), Demo ? Demo->GetLogRef().Num() : 0);
    Counts->SetNumberField(TEXT("Flags"), Flags.Num());
    Counts->SetNumberField(TEXT("Stations"), StationSnapshot.Num());
    Root->SetObjectField(TEXT("Counts"), Counts);

    TSharedRef<FJsonObject> Files = MakeShared<FJsonObject>();
    Files->SetStringField(TEXT("Samples"), TEXT("samples.csv"));
    Files->SetStringField(TEXT("Events"), TEXT("events.csv"));
    Root->SetObjectField(TEXT("Files"), Files);

    FString Out;
    const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
    FJsonSerializer::Serialize(Root, Writer);
    return Out;
}

UDemoSettingsSubsystem* USessionExportComponent::GetDemo() const
{
    const UWorld* World = GetWorld();
    return World ? World->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
}

// ---------------------------------------------------------------------------
// Console commands: hd.Export, hd.Participant, hd.Room
// ---------------------------------------------------------------------------

namespace
{
    USessionExportComponent* ExporterIn(UWorld* World)
    {
        APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
        APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
        return Pawn ? Pawn->FindComponentByClass<USessionExportComponent>() : nullptr;
    }

    void ExportReport(const FString& Message)
    {
        UE_LOG(LogHazardDemo, Display, TEXT("%s"), *Message);
        if (GEngine)
        {
            GEngine->AddOnScreenDebugMessage(-1, 8.f, FColor::Cyan, Message);
        }
    }

    FAutoConsoleCommandWithWorldAndArgs GHazardExportCommand(
        TEXT("hd.Export"),
        TEXT("Write this session to Saved/HazardDemo/Sessions/<SessionId>/ (session.json, samples.csv, events.csv), even if empty"),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (USessionExportComponent* Exporter = ExporterIn(World))
            {
                const FString Path = Exporter->ExportSession(TEXT("manual"), /*bEvenIfEmpty=*/ true);
                ExportReport(Path.IsEmpty() ? FString(TEXT("Export failed")) : FString::Printf(TEXT("Exported to %s"), *Path));
            }
        }));

    FAutoConsoleCommandWithWorldAndArgs GHazardParticipantCommand(
        TEXT("hd.Participant"),
        TEXT("Set the participant id recorded in exports: hd.Participant <id>. No argument prints it."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (USessionExportComponent* Exporter = ExporterIn(World))
            {
                if (Args.Num() > 0)
                {
                    Exporter->ParticipantId = Args[0];
                }
                ExportReport(FString::Printf(TEXT("Participant \"%s\", session %s"), *Exporter->ParticipantId, *Exporter->GetSessionId()));
            }
        }));

    FAutoConsoleCommandWithWorldAndArgs GHazardRoomCommand(
        TEXT("hd.Room"),
        TEXT("Set the room id recorded in exports: hd.Room <id>, e.g. Helmet, HiVis, Fall. No argument prints it."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (USessionExportComponent* Exporter = ExporterIn(World))
            {
                if (Args.Num() > 0)
                {
                    Exporter->RoomId = Args[0];
                }
                ExportReport(FString::Printf(TEXT("Room \"%s\", session %s"), *Exporter->RoomId, *Exporter->GetSessionId()));
            }
        }));
}
