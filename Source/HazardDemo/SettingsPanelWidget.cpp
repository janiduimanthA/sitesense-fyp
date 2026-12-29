// SettingsPanelWidget.cpp

#include "SettingsPanelWidget.h"
#include "DemoSettingsSubsystem.h"
#include "DetectionPresets.h"
#include "PresenterComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "Engine/World.h"
#include "Styling/CoreStyle.h"

namespace
{
    /**
     * One slider. Values are shown and dragged in display units: Display = Stored * Scale.
     * bLiveOnly marks settings that act while playing (sampling, capture rules) and so cannot be rescored.
     * Ranges follow the live-tuning table in the main plan; D_min starts at 0 so the "No evidence" ablation fits.
     */
    struct FSliderSpec
    {
        const TCHAR* Field;
        const TCHAR* Label;
        const TCHAR* Unit;
        float Min;
        float Max;
        float Step;
        float Scale;
        int32 Decimals;
        bool bLiveOnly;
    };

    const FSliderSpec GSliderSpecs[] = {
        { TEXT("SampleRateHz"),         TEXT("Sample rate"),           TEXT(" Hz"),  2.f,   30.f,  1.f,    1.f,   0, true  },
        { TEXT("MaxDistanceCm"),        TEXT("Range d_max"),           TEXT(" m"),   2.f,   20.f,  0.5f,   0.01f, 1, false },
        { TEXT("CentreConeDeg"),        TEXT("Centre cone θ"),    TEXT("°"), 1.f, 30.f,  0.5f,   1.f,   1, false },
        { TEXT("MinSizeDeg"),           TEXT("Min size α"),       TEXT("°"), 0.5f, 20.f, 0.5f,   1.f,   1, false },
        { TEXT("MinVisibleShare"),      TEXT("Visible share v_min"),   TEXT(""),     0.f,   1.f,   0.05f,  1.f,   2, false },
        { TEXT("MaxTurnRateDegPerSec"), TEXT("Steadiness ω_max"), TEXT("°/s"), 5.f, 120.f, 5.f, 1.f,   0, false },
        { TEXT("EpisodeMinSec"),        TEXT("Episode minimum"),       TEXT(" s"),   0.1f,  1.f,   0.05f,  1.f,   2, false },
        { TEXT("AttendedMinSec"),       TEXT("Attended time D_min"),   TEXT(" s"),   0.f,   5.f,   0.1f,   1.f,   1, false },
        { TEXT("CaptureHoldSec"),       TEXT("Capture hold"),          TEXT(" s"),   0.1f,  2.f,   0.1f,   1.f,   1, true  },
        { TEXT("CooldownSec"),          TEXT("Cooldown"),              TEXT(" s"),   0.f,   5.f,   0.5f,   1.f,   1, true  },
        { TEXT("FlagBudget"),           TEXT("Flag budget"),           TEXT(""),     1.f,   10.f,  1.f,    1.f,   0, true  },
        { TEXT("FramingMin"),           TEXT("Framing min F_min"),     TEXT(""),     0.f,   1.f,   0.05f,  1.f,   2, false },
        { TEXT("TargetFrameShare"),     TEXT("Target share A*"),       TEXT("%"),    1.f,   30.f,  1.f,    100.f, 0, false },
    };

    constexpr int32 NumSliders = UE_ARRAY_COUNT(GSliderSpecs);

    FString SettingsFormatValue(const FSliderSpec& Spec, double Display)
    {
        switch (Spec.Decimals)
        {
        case 0:  return FString::Printf(TEXT("%.0f%s"), Display, Spec.Unit);
        case 1:  return FString::Printf(TEXT("%.1f%s"), Display, Spec.Unit);
        default: return FString::Printf(TEXT("%.2f%s"), Display, Spec.Unit);
        }
    }

    const FLinearColor GText(0.92f, 0.92f, 0.92f);
    const FLinearColor GGrey(0.62f, 0.62f, 0.62f);
    const FLinearColor GAccent(0.35f, 0.85f, 1.00f);
    const FLinearColor GAmber(1.00f, 0.65f, 0.05f);
}

// ---------------------------------------------------------------------------
// Bindings
// ---------------------------------------------------------------------------

void USettingsPanelBinding::HandleSliderChanged(float Value)
{
    if (USettingsPanelWidget* P = Panel.Get())
    {
        P->OnSliderChanged(Row, Value);
    }
}

