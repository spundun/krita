# Multi-Track Audio for Krita — Feature Specification

**Target**: Upstream contribution to KDE Krita
**Author**: spundun (with Claude Code assistance)
**Started**: 2026-03-31
**Last updated**: 2026-04-17

---

## 1. Goal

Extend Krita's animation audio system from a single audio file per document to true multi-track audio with per-track controls and clip-level manipulation. Krita's existing code explicitly acknowledges the single-track limitation (`"//Only get first file for now and make that a producer..."` in `KisCanvasAnimationState.cpp`).

## 2. Design Principles

1. **Data model is engine-independent** — `KisAudioTrack`/`KisAudioClip`/`KisAudioTrackModel` compile and work without MLT (`HAVE_MLT=OFF`). Tracks persist and display in UI but produce no sound without MLT.

2. **Backward-compatible file format** — v1.1 documents load into the new model. Simple single-track documents save as v1.1 so older Krita versions can still open them. Multi-track documents save as v2.0.

3. **Deprecated shims** — Existing API (`getAudioTracks()`, `audioChannelFileName()`, `mediaInfo()`) kept as compatibility shims to avoid breaking Python scripting and other consumers.

4. **FFmpeg pre-mixing** — Multi-track audio is mixed into a single temp WAV via `ffmpeg amix` and fed to the proven single-producer MLT path. This was chosen over MLT Tractor/Playlist because `krita_play_chunk` custom producer properties (`start_frame`, `end_frame`, `speed`, `limit_enabled`) don't propagate through Tractor. The Tractor approach was attempted and abandoned: only the last track played, playback went to infinity, and looping broke.

5. **FFmpeg for recording** — Audio recording uses `ffmpeg -f alsa -i default` subprocess instead of Qt6 QMediaRecorder. Qt Multimedia didn't capture audio in the development environment (ChromeOS container with PipeWire — PulseAudio routing was broken, ALSA direct worked). FFmpeg also has no extra dependency since Krita already requires it.

6. **Minimal blast radius** — Prefer small, focused changes. Don't add features beyond what's needed. Don't clean up surrounding code in the same commits.

---

## 3. Architecture

### 3.1 Data Model (`libs/ui/audio/`)

```
KisAudioTrackModel (owned by KisDocument)
  └─ QVector<KisAudioTrack*>
       ├─ name, volume (0.0-1.0), muted, solo
       └─ QVector<KisAudioClip*>
            ├─ sourceFilePath
            ├─ timelineStartFrame (int)
            ├─ inPointSeconds (qreal)
            ├─ durationSeconds (qreal)
            └─ QUuid id
```

- **Solo logic**: If any track is soloed, only soloed tracks are audible. `isTrackAudible(index)` checks both mute and solo state.
- **Signals cascade**: clip `sigChanged` → track `sigClipChanged` → model `sigTracksChanged`.
- **Important**: `sigTracksChanged` fires on ALL changes (property, clip, structural). UI widget rebuild (which deletes/recreates widgets) must only connect to structural signals (`sigTrackAdded`/`sigTrackRemoved`), NOT `sigTracksChanged`. This was the root cause of a use-after-free crash: mute toggle → `sigTracksChanged` → widget rebuild → widget deleted while its own slot was still on the call stack.

### 3.2 KisDocument Integration

- `KisDocument::audioTrackModel()` — lazy-created, owned by document
- Old API (`getAudioTracks()`, `setAudioTracks()`, `getAudioLevel()`, `setAudioVolume()`) are shims that delegate to the model
- Clone logic copies the model in both REPLACE and CONSTRUCT modes

### 3.3 File Format (`plugins/impex/libkra/`)

**v1.1** (existing, single-track):
```xml
<audioClips>
  <Clip filePath="..." volume="..."/>
</audioClips>
```

**v2.0** (new, multi-track):
```xml
<audio_tracks version="2.0">
  <track id="0" name="Dialogue" volume="0.8" muted="false" solo="false">
    <clip id="{uuid}" source="/path/to/file.wav"
          timelineStart="24" inPoint="0.5" duration="2.5"/>
  </track>
</audio_tracks>
```

