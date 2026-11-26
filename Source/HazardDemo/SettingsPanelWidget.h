// SettingsPanelWidget.h
// Step 7: the presenter's settings panel (Tab). Builds its own widget tree in C++, so no Widget Blueprint is needed:
//   - one slider per detection setting, in display units (m, degrees, %), with its value and limits
//   - preset buttons (Lenient, Default, Strict and the two ablations)
//   - Rescore, Hide rescore, Reset session, Shuffle variants, Shuffle positions, Save log, Close
// A slider drag is one settings "edit session": the rings move live, and one SETTINGS line is logged on release.
// Created, shown and hidden by the Presenter component.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "HazardDemoTypes.h"
#include "SettingsPanelWidget.generated.h"

class UButton;
class USlider;
class UTextBlock;
class UVerticalBox;
class UPresenterComponent;
class UDemoSettingsSubsystem;
class USettingsPanelWidget;

/** Connects one slider or preset button to the panel and remembers which row or preset it stands for. */
UCLASS()
class HAZARDDEMO_API USettingsPanelBinding : public UObject
{
    GENERATED_BODY()

public:
    int32 Row = INDEX_NONE;
    FName PresetId;
    TWeakObjectPtr<USettingsPanelWidget> Panel;

    UFUNCTION()
    void HandleSliderChanged(float Value);

    UFUNCTION()
    void HandlePresetClicked();
};

UCLASS()
class HAZARDDEMO_API USettingsPanelWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void SetPresenter(UPresenterComponent* InPresenter);

    /** One line under the buttons: the result of the last action, e.g. where the log was saved. */
    void SetStatus(const FString& Message);

    /** Moves every slider and value to the current settings and updates the header. */
    void RefreshFromSettings();

    void OnSliderChanged(int32 Row, float SliderValue);
    void OnPresetClicked(FName PresetId);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings Panel")
    float PanelWidth = 480.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings Panel", meta = (ClampMin = "8", ClampMax = "20"))
    int32 FontSize = 11;

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

    /** Tab and Esc close the panel even when a slider has focus; Enter and Space are swallowed so they never click a button. */
    virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
    void BuildTree();
    UTextBlock* MakeText(const FString& Text, int32 Size, const FLinearColor& Colour, bool bBold = false);
    UButton* MakeButton(const FString& Label, const FString& Tooltip);
    UDemoSettingsSubsystem* GetDemo() const;

    UFUNCTION()
    void HandleSettingsChanged(const FDetectionSettings& NewSettings);

    UFUNCTION()
    void HandleSliderCaptureBegin();

    UFUNCTION()
    void HandleSliderCaptureEnd();

    UFUNCTION()
    void HandleRescore();

    UFUNCTION()
    void HandleHideRescore();

    UFUNCTION()
    void HandleResetSession();

    UFUNCTION()
    void HandleShuffleVariants();

    UFUNCTION()
    void HandleShufflePositions();

    UFUNCTION()
    void HandleSaveLog();

    UFUNCTION()
    void HandleClose();

    UPROPERTY(Transient)
    TArray<TObjectPtr<USlider>> Sliders;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UTextBlock>> ValueTexts;

    UPROPERTY(Transient)
    TArray<TObjectPtr<USettingsPanelBinding>> Bindings;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> HeaderText;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> StatusText;

    TWeakObjectPtr<UPresenterComponent> Presenter;
    bool bDragging = false;
    bool bRefreshing = false;
};
