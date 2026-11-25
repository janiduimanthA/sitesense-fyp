# Hazard Detection Demo: UE5 Implementation Plan

Nov 25, 2026 · @Namindu

> Source of truth for the step-by-step build. Saved verbatim from the design discussion; tables re-laid out as Markdown.

## Goal

The demo makes every part of the hazard detection design visible in one empty room: a hazard, its safe twin, a few obstacles and a player with an inspection tablet. Everything runs in the engine. Nothing is sent to a server and no data is collected.

A viewer should leave having seen five things:

1. The six observation checks pass and fail live, with their limits drawn in the level.
2. Attended time builds into episodes and an "observed" state.
3. A flag is a framed photo, scored and matched to a station.
4. Each flag gets an outcome with a plain-language explanation of why.
5. Guessing strategies fail: flagging both stations, snap-shooting, rhythmic flagging, shuffled variants.

The demo carries over the decisions already made in the design doc: no "not sure" option, report entries can be deleted (and the deletion is logged), station variants and positions can be shuffled, and a practice mode shows results immediately.

Left out on purpose: server scoring, the learning record store, sample files, bots and statistics beyond an illustrative d′. The scoring code is still kept separate, so it can move to the server later.

## Room layout

The player walks in from outside both rings, so range, size and visibility can each be shown failing and then passing on the way to the stations.

- **Low wall**, about 1.2 m high, about 1 m in front of Station A and west of the straight approach. Standing south-west of it hides the lower sample points only (partial block). The pillar covers full blocking.
- **Glass panel.** Set to ignore the HazardSight channel, to show that see-through materials don't block.
- **Pillar.** Blocks completely from one side.
- **Floor grid** in 1 m squares, labelled every 2 m, so distances can be read off the screen.
- **Lighting.** Flat and even, with unlit materials for rings and markers, so the visuals read clearly on a projector.

The ceiling height doesn't matter for the demo; about 4 m keeps the room feeling enclosed.

## Specifying the hazard: the evidence box

A box is the right choice, but make it a component inside a station actor rather than a loose collision box in the level. The actor then carries everything the system needs, and shuffling becomes a toggle.

`BP_HazardStation` contains:

- Two visual versions, hazardous and safe, as child components. The station's variant shows one and hides the other.
- **EvidenceBox**, a `UBoxComponent` with collision set to No Collision. It is a measuring volume, not a blocker. Size it to the hazardous feature, not the whole object: in the real project, the toe-board gap rather than the mezzanine.
- **Sample points**, generated from the box at begin play: the centre, the 6 face centres and the 8 corners pulled 20% towards the centre (15 points). Optional child scene components tagged `EvidencePoint` replace them when a feature is irregular.
- **Station data**: station ID, variant, true hazard type, true consequence, and an optional per-station maximum distance.

Every measure comes from the box:

| Measure | How it is computed |
|---|---|
| Distance | Camera to the closest point on the box, so large boxes behave sensibly |
| On screen | Any of the 8 corners projects inside the viewport and in front of the camera |
| Angle θ | Camera forward direction to the box centre |
| Apparent size α | 2·atan(r / d), with r = half the box diagonal, as in the design doc |
| Screen rectangle | Bounds of the 8 projected corners; used for the outline and the framing share A |
| Visible share v | Line traces on the HazardSight channel to each sample point. A point is clear if nothing is hit, or if the first hit lands inside the evidence box |

For the demo, keep the evidence box small, around 30–40 cm. The size limit then falls inside the range limit, so each check can be shown failing on its own.

Place two stations about 3 m apart in the middle of the room, one hazardous and one safe. Mark three or four floor spots they can be shuffled between.

## Core components and data records

Write the logic in C++ and the visuals in Blueprint and UMG. Per-sample maths, history buffers and the evaluator are much easier to write and debug in C++. All state is exposed as Blueprint-readable properties and events, so the UI never touches the maths. If the team prefers Blueprint only, the same split still works.