Format detection: first child element name — `audioClips` = v1.1, `audio_tracks` = v2.0.

### 3.4 Playback Engine (`libs/ui/KisPlaybackEngineMLT.cpp`)

- `setupFromTrackModel(KisAudioTrackModel *model)`:
  - Collects audible clips via `model->isTrackAudible()`
  - Single clip: direct path via `setupProducer()`
  - Multiple clips: FFmpeg `amix` into temp WAV, then `setupProducer()`
  - Empty/all-muted: `setupProducer(boost::none)` (no audio)

- **Mid-playback mute/solo**: Connected via `KisAudioTrackModel::sigTracksChanged`. Saves producer position before `StopAndResume`, remixes, then seeks new producer to saved position. Brief audio gap (~1-2s for multi-track remix) is acceptable.

- **Global mute** (titlebar): Works differently — sets MLT consumer volume to 0 directly, no producer rebuild, works instantly mid-playback.

### 3.5 Timeline UI (`plugins/dockers/animation/`)

- `KisAudioTrackContainerWidget` — Vertical container below animation frames view, inside a QSplitter
- `KisAudioTrackWidget` — One row per track: header (name, M/S buttons, volume slider) + painted clip rectangles
- Max height capped at 50px to avoid squeezing animation layers
- Import audio creates a new track + clip (additive, not replacing)
- Container only rebuilds widgets on `sigTrackAdded`/`sigTrackRemoved` (NOT `sigTracksChanged`)

### 3.6 Audio Recording (`plugins/dockers/animation/KisAudioRecorder`)

- FFmpeg subprocess: `ffmpeg -f alsa -i default -ac 1 -ar 44100 -y <output.wav>`
- Graceful stop: sends 'q' to stdin (finalizes WAV header)
- "Record Audio..." button in timeline titlebar toggles to "Stop Recording"
- On finish, creates new track from recorded file

---

## 4. What's Done

