// ObservationOverlayWidget.h
// Full-screen, click-through overlay that draws the step 3 on-screen visuals:
//   - the centre circle (the near-centre cone) and a crosshair
//   - per station: its screen outline, a line from the screen centre to it, its apparent-size circle
//     and a dashed ghost circle at the minimum size
//   - edge arrows for stations that are off screen
//   - a panel per station: six lamps, each value against its limit, and a bar with a tick at the limit
//   - a steadiness gauge with the last few seconds of turn rate
// Step 4 adds: amber for attended-but-not-yet-counted, an attended-time row with the OBSERVED badge,
// a timeline strip of episodes under each panel, attended time in the station label, and the event log.
// Step 5 adds the tablet UI (frame, zoom, flag counter, hold and cooldown rings, capture flash, refusal message),
// which is drawn even when the demo visuals are hidden, because the student uses it; and, in presenter mode only,
// a live framing card beside each station and flag ticks on the timeline strips.
// Step 6 colours the flag ticks by outcome, shows the live pattern banner (presenter) and a practice-mode label.
// Step 7: in observer view, the player's view moves into an inset (with the markers and tablet UI drawn on it),
// and labels mark the stations and the player in the orbit camera's view. Lamps are judged against the limits on
// screen now, so a moved slider turns them at once even while sampling is paused. The painter is in DemoPainter.h.
// Positions are recomputed every frame from the player camera, using the same projection as the checks.
// Pass and fail colours come from the latest observation sample.
// Make a Widget Blueprint with this as its parent class (WBP_ObservationOverlay) and add it to the viewport.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "ObservationOverlayWidget.generated.h"

class UObservationComponent;
class UInspectionTabletComponent;
class UScoringComponent;
class UPresenterComponent;

UCLASS()
class HAZARDDEMO_API UObservationOverlayWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    // ---- What to draw ----

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay")
    bool bShowCentreCircle = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay")
    bool bShowStationMarkers = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay")
    bool bShowEdgeArrows = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay")
    bool bShowStationPanels = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay")
    bool bShowTurnGauge = true;

    /** Show each station's variant in its panel. The student view turns this off in step 7. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay")
    bool bShowVariant = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay")
    bool bShowTimelines = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay")
    bool bShowEventLog = true;

    /** Live framing score and evidence beside each station while the tablet is up (presenter only). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay")
    bool bShowFramingCards = true;

    // ---- Layout ----

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay|Layout")
    FVector2D PanelOrigin = FVector2D(16.0, 16.0);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay|Layout", meta = (ClampMin = "300"))
    float PanelWidth = 480.f; // Step 8 tuning: 420 -> 480, room for the title and the OBSERVED badge

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay|Layout")
    FVector2D GaugeSize = FVector2D(360.0, 96.0); // Step 8 tuning: 320 -> 360, the title line is ~41 characters

    /** Space left below the gauge; the event log goes there in step 4. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay|Layout", meta = (ClampMin = "0"))
    float GaugeBottomMargin = 160.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay|Layout", meta = (ClampMin = "1"))
    float GaugeHistorySeconds = 10.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay|Layout", meta = (ClampMin = "6", ClampMax = "24"))
    int32 FontSize = 10;

    /** Seconds shown by each station's timeline strip. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay|Layout", meta = (ClampMin = "5"))
    float TimelineSeconds = 30.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay|Layout", meta = (ClampMin = "10"))
    float TimelineHeight = 22.f;

    /** Width of the event log along the bottom of the screen. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay|Layout", meta = (ClampMin = "200"))
    float LogWidth = 760.f;

    /** Lines of the event log shown (the newest ones that pass the category filter). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay|Layout", meta = (ClampMin = "1", ClampMax = "30"))
    int32 LogLines = 7;

    /** Observer view (step 7): the inset's width as a share of the screen width. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay|Layout", meta = (ClampMin = "0.1", ClampMax = "0.8"))
    float InsetWidthShare = 0.3f;

    /** Observer view (step 7): gap between the inset and the screen's bottom-right corner. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay|Layout", meta = (ClampMin = "0"))
    float InsetMargin = 16.f;

    // ---- Colours ----

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay|Colours")
    FLinearColor PassColor = FLinearColor(0.10f, 0.85f, 0.30f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay|Colours")
    FLinearColor FailColor = FLinearColor(0.95f, 0.20f, 0.15f);

    /** Attended, but the episode is still under the minimum (step 4). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay|Colours")
    FLinearColor AmberColor = FLinearColor(1.00f, 0.65f, 0.05f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay|Colours")
    FLinearColor NeutralColor = FLinearColor(0.85f, 0.85f, 0.85f);

    /** Flag ticks on the timeline strips (step 5). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay|Colours")
    FLinearColor FlagColor = FLinearColor(1.00f, 0.90f, 0.30f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overlay|Colours")
    FLinearColor PanelColor = FLinearColor(0.f, 0.f, 0.f, 0.6f);

protected:
    virtual void NativeConstruct() override;

    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
        FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
        bool bParentEnabled) const override;

private:
    const UObservationComponent* FindObservation() const;
    const UInspectionTabletComponent* FindTablet() const;
    const UScoringComponent* FindScoring() const;
    const UPresenterComponent* FindPresenter() const;

    /** Holds the observer inset's render target while painting; must outlive the paint pass, hence a member. */
    mutable FSlateBrush InsetBrush;
};