void USettingsPanelBinding::HandlePresetClicked()
{
    if (USettingsPanelWidget* P = Panel.Get())
    {
        P->OnPresetClicked(PresetId);
    }
}

// ---------------------------------------------------------------------------
// Building the tree
// ---------------------------------------------------------------------------

UDemoSettingsSubsystem* USettingsPanelWidget::GetDemo() const
{
    UWorld* World = GetWorld();
    return World ? World->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
}

void USettingsPanelWidget::SetPresenter(UPresenterComponent* InPresenter)
{
    Presenter = InPresenter;
}

UTextBlock* USettingsPanelWidget::MakeText(const FString& Text, int32 Size, const FLinearColor& Colour, bool bBold)
{
    UTextBlock* Block = WidgetTree->ConstructWidget<UTextBlock>();
    Block->SetText(FText::FromString(Text));
    Block->SetFont(FCoreStyle::GetDefaultFontStyle(bBold ? TEXT("Bold") : TEXT("Regular"), Size));
    Block->SetColorAndOpacity(FSlateColor(Colour));
    return Block;
}

UButton* USettingsPanelWidget::MakeButton(const FString& Label, const FString& Tooltip)
{
    UButton* Button = WidgetTree->ConstructWidget<UButton>();
    Button->SetBackgroundColor(FLinearColor(0.22f, 0.24f, 0.30f));
    if (!Tooltip.IsEmpty())
    {
        Button->SetToolTipText(FText::FromString(Tooltip));
    }
    // Deviation from the guide: locals named Slot (and the AddLine parameter Padding) renamed AddedSlot / LinePadding
    // throughout this file, because they hide UWidget::Slot and UUserWidget::Padding (C4458, an error).
    if (UButtonSlot* AddedSlot = Cast<UButtonSlot>(Button->AddChild(MakeText(Label, FontSize, GText))))
    {
        AddedSlot->SetPadding(FMargin(8.f, 2.f));
    }
    return Button;
}

void USettingsPanelWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    // Takes keyboard focus when opened, so Tab and Esc reach NativeOnPreviewKeyDown.
    SetIsFocusable(true);

    if (WidgetTree && !WidgetTree->RootWidget)
    {
        BuildTree();
    }
}