| # | Feature | Commit | Notes |
|---|---------|--------|-------|
| 1 | Data model (Clip, Track, TrackModel) | `7ca7911a4f` | Engine-independent, compiles without MLT |
| 2 | File format v2.0 + backward compat | `7ca7911a4f` | v1.1 load, v2.0 save/load, fallback |
| 3 | MLT engine multi-track (FFmpeg mix) | `15d9c30111`, `ab4740c7dd` | Replaced failed Tractor approach |
| 4 | Timeline UI (track widgets, splitter) | `69a82038f0` | M/S/volume controls, clip rectangles |
| 5 | Clip rectangle sizing | `7eb999e11b` | Uses document frame range |
| 6 | Audio recording | `cc3c326789`, `be5c309bf2` | FFmpeg subprocess, replaced Qt Multimedia |
| 7 | Import adds new tracks | `ab4740c7dd` | Not replacing existing |
| 8 | Mute crash fix | `7463a722d7` | Use-after-free from signal cascade |
| 9 | Per-track mute/solo | `bf2716de1d` | Rebuilds mix immediately; playhead resets to start (see tradeoffs doc) |
| 10 | Audio scrubbing | (pre-existing) | Already works — Krita's original `pushAudio`/`SEEK_PUSH_AUDIO` in MLT engine handles this. Our multi-track setup feeds into the same producer path. |
| 11 | Audio duration probing | `8c10119667` | ffprobe at import and record time; clip rectangles reflect real duration |
| 12 | Scrollable audio track container | `90d3813aae` | QScrollArea, max 150px, tracks scroll vertically |
| 13 | Horizontal scroll sync | `0b16e9d96e` | Audio tracks scroll with animation timeline |
| 14 | Solo button removed | `427ef4a34f` | Overkill for this context; data model kept |
| 15 | Clip size fix on initial display | `427ef4a34f` | Set initial frameWidth from frames view |
| 16 | Debug warnings cleaned up | `8d8948c1de` | Removed qWarning from setMute/setAudioVolume |
| 17 | Legacy media shim simplified | `542740aa2a` | Removed m_d->media from KisCanvasAnimationState |
| 18 | Video export includes all tracks | `1455e5892a` | Pre-mixes audible tracks, respects mute state |
| 19 | Undo/redo for add/remove track | `dc3b43262f` | KisProcessingApplicator + KUndo2Command. Mute/volume not yet undoable. |
| 20 | Clip dragging (same-track + cross-track) | `04c0afe9bb` | Container-level event filter (Kdenlive pattern), ghost preview, cross-track support |
| 21 | Clip timeline offset in playback | `04c0afe9bb` | FFmpeg adelay filter applies per-clip timelineStartFrame; unified FFmpeg path for all clips |
| 22 | Clip timeline offset in video export | `f8590b8767` | Same adelay+volume filter graph as playback engine |
| 23 | Undo/redo for clip drag | `99707e6286` | KisMoveAudioClipCommand, handles same-track + cross-track via sigClipDragged signal |
| 24 | Undo/redo for mute and volume | `2c98eaddac` | Signal→docker→command pattern, volume merges consecutive changes |
| 25 | Recording dialog (Ready/Recording/Review) | `f91870791c` | Modal dialog with record/stop/play/discard/use, replaces inline toggle |
| 26 | Waveform visualization | `96ccee851e` | FFmpeg decode to PCM, filled QPainterPath in clip rectangles |
| 27 | Audio files embedded in .kra | `37313c3b82` | Copied into ZIP archive on save, extracted to temp on load, backward compatible |
| 28 | Clip trim handles | `b325a37bf4` | Left/right edge drag, non-destructive, atrim in FFmpeg, waveform synced, undoable |
| 29 | Android audio recording via MediaRecorder JNI | `9cbd091e8d` | AAC/M4A into app cache; RECORD_AUDIO requested via QtAndroid::requestPermissionsSync; Qt5Multimedia not available so went via QAndroidJniObject |
| 30 | Android waveform + duration probe via libav | `2b7c083cf6` | APK ships no ffmpeg/ffprobe CLI; libavformat/libavcodec/libswresample are already linked by MLT. OGG duration fallback via stream->duration when format-level is 0 |
| 31 | Android content:// URI passthrough fix | `fe319c7a68` | KisAndroidFileProxy was copying non-content paths too, mangling destinations; now early-returns |
| 32 | Android Gradle heap bumped | `11990b87ad` | Default -Xmx2048m OOM'd zipflinger on ~580 MB of .so. Bumped to 4 GB, workers=1 |
| 33 | In-process libavfilter audio mix on Android | `5c5ee2e461` | Replaces ffmpeg CLI pre-mix. Same filter-graph string (atrim/asetpts/adelay/volume/amix) fed to avfilter_graph_parse2; writes 44.1kHz stereo s16le WAV for MLT |
| 34 | Android audio mixer runs off the GUI thread | (pending commit) | QtConcurrent::run + QFutureWatcher; generation counter discards stale results. Fixed a startup crash-loop on ChromeOS ARC where synchronous mix during .kra load collided with ARC's aggressive Activity lifecycle events |
| 35 | Record dialog timer legible on Android | `7238784c3e` | Use QFontInfo(font).pointSize() to resolve font size; bare QFont::pointSize() returns -1 when the system font was set in pixels (Android default), making "+6" render as ~5pt |
| 36 | Drop dead WRITE_EXTERNAL_STORAGE request | `aa00493b02` | Permission was requested at startup and ignored; grants no access on API 30+. Removed the runtime prompt; manifest declaration stays for older devices |
| 37 | Delete recovered autosave files after openDocument | `98f1035180` | Fixed exponential autosave growth (1→2→4→8→16 per relaunch) caused by (a) recovery dialog defaulting every item to checked and (b) recovered files never being cleaned up |
| 38 | Log MainActivity.onDestroy lifecycle reason | `a38c9c254f` | Diagnostic for the ARC-specific cases where onDestroy fires unexpectedly |

---

## 5. Known Issues & Gaps