| Component | Lives on | Job |
|---|---|---|
| `UDemoSettingsSubsystem` (world subsystem) | The level | Holds every threshold in one struct, the presets and the mode switches. Broadcasts `OnSettingsChanged` when a slider moves. Also owns the event log. |
| `UHazardEvidenceComponent` | Each station | Box, sample points, variant, true type and consequence. Shuffles itself. Drives its own in-world visuals. |
| `UObservationComponent` | Player pawn | Samples the six checks for every station 10 times a second. Keeps raw history, episodes, attended time and the observed state. |
| `UInspectionCameraComponent` | Player pawn | Tablet mode, zoom, hold ring, live framing preview, photo capture, classification, report entries, budget and cooldown. |
| `UDetectionEvaluator` (function library) | — | Takes settings, raw samples and flags; returns outcomes, reasons and the illustrative d′ and c. Stateless: the same inputs always give the same result. |

The evaluator is the stand-in for the future server scorer. It must recompute episodes and attended time from the raw samples under the current settings, never reuse the live values on screen. That is what makes rescoring honest.

| Record | Key fields | Used for |
|---|---|---|
| `FDetectionSettings` | Sample rate, d_max, θ_f, α_min, v_min, ω_max, episode minimum, D_min, hold, cooldown, budget, F_min, A*, zoom levels | The one object the settings panel binds to; copied into each evaluation |
| `FObsSample` | Time, station ID, distance, θ, α, v, ω, tablet up or down, the six pass results | Raw history, enough to recompute everything |
| `FEpisode` | Station ID, start, end, counted or not | Timeline strip and attended time |
| `FStationObsState` | First episode, attended time, episodes, returns, largest α, smallest θ, time it became observed | Station panel |
| `FFlagRecord` | Index, time, camera pose, framing terms per station (i, v, A, centring, F), target, ambiguous, chosen type and consequence, photo, deleted | Report entry |
| `FFlagResult` | Outcome, attended time before the flag, a list of reasons with their numbers | Explanation and summary |

## Making each check visible

Every check gets a live value against its limit, an in-level visual and an on-screen visual. In the demo, evaluate all six checks every sample even when an earlier one fails. The design's cheapest-first shortcut is a performance detail, and showing each check independently is the point here.

| Check | Live value | In the level | On screen |
|---|---|---|---|
| In range | Distance vs d_max, e.g. "6.2 m / 10 m" | Solid floor ring around each station at d_max; turns green when the player is inside | Lamp and value in the station panel |
| On screen | Yes or no | Evidence box outline, coloured by overall state | Arrow at the screen edge pointing to an off-screen station |
| Near centre | θ vs θ_f, e.g. "5.1° / 8°" | Observer view only: translucent cone from the player camera with half-angle θ_f | Circle at screen centre of radius (tan θ_f ÷ tan(FOV/2)) × half the screen width; a dot on the station's centre joined to the screen centre by a line |
| Big enough | α vs α_min | Dashed floor ring at the size limit, r ÷ tan(α_min/2) | Outline of the box's screen rectangle, plus a ghost circle showing the minimum size at the same spot |
| Not blocked | v vs v_min, e.g. "0.73 / 0.50" | Sample points as small spheres, green if clear and red if blocked; in observer view, a line from the camera to each point | Bar with a tick at v_min |
| Steady | ω vs ω_max, e.g. "12°/s / 30°/s" | — | Gauge with a tick at ω_max and a 10-second history line |

Colours: green passes, red fails, amber means "attended, but the episode is not long enough yet". The centre circle grows when the tablet zooms in, because θ_f is a real-world angle; that is worth pointing out in the demo.

Episodes and attended time are shown three ways:

- **Attended-time bar** per station, filling towards D_min, with an Observed badge and the time it was reached.
- **Timeline strip** of the last 30 s per station. Each attended run is a block: solid if it met the episode minimum, hollow if not. Flags appear as ticks, so viewers see the evidence before each flag.
- **Floating label** above each station: ID, attended time and six small lamps. The variant appears only in presenter mode.

**Observer view** detaches the screen to an orbit camera while the player pawn stays put and is still measured. It shows the geometry behind the numbers: the cone, the rays to the sample points, both rings and the box outline. A corner inset, fed by a scene capture on the player camera, shows what the player sees at the same moment.