void USettingsPanelWidget::BuildTree()
{
    // Full-screen overlay that ignores clicks itself; the panel sits top right inside it.
    UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Root"));
    Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    WidgetTree->RootWidget = Root;

    USizeBox* SizeBox = WidgetTree->ConstructWidget<USizeBox>();
    SizeBox->SetWidthOverride(PanelWidth);
    if (UOverlaySlot* AddedSlot = Root->AddChildToOverlay(SizeBox))
    {
        AddedSlot->SetHorizontalAlignment(HAlign_Right);
        AddedSlot->SetVerticalAlignment(VAlign_Top);
        AddedSlot->SetPadding(FMargin(16.f));
    }

    UBorder* Back = WidgetTree->ConstructWidget<UBorder>();
    Back->SetBrushColor(FLinearColor(0.02f, 0.02f, 0.03f, 0.88f));
    Back->SetPadding(FMargin(12.f));
    SizeBox->AddChild(Back);

    UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
    Back->AddChild(Column);

    auto AddLine = [Column](UWidget* Widget, const FMargin& LinePadding)
    {
        if (UVerticalBoxSlot* AddedSlot = Column->AddChildToVerticalBox(Widget))
        {
            AddedSlot->SetPadding(LinePadding);
            AddedSlot->SetHorizontalAlignment(HAlign_Fill);
        }
    };

    // ---- Title and the current settings ----
    {
        UHorizontalBox* TitleRow = WidgetTree->ConstructWidget<UHorizontalBox>();
        if (UHorizontalBoxSlot* AddedSlot = TitleRow->AddChildToHorizontalBox(MakeText(TEXT("SETTINGS"), FontSize + 3, GText, true)))
        {
            AddedSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        }
        if (UHorizontalBoxSlot* AddedSlot = TitleRow->AddChildToHorizontalBox(MakeText(TEXT("Tab or Esc closes"), FontSize - 1, GGrey)))
        {
            AddedSlot->SetVerticalAlignment(VAlign_Center);
        }
        AddLine(TitleRow, FMargin(0.f, 0.f, 0.f, 4.f));
    }

    HeaderText = MakeText(TEXT(""), FontSize + 1, GAccent);
    AddLine(HeaderText, FMargin(0.f, 0.f, 0.f, 2.f));

    UTextBlock* Note = MakeText(TEXT("Sampling is paused while this panel is open. * acts while playing (new samples or captures) and is not changed by Rescore."),
        FontSize - 2, GGrey);
    Note->SetAutoWrapText(true);
    AddLine(Note, FMargin(0.f, 0.f, 0.f, 8.f));

    // ---- One row per setting ----
    for (int32 Index = 0; Index < NumSliders; ++Index)
    {
        const FSliderSpec& Spec = GSliderSpecs[Index];
        UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();

        USizeBox* LabelBox = WidgetTree->ConstructWidget<USizeBox>();
        LabelBox->SetWidthOverride(170.f);
        LabelBox->AddChild(MakeText(FString::Printf(TEXT("%s%s"), Spec.Label, Spec.bLiveOnly ? TEXT(" *") : TEXT("")), FontSize, GText));
        if (UHorizontalBoxSlot* AddedSlot = Row->AddChildToHorizontalBox(LabelBox))
        {
            AddedSlot->SetVerticalAlignment(VAlign_Center);
        }

        USlider* Slider = WidgetTree->ConstructWidget<USlider>();
        Slider->SetMinValue(Spec.Min);
        Slider->SetMaxValue(Spec.Max);
        Slider->SetStepSize(Spec.Step);
        Slider->SetSliderBarColor(FLinearColor(0.45f, 0.45f, 0.50f));
        Slider->SetSliderHandleColor(GAccent);
        Slider->SetToolTipText(FText::FromString(FString::Printf(TEXT("%s, range %g to %g. Console: hd.Set %s <value in stored units>"),
            Spec.Label, Spec.Min, Spec.Max, Spec.Field)));

        USettingsPanelBinding* Binding = NewObject<USettingsPanelBinding>(this);
        Binding->Row = Index;
        Binding->Panel = this;
        Bindings.Add(Binding);
        Slider->OnValueChanged.AddDynamic(Binding, &USettingsPanelBinding::HandleSliderChanged);
        Slider->OnMouseCaptureBegin.AddDynamic(this, &USettingsPanelWidget::HandleSliderCaptureBegin);
        Slider->OnMouseCaptureEnd.AddDynamic(this, &USettingsPanelWidget::HandleSliderCaptureEnd);

        if (UHorizontalBoxSlot* AddedSlot = Row->AddChildToHorizontalBox(Slider))
        {
            AddedSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            AddedSlot->SetVerticalAlignment(VAlign_Center);
            AddedSlot->SetPadding(FMargin(4.f, 0.f));
        }

        USizeBox* ValueBox = WidgetTree->ConstructWidget<USizeBox>();
        ValueBox->SetWidthOverride(78.f);
        UTextBlock* Value = MakeText(TEXT(""), FontSize, GText);
        Value->SetJustification(ETextJustify::Right);
        ValueBox->AddChild(Value);
        if (UHorizontalBoxSlot* AddedSlot = Row->AddChildToHorizontalBox(ValueBox))
        {
            AddedSlot->SetVerticalAlignment(VAlign_Center);
        }

        Sliders.Add(Slider);
        ValueTexts.Add(Value);
        AddLine(Row, FMargin(0.f, 1.f));
    }

    // ---- Presets ----
    AddLine(MakeText(TEXT("Presets"), FontSize, GGrey), FMargin(0.f, 10.f, 0.f, 2.f));
    {
        UWrapBox* Wrap = WidgetTree->ConstructWidget<UWrapBox>();
        for (const FDetectionPreset& Preset : DetectionPresets::All())
        {
            UButton* Button = MakeButton(Preset.DisplayName, Preset.Purpose);
            USettingsPanelBinding* Binding = NewObject<USettingsPanelBinding>(this);
            Binding->PresetId = Preset.Id;
            Binding->Panel = this;
            Bindings.Add(Binding);
            Button->OnClicked.AddDynamic(Binding, &USettingsPanelBinding::HandlePresetClicked);
            if (UWrapBoxSlot* AddedSlot = Wrap->AddChildToWrapBox(Button))
            {
                AddedSlot->SetPadding(FMargin(0.f, 0.f, 4.f, 4.f));
            }
        }
        AddLine(Wrap, FMargin(0.f));
    }

    // ---- Session buttons ----
    AddLine(MakeText(TEXT("Session"), FontSize, GGrey), FMargin(0.f, 8.f, 0.f, 2.f));
    {
        UWrapBox* Wrap = WidgetTree->ConstructWidget<UWrapBox>();
        auto Add = [this, Wrap](const FString& Label, const FString& Tooltip)
        {
            UButton* Button = MakeButton(Label, Tooltip);
            if (UWrapBoxSlot* AddedSlot = Wrap->AddChildToWrapBox(Button))
            {
                AddedSlot->SetPadding(FMargin(0.f, 0.f, 4.f, 4.f));
            }
            return Button;
        };

        // AddDynamic needs the function named literally (it records the name), so each button is bound on its own line.
        Add(TEXT("Rescore"), TEXT("Re-judge this session under the current settings and show each flag before and after"))
            ->OnClicked.AddDynamic(this, &USettingsPanelWidget::HandleRescore);
        Add(TEXT("Hide rescore"), TEXT("Hide the rescore panel"))
            ->OnClicked.AddDynamic(this, &USettingsPanelWidget::HandleHideRescore);
        Add(TEXT("Reset session (F5)"), TEXT("Save the log, then clear flags, samples, results and the log, and return the player to the start"))
            ->OnClicked.AddDynamic(this, &USettingsPanelWidget::HandleResetSession);
        Add(TEXT("Shuffle variants"), TEXT("Redraw which stations are hazardous (same number as now), then reset"))
            ->OnClicked.AddDynamic(this, &USettingsPanelWidget::HandleShuffleVariants);
        Add(TEXT("Shuffle positions"), TEXT("Move the stations between the StationSpot targets, then reset"))
            ->OnClicked.AddDynamic(this, &USettingsPanelWidget::HandleShufflePositions);
        Add(TEXT("Save log"), TEXT("Write the event log to Saved/HazardDemo"))
            ->OnClicked.AddDynamic(this, &USettingsPanelWidget::HandleSaveLog);
        Add(TEXT("Close"), TEXT("Close this panel (Tab)"))
            ->OnClicked.AddDynamic(this, &USettingsPanelWidget::HandleClose);
        AddLine(Wrap, FMargin(0.f));
    }

    StatusText = MakeText(TEXT(""), FontSize - 1, GAmber);
    StatusText->SetAutoWrapText(true);
    AddLine(StatusText, FMargin(0.f, 6.f, 0.f, 0.f));
}