### Functional gaps
- **Per-track mute/solo resets playhead** — Mute/solo triggers FFmpeg remix + StopAndResume which restarts playback from the beginning. Mid-playback mute without position reset is not achievable with current MLT architecture. See `MULTITRACK_AUDIO_TRADEOFFS.md`.
- **Mute/volume changes not undoable** — Widget lacks undo stack access. Would need signal plumbing through the docker (same pattern as clip drag's sigClipDragged).
- **Multiple clips per track** — Data model supports it. Cross-track drag can move clips between tracks, but there's no explicit "add second clip to existing track" UI action.

### UX gaps
- **Unified timeline pane** — Currently audio tracks and drawing layers are in separate panes (QSplitter). A more ergonomic approach would be a single scrollable pane where audio tracks and drawing layers coexist, similar to how video editors show all track types in one timeline. Deferred: too architecturally invasive for initial upstream contribution.
- **Waveform too small** — Waveform fills clip rect but looks squished vertically. Track height (32px) wastes space; reducing to ~22px would show 3 tracks instead of 2 in the timeline. Waveform should better fill available vertical space.
- **No playhead marker in audio tracks** — The playhead marker moves through drawing layers but not through the audio track area. Would be solved by a unified timeline pane, but could also be added independently as a vertical line synced to the animation frame.
- No track reordering UI
- **No clip trimming handles** — Clips should have draggable handlebars at left/right edges to adjust `inPointSeconds` and `durationSeconds`. The clip acts as a window into the source audio — trimming doesn't modify the source file, just adjusts what portion is visible/audible. Data model already supports `inPointSeconds`/`durationSeconds`.
- Track name is not user-editable in the UI
- **Trim handles not visually apparent** — Handle zones exist but have no visual indicator. Should show small grab bars or colored edges so users know they can drag to trim.
- **Touch/tablet UI** — Controls are sized for mouse interaction. Needs larger hit targets, touch-friendly handle zones, and consideration for stylus/finger input on tablet devices.
- **Import doesn't copy audio to project dir** — Audio is embedded in the .kra on save, but until then the clip references the original external file. If the user moves/deletes the source before saving, the audio is lost.

### Android-specific gaps
- **Recording format M4A/AAC, not WAV** — MediaRecorder JNI path emits AAC-in-MP4; desktop path emits WAV. Downstream consumers decode both via libav, so the visible difference is only in the recorded-file extension and (slightly) lossy encoding.
- **Recording may still capture silence on ChromeOS ARC** — Mic routing in ARC/Crostini is fiddly; requires verifying RECORD_AUDIO actually gets mic samples. Record dialog fires correctly and a file lands on disk; whether the samples are nonzero is the open question.
- **Timer digits tiny in record dialog** — Render at ~4-6 px on Android; point-size font sizing doesn't scale to device DPI.
- **Android build is Qt5-pinned** — Krita master reports 6.1.0-prealpha under Qt6 and 5.4.0-prealpha under Qt5 (same code). Android CI currently uses Qt5 via `teams/ci-artifacts/krita-android-*` tarballs. Qt6 upstream Android CI exists and is production-grade (ships Plasma Mobile + KDE Itinerary), but Krita's dep graph (~200 libs) would need rebuilding against Qt6 Android on new artifact registries. See MULTITRACK_AUDIO_TRADEOFFS.md §4.3.
- **Desktop still on ffmpeg CLI** — In-process libavfilter mixer works; would eliminate the ffmpeg/ffprobe CLI dep from Krita entirely if ported to desktop. Deferred to minimize regression risk; all desktop audio code is proven.
- **Video export broken** — "Unknown error" on Android. `KisVideoSaver` spawns ffmpeg CLI for both the audio premix and the final video encode, neither of which ship in the APK. Needs a libav-based path (reuse `KisAudioMixer` for audio; video encode is a separate libav muxer pipeline).
- **Export dialog folder-picker button is non-functional** — Next to the output filename field there's a folder-icon button that should open a directory selection dialog; on Android it renders as another plain text field. Likely Qt QFileDialog falling back to a text input on Android rather than Android's native document picker intent.
- **Startup layout flicker** — On app launch the window flickers through ~3 different layouts before settling (e.g. a white "Zoom level 37%" intermediate state). Cosmetic, not functional. Related to ARC window config events firing before Qt has finished laying out the main window, plus Krita's 8-second cold init pipeline showing progressively more complete views. Previously compounded into "flicker × recovered-doc-count" because each accumulated autosave opened another document — fixed by `98f1035180`. Residual single-pass flicker still remains.
- **Recovery dialog defaults every item to checked** — `KisAutoSaveRecoveryDialog.cpp:34` starts each `FileItem` with `checked=true`. Hitting OK without per-file unchecking recovers everything in the (scrollable) list. Mitigated in practice now that the cleanup fix prevents accumulation, but the UX is still surprising. Candidate upstream change: default to unchecked, force opt-in.

---

## 6. Key Decisions Log

| Date | Decision | Rationale |
|------|----------|-----------|
| 2026-03-31 | Scope: multi-track + basic UI first, defer recording | Smallest useful feature set for upstream |
| 2026-04-01 | MLT Tractor abandoned, FFmpeg amix adopted | Tractor didn't propagate krita_play_chunk properties |
| 2026-04-01 | Qt Multimedia abandoned, FFmpeg subprocess for recording | QMediaRecorder silent in ChromeOS container (PipeWire issue) |
| 2026-04-02 | Container widget connects only to structural signals | Prevents use-after-free from widget rebuild during property change slots |
| 2026-04-02 | Audio panel max 50px | User feedback: 128px was too much space |
| 2026-04-04 | Mid-playback mute deferred | Tried Tractor+hide, StopAndResume+seek, hot-swap — all failed. Mute resets playhead, accepted tradeoff. See MULTITRACK_AUDIO_TRADEOFFS.md |
| 2026-04-05 | Solo button removed from UI | Overkill; radio-button behavior adds complexity for little value in animation context |
| 2026-04-05 | Unified pane deferred | Too invasive for initial upstream contribution; two-pane + scroll sync works |
| 2026-04-05 | Undo/redo: add/remove track first, mute/volume deferred | Widget lacks undo stack access; needs signal plumbing |
| 2026-04-05 | Next priorities: clip dragging, then unified pane | Clip dragging is user-visible, portable to future pane architecture |
| 2026-04-05 | Container-level drag (Kdenlive pattern) | Event filter on track widgets; enables cross-track drag without rework |
| 2026-04-05 | Unified FFmpeg path for all clips | Removed single-clip special case; all clips go through adelay+amix filter graph |
| 2026-04-16 | Android recording via JNI MediaRecorder | Qt5 Android tarball in Krita CI doesn't include Qt5Multimedia. Qt5AndroidExtras IS available, so android.media.MediaRecorder via QAndroidJniObject was the short path. |
| 2026-04-16 | Android waveform decoding via libav programmatic API | ffmpeg/ffprobe CLI aren't in the APK. libavformat+libavcodec+libswresample are already linked via MLT; direct programmatic calls are ~80 LOC. |
| 2026-04-16 | Defer Krita Android Qt5 → Qt6 migration | Blocker is upstream artifact registry + whole-dep-chain rebuild, not code. Coordinated upstream project, not a session-scale fix. |
| 2026-04-17 | Android audio mix via in-process libavfilter | APK ships no ffmpeg CLI. libavfilter is available; reuse the desktop filter-graph string via avfilter_graph_parse2. Desktop keeps CLI path — blast-radius minimization. |
| 2026-04-17 | AVERROR_EOF from buffersrc_add_frame_flags is non-fatal | ffmpeg CLI handles this internally; our reimplementation has to treat downstream EOF (e.g., atrim finished) as "stop feeding this input", not failure. |
| 2026-04-17 | Drop startup WRITE_EXTERNAL_STORAGE request | Dead code on API 30+; no access gained. Krita's file I/O already uses SAF content:// URIs + the app's private dir. |
| 2026-04-17 | Delete recovered autosave files in checkAutosaveFiles | Pre-existing upstream bug: recovered files never cleaned up + dialog defaults to all-checked produced exponential autosave growth across relaunches. Amplified on Android by frequent onPause autosave triggers. |

---

## 7. Build & Test

```bash
# Configure (one-time)
cmake .. -DCMAKE_BUILD_TYPE=RelWithDebInfo -DBUILD_WITH_QT6=ON \
  -DALLOW_UNSTABLE=QT6 -DBUILD_TESTING=OFF \
  -DCMAKE_INSTALL_PREFIX=/tmp/krita-dev

# Build (NEVER use -j12, causes OOM on i5-1245U)
cd build && make -j4

# Install (required — Krita refuses to run from build dir)
make install

# Run
/tmp/krita-dev/bin/krita
```

**Note**: `/tmp/krita-dev/` is lost on reboot — run `make install` again after restart.

### Manual test checklist
- [ ] Import 2+ audio files → each gets its own track row
- [ ] Play → all unmuted tracks mix and play together
- [ ] Mute one track mid-playback → audio remixes without that track, resumes from same position
- [ ] Solo a track → only that track plays
- [ ] Save `.kra` → reopen → tracks preserved
- [ ] Open old single-audio `.kra` → loads into one track (backward compat)
- [ ] Record audio → new track created with recording
- [ ] Drag clip horizontally → clip moves to new position, audio plays at new offset
- [ ] Drag clip to different track → clip moves between tracks
- [ ] Export video with offset clips → audio in video respects clip positions
- [ ] Save `.kra` with offset clips → reopen → positions preserved
- [ ] Global mute (titlebar) → all audio muted instantly, no playback restart

---

## 8. File Map

### New files
| File | Purpose |
|------|---------|
| `libs/ui/audio/KisAudioClip.h/.cpp` | Clip data class |
| `libs/ui/audio/KisAudioTrack.h/.cpp` | Track data class |
| `libs/ui/audio/KisAudioTrackModel.h/.cpp` | Track collection + solo logic |
| `plugins/dockers/animation/KisAudioTrackWidget.h/.cpp` | Single track row UI |
| `plugins/dockers/animation/KisAudioTrackContainerWidget.h/.cpp` | Track container |
| `plugins/dockers/animation/KisAudioRecorder.h/.cpp` | FFmpeg-based recorder |
| `libs/ui/audio/KisAudioUndoCommands.h/.cpp` | Undo commands for add/remove track, mute, volume |
| `libs/ui/audio/KisAudioMixer.h/.cpp` | Android in-process libavfilter mixer (replaces ffmpeg CLI pre-mix on Android) |

### Modified files
| File | Changes |
|------|---------|
| `libs/ui/KisDocument.h/.cpp` | `audioTrackModel()`, deprecated shims |
| `libs/ui/KisPlaybackEngineMLT.h/.cpp` | `setupFromTrackModel()`, mid-playback remix, sigTracksChanged handler |
| `libs/ui/canvas/KisCanvasAnimationState.cpp` | Simplified setupAudioTracks, removed m_d->media |
| `libs/ui/animation/KisVideoSaver.cpp` | Multi-track audio export with FFmpeg pre-mix |
| `libs/ui/CMakeLists.txt` | Added audio source files |
| `libs/command/kis_command_ids.h` | Added AudioTrackVolumeCommandId |
| `plugins/impex/libkra/kis_kra_saver.cpp` | v2.0 XML schema |
| `plugins/impex/libkra/kis_kra_loader.cpp` | v2.0 loader + backward compat |
| `plugins/dockers/animation/KisAnimTimelineDocker.h/.cpp` | Splitter, import, record, scroll sync, undo commands |
| `plugins/dockers/animation/CMakeLists.txt` | New UI files; Qt5AndroidExtras link on Android |
| `libs/ui/KisAndroidFileProxy.cpp` | Content:// URI passthrough fix for real paths |
| `packaging/android/apk/AndroidManifest.xml` | Added RECORD_AUDIO uses-permission |
| `packaging/android/apk/gradle.properties` | Bumped -Xmx to 4 GB, workers.max=1 |