Use debug lines for rays and box outlines, which only need to appear in the main view. Use flat ring meshes with a dynamic material for the floor rings, so they look clean and resize smoothly when a slider moves.

## Screen layout and controls

The screen is split by role. Live measurements sit on the left and centre, tuning and reporting on the right. The log runs along the bottom.

**Presenter mode** shows everything in the drawing, plus the variant labels above each station. **Student mode** hides all measurement and keeps only the tablet status and report list. That is exactly what a student would see, and switching between the two is itself part of the demo.

| Key | Action |
|---|---|
| W A S D, mouse | Move and look |
| Right mouse (hold) | Raise the tablet |
| Mouse wheel | Change zoom level |
| Left mouse (hold) | Capture |
| Tab | Settings panel, with a free cursor |
| F1 | Presenter or student view |
| F2 | Observer view |
| F3 | Practice mode on or off |
| F5 | Reset session |
| F6 | Shuffle variants and positions |
| Enter | Submit the report |

## Flag flow: the inspection tablet

The flag flow is the same in both modes; presenter mode adds a live view of the scoring.

1. **Raise the tablet** (hold right mouse). The field of view narrows to the first zoom level, the mouse wheel steps between zoom levels, a tablet frame appears and movement slows.
2. **Framing preview** (presenter mode). Each station in shot gets a small card beside its rectangle: i, v, A ÷ A*, centring and F against F_min. The card also shows attended time before now against D_min, so viewers can see whether a capture now would count as supported.
3. **Hold to capture** (left mouse). A focus ring fills over the hold time and resets if ω goes above ω_max. A cooldown ring then blocks the next capture, and a counter shows flags used against the budget, e.g. "1 / 4".
4. **Capture.** The frame freezes for a moment. The scene capture writes into a new render target for this flag, which becomes the thumbnail. Framing terms are stored for every station.
5. **Classify.** A panel offers the hazard type list and then the consequence list, with no "not sure" option. The target station is resolved only after this, because a type match breaks ties between candidates.
6. **Report list.** Each entry shows the thumbnail, time and chosen type, with a delete button. Deletions are logged. No verdict is shown unless practice mode is on.
7. **Submit.** Everything is evaluated and the summary opens.

In practice mode, the verdict and its explanation appear on each entry straight after classification.

The **pattern check** runs on submit, and live in presenter mode. It raises a banner, with its numbers, when 4 or more flags have near-constant spacing (gaps vary by less than 20% of their mean) or 3 or more flags have no prior observation.

## Evaluation, explanations, log and summary

Every result is a chain of short lines, each with its number, its limit and a tick or cross, ending in the outcome. Viewers can then follow exactly why a flag landed where it did. Four examples:

```
Flag 2 · 00:41.6
Framing   Station A  F 0.62 ≥ 0.35 ✓  (in frame 1.00, visible 0.89, size 0.85, centred 0.82)
          Station B  F 0.08 < 0.35
Target    Station A, only candidate
Evidence  1.6 s attended before capture ≥ 1.0 s ✓  (2 episodes, first at 00:38.9)
Variant   Station A was HAZARDOUS
Type      "Falling object" matches ✓
Outcome   VERIFIED HIT

Flag 3 · 01:05.2
Framing   Station B  F 0.55 ≥ 0.35 ✓
Evidence  0.4 s attended before capture < 1.0 s ✗  (longest run 0.2 s, under the 0.3 s episode minimum)
Variant   Station B was HAZARDOUS
Outcome   UNSUPPORTED HIT: framed correctly, but no evidence it was examined first

Flag 4 · 01:12.0
Framing   no station reached 0.35; best was Station A at 0.21 (size 0.30: too small in frame)
Outcome   UNFRAMED FLAG

Flag 5 · 01:30.4
Framing   Station B  F 0.71 ✓    Evidence 2.3 s ✓
Variant   Station B was SAFE
Outcome   FALSE ALARM: a safe condition was reported as a hazard
```

After submission, each station also gets one outcome with a reason, such as "Station B (safe): observed for 3.1 s, not flagged, so correct rejection".