// ---------------------------------------------------------------------------
// Life cycle
// ---------------------------------------------------------------------------

void USettingsPanelWidget::NativeConstruct()
{
    Super::NativeConstruct();

    if (UDemoSettingsSubsystem* Demo = GetDemo())
    {
        Demo->OnSettingsChanged.AddUniqueDynamic(this, &USettingsPanelWidget::HandleSettingsChanged);
    }
    RefreshFromSettings();
}

void USettingsPanelWidget::NativeDestruct()
{
    if (UDemoSettingsSubsystem* Demo = GetDemo())
    {
        Demo->OnSettingsChanged.RemoveDynamic(this, &USettingsPanelWidget::HandleSettingsChanged);

        // Closed in the middle of a drag: log the change now rather than never.
        if (bDragging)
        {
            bDragging = false;
            Demo->EndSettingsEdit();
        }
    }
    Super::NativeDestruct();
}

FReply USettingsPanelWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
    const FKey Key = InKeyEvent.GetKey();
    if (Key == EKeys::Tab || Key == EKeys::Escape)
    {
        HandleClose();
        return FReply::Handled();
    }
    if (Key == EKeys::Enter || Key == EKeys::SpaceBar)
    {
        return FReply::Handled();
    }
    return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

// ---------------------------------------------------------------------------
// Settings in and out
// ---------------------------------------------------------------------------

