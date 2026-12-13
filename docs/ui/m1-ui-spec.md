# M1 UI spec (draft)

Issue #25. **Status: draft.** It is written from the user research, not yet from user tests. Issue #2 tests the destination-first start and the Issues panel with at least 5 users, using this build as its prototype. Its findings revise this spec.

## What the research asks for

The research (`docs/research/reports/Mastering user pain points.md`) ranks the problems users have by strength of evidence. The UI answers the top ones:

| Rank | Pain point | What the UI does |
|---|---|---|
| 1 | Loudness target confusion: "why is it quieter on Spotify?" | Destination first. The panel says in plain words what the platform will do: "Spotify will turn this down 5.0 dB". |
| 2 | True peak uncertainty and codec clipping | True peak against the destination's own limit, with that limit marked on the output meter. |
| 3 | Assistants that do not explain | Every issue says what was measured, the limit, and which control fixes it. |
| 7 | Comparing without level matching | Platform preview and loudness match, one click from the issue that needs them. |
| 9 | Translation: mono, low end, width | The translation checks (#54) in the same panel. |

## Layout

The window is 1000 × 660 px.

| Area | Contents |
|---|---|
| **Top bar** | The Cirrus name and version. **Destination** (Spotify, Apple Music), always visible and changeable. **Reset meters**. |
| **Meters**, left | Input and output peak bars (L, R) in dBFS, with a falling bar and a held peak. The output bar marks the destination's true-peak limit. Limiter gain reduction. Below them, as numbers: short-term and integrated loudness, true peak, and the input's integrated loudness and true peak. An **i** button next to the true peak opens a panel on how it is measured and how far it can be off (issue #50, [true-peak.md](../true-peak.md)). |
| **Issues**, right | Plain-language issues, worst first. |
| **Controls**, bottom | Four sections. **Limiter:** on, ceiling, release, lookahead, adaptive. **Clipper:** on, drive, ceiling, knee. **Output:** format, noise shaping. **Monitor:** listen, level, freeze level, mono. |

## Destination first

A new instance opens on one question: **"Where is this master going?"** It has a button for each destination. Choosing one:
- sets what the Issues panel checks against;
- points the platform preview at that platform;
- lowers the limiter ceiling to the platform's true-peak limit, if the ceiling is higher. It never raises it.

The destination is saved with the session (state schema 3), because it is the user's intent. A session saved before it existed asks again.

Atmos is not offered: the plugin is stereo. The file report (`cirrus-cli deliver --target apple-atmos`) covers it.

## The Issues panel

Each issue is a card with:
- a severity: **problem** (red), **warning** (amber) or **info** (blue);
- a title in plain words, such as "Peaks over Spotify's limit";
- what was measured, and the limit;
- **fix buttons**, one for each control that addresses the issue.

A fix button switches on the remedies that are switches: Listen in mono, the platform preview, and turning the limiter on. In every case it then shows the control: the control pulses for 1.6 s and takes keyboard focus. A remedy whose module has not shipped yet is named as "coming in M2", with no button.

With no issues, the panel says why:
- "Choose a destination..."
- "Play the track: Cirrus checks it as it plays"
- "No issues for Spotify so far", with a green mark.

The issues and their thresholds are in `docs/issues-panel.md`.

## Rendering

The editor draws on the GPU through JUCE's own renderers:
- **Windows:** Direct2D, JUCE's default.
- **macOS:** JUCE's Metal layer renderer (`JUCE_COREGRAPHICS_RENDER_WITH_MULTIPLE_PAINT_CALLS=1`), which redraws only the regions that changed. JUCE notes that, depending on what is redrawn, this renderer can be slower than its default Core Graphics layers. Cirrus redraws small regions (meters, numbers) most of the time, which is the case it helps.

OpenGL was not used: it is deprecated on macOS.

**Frame pacing.** The editor works on the display's vertical blank (`juce::VBlankAttachment`), and `FramePacer` decides which blanks to draw on:
- at most **60 frames a second** while the host is the foreground application;
- at most **15** while it is not;
- nothing while the window is hidden, because the vertical blank callbacks stop.

On a 120 Hz display the pacer draws every other blank. On a display that does not divide evenly, such as 144 Hz, it stays at or below the target.

"Focused" means the host application is in front. The plugin's own window cannot reliably tell whether it has focus in every host, and a user watching the meters while working in the DAW should still get 60 fps.

Each frame:
1. The editor takes the readings that the audio thread publishes after every block. These are lock-free atomics (`Readings.h`), and taking them also resets the peak holds.
2. It updates the meters, which repaint only if they moved.
3. Four times a second, it re-evaluates the issues.

## Open questions for #2

- Do users find the destination question at the start helpful, or in the way?
- Do they understand the fix buttons, and does the pulse lead their eye to the control?
- Is the info severity ("Spotify will turn this down") read as a problem to fix? It is not one.
- Does a "coming in M2" remedy frustrate, or set the right expectation?