The summary panel shows:

- the flags, each with thumbnail, target, outcome and one-line reason, expandable to the full chain
- the station outcomes
- the pattern banner, if raised
- the settings used, with a label such as "Demo defaults" or "Custom: θ_f 12°", so any result can be traced to its thresholds
- an illustrative d′ and c, clearly marked "illustration only"

Two stations cannot measure anything, but they show the principle well:

| Strategy | H | F | d′ | c |
|---|---|---|---|---|
| Flag only the hazard | 0.75 | 0.25 | 1.35 | 0 |
| Flag both stations | 0.75 | 0.75 | 0 | −0.67 |
| Flag neither | 0.25 | 0.25 | 0 | +0.67 |

Flagging both still collects the hit, yet scores d′ = 0. That one row explains why the safe twin exists.

The **event log** records state changes, not every sample. Each line has a time, a category and a message with its numbers, for example "00:38.9 OBS Station A episode started (θ 4.2°, α 7.1°, v 0.93)" or "00:52.3 OBS Station A Not blocked → FAIL (v 0.40 < 0.50)". Categories are colour-coded and filterable: SESSION, SETTINGS, OBS, TABLET, FLAG, EVAL and PATTERN. A Save CSV button writes the log to the project's Saved folder for screenshots or an appendix.

## Live tuning panel

Every threshold gets a slider paired with a number field, and every change shows up in the level straight away. Changes are logged under SETTINGS.

| Parameter | Demo default | Slider range | What visibly changes |
|---|---|---|---|
| Sample rate | 10 Hz | 2–30 Hz | Timeline block edges and log density (affects new samples only) |
| Range limit d_max | 10 m | 2–20 m | Solid floor ring |
| Centre cone θ_f | 8° | 1–30° | Centre circle and observer-view cone |
| Minimum size α_min | About 7° for a 35 cm box, putting the size ring near 5 m | 0.5–20° | Dashed floor ring and ghost circle |
| Visible share v_min | 0.5 | 0–1 | Tick on the visibility bar |
| Steadiness ω_max | 30°/s | 5–120°/s | Tick on the steadiness gauge |
| Episode minimum | 0.3 s | 0.1–1 s | Timeline blocks switch between solid and hollow |
| Attended time D_min | 1.0 s | 0.2–5 s | Marker on the attended-time bar; Observed badges may flip |
| Capture hold | 0.5 s | 0.1–2 s | Focus ring speed |
| Cooldown | 2 s | 0–5 s | Cooldown ring |
| Flag budget | 4 | 1–10 | Flag counter |
| Framing minimum F_min | 0.35 | 0–1 | Pass line on the framing cards |
| Target frame share A* | 5% | 1–30% | Size term on the framing cards |

Buttons beside the sliders:

- **Presets**: Strict, Default and Lenient, plus Reset to defaults.
- **Rescore**: reruns the evaluator over the stored raw samples and flags with the current settings, and shows each flag's outcome before and after. This demonstrates the design's "log raw, score later" rule. Raw values (distance, θ, α, v, ω) are stored, so every check can be recomputed; only the sample rate cannot apply to the past.
- **Shuffle variants** and **Shuffle positions**: draw a new variant for each station (keeping one hazardous and one safe) and move the stations between the marked floor spots. Both start a fresh session, so outcomes never mix old and new layouts.
- **Reset session**: clears flags, samples and the log.
- **Mode switches**: presenter or student view, practice mode, observer view.

## Demo script

About 15 minutes. Each scene isolates one idea. Keep practice mode on for scenes 9 to 12 so verdicts appear at once, and show assessment mode (no feedback until submit) at least once.