void USettingsPanelWidget::RefreshFromSettings()
{
    const UDemoSettingsSubsystem* Demo = GetDemo();
    if (!Demo)
    {
        return;
    }

    const FDetectionSettings S = Demo->GetSettings();
    if (HeaderText)
    {
        HeaderText->SetText(FText::FromString(Demo->DescribeSettingsShort()));
    }

    bRefreshing = true;
    for (int32 Index = 0; Index < NumSliders && Index < Sliders.Num(); ++Index)
    {
        const FSliderSpec& Spec = GSliderSpecs[Index];
        double Stored = 0.0;
        if (!DetectionPresets::GetValue(S, Spec.Field, Stored))
        {
            continue;
        }
        const double Display = Stored * Spec.Scale;
        Sliders[Index]->SetValue(static_cast<float>(Display));

        // Values outside the slider's range (set from the console) are shown in amber.
        const bool bOutside = Display < Spec.Min - 1e-4 || Display > Spec.Max + 1e-4;
        ValueTexts[Index]->SetText(FText::FromString(SettingsFormatValue(Spec, Display)));
        ValueTexts[Index]->SetColorAndOpacity(FSlateColor(bOutside ? GAmber : GText));
    }
    bRefreshing = false;
}

void USettingsPanelWidget::HandleSettingsChanged(const FDetectionSettings& NewSettings)
{
    RefreshFromSettings();
}

void USettingsPanelWidget::OnSliderChanged(int32 Row, float SliderValue)
{
    UDemoSettingsSubsystem* Demo = GetDemo();
    if (bRefreshing || !Demo || Row < 0 || Row >= NumSliders)
    {
        return;
    }

    const FSliderSpec& Spec = GSliderSpecs[Row];
    const double Display = FMath::Clamp(FMath::RoundToDouble(SliderValue / Spec.Step) * Spec.Step, Spec.Min, Spec.Max);
    Demo->SetSettingByName(Spec.Field, static_cast<float>(Display / Spec.Scale));
}

void USettingsPanelWidget::HandleSliderCaptureBegin()
{
    if (UDemoSettingsSubsystem* Demo = GetDemo())
    {
        if (!bDragging)
        {
            bDragging = true;
            Demo->BeginSettingsEdit();
        }
    }
}

void USettingsPanelWidget::HandleSliderCaptureEnd()
{
    if (UDemoSettingsSubsystem* Demo = GetDemo())
    {
        if (bDragging)
        {
            bDragging = false;
            Demo->EndSettingsEdit();
        }
    }
}

void USettingsPanelWidget::OnPresetClicked(FName PresetId)
{
    if (UDemoSettingsSubsystem* Demo = GetDemo())
    {
        if (Demo->ApplyPreset(PresetId))
        {
            const FDetectionPreset* Preset = DetectionPresets::Find(PresetId);
            SetStatus(FString::Printf(TEXT("Preset %s applied. %s"), Preset ? *Preset->DisplayName : *PresetId.ToString(),
                Preset ? *Preset->Purpose : TEXT("")));
        }
    }
}

void USettingsPanelWidget::SetStatus(const FString& Message)
{
    if (StatusText)
    {
        StatusText->SetText(FText::FromString(Message));
    }
}

// ---------------------------------------------------------------------------
// Buttons
// ---------------------------------------------------------------------------

void USettingsPanelWidget::HandleRescore()
{
    if (UPresenterComponent* P = Presenter.Get())
    {
        P->Rescore();
    }
}

void USettingsPanelWidget::HandleHideRescore()
{
    if (UPresenterComponent* P = Presenter.Get())
    {
        P->HideRescore();
    }
}

void USettingsPanelWidget::HandleResetSession()
{
    if (UPresenterComponent* P = Presenter.Get())
    {
        P->ResetSessionWithNote(TEXT("settings panel"));
    }
}

void USettingsPanelWidget::HandleShuffleVariants()
{
    if (UPresenterComponent* P = Presenter.Get())
    {
        P->Shuffle(/*bVariants=*/ true, /*bPositions=*/ false, -1);
    }
}

void USettingsPanelWidget::HandleShufflePositions()
{
    if (UPresenterComponent* P = Presenter.Get())
    {
        P->Shuffle(/*bVariants=*/ false, /*bPositions=*/ true, -1);
    }
}

void USettingsPanelWidget::HandleSaveLog()
{
    if (const UDemoSettingsSubsystem* Demo = GetDemo())
    {
        const FString Path = Demo->SaveLogCsv();
        SetStatus(Path.IsEmpty() ? FString(TEXT("Could not save the log")) : FString::Printf(TEXT("Log saved to %s"), *Path));
    }
}

void USettingsPanelWidget::HandleClose()
{
    if (UPresenterComponent* P = Presenter.Get())
    {
        P->SetSettingsPanelOpen(false);
    }
}
