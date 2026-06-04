# Krita Android — Stylus Input Notes

Notes from the ChromeOS ARC / HP Dragonfly Elite stylus investigation. Companion to `MULTITRACK_AUDIO_SPEC.md` (which is separate, about audio) — kept here so the next agent/session has context without digging through the transcript.

## TL;DR

Stylus on Krita Android (ARC) has three distinct failure modes, all rooted in ChromeOS's stylus stack (reproduces in Chrome Canvas too, not just Krita):

1. **Fragmentation** — single continuous stroke chopped into many rapid ACTION_UP/ACTION_DOWN pairs at the Android layer. **Shipped fix on master.**
2. **Complete loss** — stylus input never reaches the app. Unfixable from inside Krita.
3. **First-stroke-invisible after New Image** — initial stroke on a fresh canvas is invisible even though Krita's undo stack records it. **Unresolved**, but as of 2026-04-22 confirmed *not* to reproduce on Arch Linux host (Qt6) build at the same commits, so the bug lives in the Android-specific render/GL-init path, not Krita's cross-platform brush engine.

Also noted: **unplugging the laptop charger materially improves stylus reliability** — classic digitizer electrical-noise interference.

## Shipped fix (master, commit `6ef335bb0e` in `krita/krita/`)

`packaging/android/apk/src/org/krita/android/MainActivity.java` now overrides `dispatchTouchEvent`:

- When a stylus `ACTION_UP` arrives, buffer it and start a 200 ms timer.
- If a stylus `ACTION_DOWN` arrives within that window at a position <300 px from the buffered UP, discard both and forward a synthetic `ACTION_MOVE` instead.
- Otherwise the buffered UP is delivered (via timer expiry or on the next non-mergeable event).

Parameters: `STYLUS_DEBOUNCE_MS = 200`, `STYLUS_DEBOUNCE_DIST_PX = 300`.

Qt therefore sees one continuous `QTabletEvent` press+moves+release sequence for a stroke that ARC fragmented. No change to Krita's core input path.

## Debug branches (forked from master, rebase forward as needed)

- `debug/android-input-logging` — two commits on top of master:
  - `[JAVA-DIAG]` in `MainActivity` logs every MotionEvent (tool type, source, action, position, pressure).
  - `[TABLET-DIAG]` in `KisInputManager::eventFilterImpl` logs every tablet / mouse / touch / focus event with position and pressure.
  - `[DEBOUNCE]` logs inside the debounce path (buffered / merged / skip / timeout flush / early flush).
- `debug/android-canvas-setfocus` — `QTimer::singleShot(0, this, setFocus)` inside `KisOpenGLCanvas2::showEvent` on Android. Mirrors the existing hack in `libs/ui/input/wintab/drawpile_tablettester/tablettester.cpp`. Test results were inconclusive — parked, not merged.

To revive either: `git checkout <branch> && git rebase master`.

## How we diagnosed (reference for next session)

The fragmentation root cause was pinned down by comparing event counts at two layers during known-fragmented strokes:

| Layer | Events seen |
|---|---|
| Java (`dispatchTouchEvent`) | 13 ACTION_DOWN + 13 ACTION_UP + many ACTION_MOVE |
| Qt (`KisInputManager` canvas filter) | 3 `TabletPress` + 3 `TabletRelease` + thousands of `TabletMove` |

DOWN/UP mismatch at those counts meant ARC was emitting the spurious pairs at the Android layer already — the events reach Java faithfully; the bug is upstream of Qt entirely. Confirmed further by reproducing in Chrome Canvas (a Chrome web app, not Android-at-all).

The "complete loss" mode has zero events at the Java layer — ARC isn't dispatching to the app.

The "first-tap-dropped" mode has the tap in Java but no `TabletPress` in Qt — Qt Android QPA's first-contact registration race. The setFocus workaround on `debug/android-canvas-setfocus` was the best guess; inconclusive.

## Still open

- **First-stroke-after-New-Image invisible.** Observed with power cable unplugged (so not the fragmentation mode): both strokes reach Krita's canvas filter, Krita's undo stack holds both, but only one renders visibly. Pressure on the invisible one was actually *higher* than the visible one, so pressure-threshold rendering is not the explanation.
  - **Reproduces** on Android at baseline commit `b90b3b03de` — predates audio work, not caused by our commits. Also reproduces on the Docker-built APK (commit `0ee6b1322f`, built 2026-04-22), so it's not a quirk of any specific build toolchain.
  - **Does NOT reproduce** on Arch Linux host (Qt6) at the same commits (tested 2026-04-22). Rules out a cross-platform brush-engine / compositing bug.
  - **Not a render-only bug:** after saving, restarting the app, and reopening, only one stroke is present in the file (tested 2026-04-22). So the first stroke's pixels never reach the layer's paint device — the bug is in the paint-commit path, not the display path. This invalidates earlier "GL-init" hypothesis.
  - Suspect the Android-specific path between `KisToolFreehand` → stroke strategy → `KisPaintDevice` commit. Possibly: first stroke targets a transient/wrong paint device, or the first stroke's transaction is discarded, or the active layer isn't ready when the first stroke begins.
  - Next direction: log which paint device each stroke writes to, whether `KisPaintDevice::nonDefaultPixelArea` grows after stroke end, and whether the undo transaction actually commits to the layer.
- **Upstream bug report** to ChromeOS ARC about the fragmentation and complete-loss modes — not filed. Useful future work; would put users who don't have our debounce patch in a better position.

## Commits worth knowing (verify with `git log` since hashes change on rebase)

- `6ef335bb0e` — Android: merge spurious ACTION_UP/ACTION_DOWN bursts from ChromeOS ARC (on `master`)
- `d607cdfdf6` — Android diagnostic: log stylus events at Java and Qt layers (on `debug/android-input-logging`)
- `3011f01f05` — Android diagnostic: log debounce decisions in MainActivity (on `debug/android-input-logging`)
- `4e6cecf420` — Android: defer setFocus on canvas after show (on `debug/android-canvas-setfocus`, parked)