1. **Set the scene.** In observer view and presenter mode, orbit the room. Point out the two stations, which one is hazardous, the rings and the obstacles. Point: the twins differ only in the feature.
2. **What the student sees.** Switch to student view: only the tablet and flag counter remain. Point: none of the measurement is visible to the student.
3. **Range.** Back in presenter view, walk in from outside the solid ring. The lamp turns green as you cross it.
4. **On screen and centred.** Turn away, then back. The edge arrow appears, then θ drops inside the centre circle. Raise the tablet and zoom: the circle grows.
5. **Size.** Walk out past the dashed ring with the station centred. Size fails while range still passes.
6. **Blocked.** Step behind the low wall: sample points turn red one by one and v falls below v_min. Step behind the pillar: every point turns red. Then look through the glass panel: points stay green. Point: see-through materials don't block.
7. **Steady.** Flick the camera across the station. ω spikes, the run breaks, and its timeline block stays hollow.
8. **Episodes and observed.** Look steadily. The lamps go amber, then green; the attended-time bar fills, and the Observed badge appears at 1.0 s.
9. **A good flag.** Raise the tablet, watch the framing card pass, hold, capture and classify correctly: verified hit, with its explanation.
10. **A snap shot.** Reset the session, then raise and capture the hazard immediately: unsupported hit, "0.4 s attended < 1.0 s".
11. **An empty photo.** Capture a bare wall: unframed flag.
12. **False alarm and flag-both.** Flag the safe twin as well, then submit. The summary shows the false alarm and d′ = 0, against 1.35 for flagging the hazard alone.
13. **Spamming.** Reset, then flag at a steady rhythm. The cooldown blocks, the budget runs out and the pattern banner appears.
14. **Rescore.** Raise D_min to 2 s and press Rescore. A verified hit becomes unsupported, shown before and after. Point: thresholds are a deliberate, versioned choice, and the raw log allows them to be revisited.
15. **Shuffle.** Shuffle variants and positions. Point: the station a classmate described may now be the safe one.
16. **Close** on the summary and the event log.

## Build order and UE5 pitfalls

Build in eight steps, each ending in something you can show:

1. **Greybox.** Room, obstacles and two stations with evidence boxes and both visual versions; the HazardSight trace channel set up. Done when the variant toggles and traces are stopped by the walls but not by the glass.
2. **Numbers first.** Settings subsystem and observation component, with a plain text panel of the six values and their pass or fail per station. Done when each check can be made to fail on its own.
3. **Visuals.** Floor rings, box outline, sample-point spheres, edge arrows, centre circle, size ghost and steadiness gauge.
4. **Time.** Episodes, attended time, the observed state, the timeline strip and the event log.
5. **Tablet.** Zoom, hold ring, framing preview, capture into a render target per flag, classification, and the report list with delete.
6. **Scoring.** Evaluator, explanations, summary, practice mode and the pattern check.
7. **Presenter tools.** Settings panel, presets, rescore, shuffle, reset, mode switches, and observer view with its inset.
8. **Rehearse** the demo script, and fix anything hard to read from the back of a room.

### Pitfalls to design around from the start

- **Measure from the pawn camera, not the view target.** In observer view, the player controller projects through the orbit camera. Build the view-projection from the pawn camera's own view and the viewport size, and use it for every on-screen measure.
- **Measure turn rate every frame.** Reading rotation only at 10 Hz misses a quick flick and back. Track the peak angular speed between samples.
- **Pause observation while a menu has focus.** Otherwise time spent at the settings panel or classification panel, with the camera resting on a station, counts as attended time.
- **Count a hit inside the evidence box as visible.** Otherwise the feature's own meshes block its sample points. A hit anywhere else, including on the station's own table or the other station, is real occlusion.
- **Check every obstacle's response to the new channel:** glass and mesh set to Ignore, everything solid set to Block.
- **Use one render target per flag.** Reusing one overwrites earlier thumbnails. Avoid editor-only texture conversion functions, which fail in packaged builds.
- **Separate input contexts** for gameplay, tablet and UI, so slider dragging never feeds look input.
- **Keep the evaluator away from the world.** Pass it plain records only. Rescoring stays deterministic, and moving it to the server later becomes a port rather than a rewrite.
- **Watch the size measure on thin features.** Half the box diagonal overstates how big a long, thin feature looks end-on. It is fine for the demo; for real features, consider the projected rectangle instead and record which one you used.

The five components and the evaluator carry straight into the real project. Presenter mode, observer view and the instant reveal are demo tools, but are worth keeping behind a developer switch for debugging.
