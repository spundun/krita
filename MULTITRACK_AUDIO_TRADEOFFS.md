# Multi-Track Audio — Technical Tradeoffs & Lessons Learned

**Last updated**: 2026-04-17

This document captures approaches we tried, what failed, what we learned, and the tradeoffs between different solutions. It exists to prevent re-exploring dead ends.

---

## 1. The `krita_play_chunk` Constraint

### What it does
`krita_play_chunk` is Krita's custom MLT producer (in `libs/ui/KisMLTProducerKrita.cpp`). It wraps a standard `avformat` producer and adds:

1. **Range wrapping (looping)**: In `producer_get_frame`, it calls `restrict_range(POSITION, FRAME_START, FRAME_END)` which does modulus wrapping. This makes audio loop within the animation playback range. Without this, audio plays once and then silence.

2. **Variable speed**: `scale_audio_frequency` scales the audio sample rate based on a `speed` property, enabling variable-speed playback with pitch adjustment.

3. **Custom properties**: `start_frame`, `end_frame`, `speed`, `limit_enabled` — set by `StopAndResume` destructor and `sigPlaybackRangeChanged`.

### Why it matters
Krita's playback engine (`KisPlaybackEngineMLT`) expects `krita_play_chunk` as the **outermost producer** connected to the consumer. The consumer callback (`mltOnConsumerFrameShow`) reads the frame position from the producer's output frame and uses it to drive animation display. The looping behavior of `krita_play_chunk` is what makes both audio and animation frame numbers wrap within the playback range.

### Key insight
`krita_play_chunk` was designed for single-producer use. It assumes it controls the top-level frame position. This assumption breaks when placed inside a Tractor.

---

## 2. Approaches Tried

### 2.1 MLT Tractor with `krita_play_chunk` per track (FAILED — twice)

**Attempt 1** (commit `15d9c30111`, later replaced by `ab4740c7dd`):
- Created `Mlt::Tractor` with one `krita_play_chunk` per track
- Added `Mlt::Transition("mix")` between tracks for audio mixing

**Attempt 2** (2026-04-04, uncommitted):
- Same Tractor approach but with `hide` property for per-track mute
- Added `propagateToTrackProducers()` to copy start_frame/end_frame/speed to per-track producers

**Failure modes (both attempts identical):**
1. **Playhead goes to infinity** — The Tractor maintains its own position counter that increments monotonically. In `tractor_get_frame`, it stamps `mlt_frame_set_position(frame, mlt_producer_position(self))` — overriding whatever the child producers set. Even though each `krita_play_chunk` wraps its internal position, the Tractor's output frame has the unwrapped position. The consumer callback reports this raw position, so the animation playhead never loops.

2. **Only last track played** (attempt 1) — Missing or incorrect `mix` transitions. Fixed in attempt 2 by adding `Mlt::Transition("mix")` with `sum=1` and `always_active=1` between adjacent tracks.

3. **Mute via `hide` property didn't work** (attempt 2) — Set `hide=2` on track producers. The audio from "muted" tracks continued playing. Root cause not fully diagnosed — possibly the `hide` property needs to be on the multitrack's track entry, not on the producer connected to it, or `krita_play_chunk`'s frame generation interferes with the hide check.

**Root cause**: Architectural mismatch. The Tractor and `krita_play_chunk` both want to be the outermost producer controlling frame position. They cannot coexist in this role.

**What would fix this**: Either (a) modify `krita_play_chunk` to be Tractor-aware (propagate its wrapped position to the Tractor), or (b) implement range wrapping at the Tractor level, or (c) have downstream consumers apply modular arithmetic to the Tractor's position. All are significant changes.

### 2.2 FFmpeg pre-mixing (WORKS for audio, problematic for mid-playback changes)

**Implementation** (commit `ab4740c7dd`):
- Collect audible clips from the track model
- Run `ffmpeg -filter_complex "amix=inputs=N:duration=longest:normalize=0"` to mix into temp WAV
- Feed result to `setupProducer()` which creates a single `krita_play_chunk`

**What works:**
- Multi-track audio plays correctly with looping and speed
- All `krita_play_chunk` properties work because it's the outermost (only) producer
- Single-track case uses the legacy path directly (no FFmpeg needed)

**What doesn't work:**
- The mix is baked at setup time. Changing mute/solo requires re-running FFmpeg and replacing the producer.
- Replacing the producer mid-playback requires stopping and restarting the consumer (`StopAndResume`), which resets the playhead to the beginning.

### 2.3 Mid-playback mute via `StopAndResume` + seek (FAILED — multiple attempts)

**Attempt 1**: Save `producer->position()` before StopAndResume, seek new producer after StopAndResume. **Failed** — StopAndResume destructor calls `pullConsumer->connect_producer()` then `pullConsumer->start()`, which overrides the seek.

**Attempt 2**: Save `animationInterface->currentTime()`, scope StopAndResume in a block, seek after block. **Failed** — same issue, consumer restart overrides producer position.

**Attempt 3**: Inline StopAndResume logic, seek between `connect_producer` and `start()`. **Failed** — position still resets. Likely the consumer's read-ahead thread or `connect_producer` itself resets the producer position internally.

**Root cause**: MLT's consumer restart is designed to start fresh. There is no supported way to stop a consumer, rebuild the producer graph, and resume from the same position. The consumer always begins pulling from the producer's initial state after `start()`.

### 2.4 Consumer volume toggle (WORKS — limited)

**Implementation**: Set `pullConsumer->set("volume", 0.0)` or `pushConsumer->set("volume", 0.0)`.

**What works:**
- Instant, no playback interruption, no position reset
- This is exactly how global mute (titlebar) works — proven, reliable
- Works for single-track mute/unmute

**Limitation:**
- Consumer volume is global — it affects ALL audio, not individual tracks
- For multi-track: can only mute/unmute everything at once
- Cannot selectively mute track 2 while keeping tracks 1 and 3 audible

---

## 3. Untried Approaches

### 3.1 Producer hot-swap on running consumer

**Idea**: Instead of StopAndResume, replace the producer on the running consumer:
1. Run FFmpeg to create new mix (excluding muted tracks)
2. Create new `krita_play_chunk` from new mix file
3. Copy `start_frame`/`end_frame`/`speed`/`limit_enabled` from old producer
4. Seek new producer to current animation frame
5. Lock consumer, call `connect_producer(newProducer)`, unlock

**Expected complexity**: MLT docs say `mlt_service_connect_producer` has no internal locking — caller must use `mlt_service_lock()`/`mlt_service_unlock()`. Risk of race condition with consumer's read-ahead thread if locking is incorrect.

**Result (2026-04-04)**: Implemented and tested. Code compiled and ran but **did not solve the position reset** — the consumer still restarted from the beginning despite the seek. The hot-swap itself may have worked (no crash), but the consumer's read-ahead thread appears to pull from position 0 regardless of where the producer was seeked. Abandoned in favor of Fallback A.

### 3.2 Modular position in downstream components

**Idea**: Let the Tractor's position go to infinity, but have all downstream components (animation state, timeline UI, playhead display) apply `position % range` to wrap it.

**Pros**: Tractor would work for mixing, `hide` property would work for mute.
**Cons**: Invasive change touching many files. Every consumer of frame position would need modification. Could have subtle bugs where some component forgets to wrap. The animation system's existing looping logic would need reworking. Essentially fighting against krita_play_chunk's design.

### 3.3 Extend `krita_play_chunk` to support Tractor-like mixing internally

**Idea**: Add multi-file support to `krita_play_chunk` itself — it would internally manage multiple avformat producers, mix them, and handle hide/mute natively.

**Pros**: Single producer, position wrapping works, mute is internal.
**Cons**: Significant modification to core Krita code. `krita_play_chunk` would become much more complex. May not be accepted upstream.

### 3.4 Use MLT `mix` transition with `in`/`out` points instead of Tractor

**Idea**: Instead of Tractor, chain producers with `mix` transitions directly. Unclear if MLT supports this topology for >2 tracks.

**Status**: Not explored.

---

## 4. Current Solution & Alternatives Considered

### CHOSEN: Mute resets playhead (Fallback A)
- Per-track mute triggers FFmpeg remix + StopAndResume
- Playback restarts from the beginning of the playback range
- Simple, reliable, no risk
- UX: noticeable but functional — user clicks mute, audio restarts from beginning with the muted track removed
- **Implemented in commit `bf2716de1d`**

### Considered but rejected: Mute deferred to next playback start (Fallback B)
- Per-track mute button changes model state and visual appearance immediately
- Audio continues unchanged during current playback session
- On next play press, the correct mix (with muted tracks excluded) is built
- UX: confusing — button appears toggled but audio doesn't change until replay

### Considered but rejected: Consumer volume mute-all (Fallback C)
- Single-track mute: consumer volume 0 (instant, like global mute)
- Multi-track any mute: consumer volume 0 (silences everything)
- On next play, correct mix is built
- UX: muting one track silences all tracks during current playback
- **Was implemented and tested** — works for single-track but useless for multi-track since it silences everything

### Considered: Drop mute/solo entirely
- Remove mute buttons, assume all tracks are always audible
- Simplest possible approach, zero complexity
- Rejected: mute has enough value to justify the playhead reset tradeoff

---

## 5. Open Questions

1. **Why doesn't MLT Tractor support looping?** MLT is designed for video editing (Kdenlive, Shotcut), where timelines are linear — you play from start to end, not in a loop. Krita's use case (looping animation preview) is unusual for MLT. The `krita_play_chunk` producer was specifically created to add looping behavior that MLT doesn't natively provide.

2. **Does MLT support hot-swapping producers on a running consumer?** The C API suggests it's possible with locking, but no examples found in Kdenlive/Shotcut source code. They always stop the consumer before modifying the producer graph.

3. **Could we use `mlt_producer_set_in_and_out` on a Tractor for range limiting?** MLT in/out points cause the producer to return silence/blank after the out point, but they don't cause looping. The `eof=continue` setting generates silence, not a loop. Would need custom handling.

4. **Audio-only vs audio+video**: MLT producers/consumers handle both audio and video frames. Krita only uses the audio side — it generates its own video frames independently. The `krita_play_chunk` producer generates audio frames (or silent frames), and the consumer callback tells Krita which animation frame to display. This asymmetry (Krita controls video, MLT controls audio timing) is what makes the position wrapping so critical.

---

## 6. Undo/Redo Considerations

### What's undoable
- Add/remove audio track — via `KisAddAudioTrackCommand`/`KisRemoveAudioTrackCommand`, pushed through `KisProcessingApplicator`
- `KisAudioTrackModel` gained `takeTrack(index)` (remove without delete) and `insertTrack(index, track)` for non-destructive undo ownership

### What's NOT undoable (yet)
- Mute toggle and volume changes — `KisAudioTrackWidget` directly calls `track->setMuted()`/`track->setVolume()`. The widget doesn't have access to `KisProcessingApplicator` (needs image pointer). Would need either:
  - Signal from widget → docker → applicator (plumbing)
  - Pass image/applicator reference into the widget
  - Use `KisDocument::undoStack()` directly (simpler but different pattern from rest of Krita)

4. **Audio-only vs audio+video**: MLT producers/consumers handle both audio and video frames. Krita only uses the audio side — it generates its own video frames independently. The `krita_play_chunk` producer generates audio frames (or silent frames), and the consumer callback tells Krita which animation frame to display. This asymmetry (Krita controls video, MLT controls audio timing) is what makes the position wrapping so critical.

---

## 7. Android-specific Tradeoffs

On Android, the ffmpeg(1) / ffprobe(1) CLI binaries aren't shipped in the APK, and sandboxed apps can't rely on `fork`/`exec` for arbitrary processes. Every place the desktop path `QProcess`-spawned `ffmpeg` needed a replacement. We used the libav* shared libraries (already loaded at runtime by MLT's avformat backend) via their programmatic API.

### 7.1 Audio recording: JNI `android.media.MediaRecorder` over Qt multimedia

**Chosen**: On Android, `KisAudioRecorder` wraps `android.media.MediaRecorder` via `QAndroidJniObject` and emits an M4A/AAC file. Desktop keeps the `QProcess ffmpeg -f alsa` path.

**Why not Qt5 `QAudioInput`**: Krita's Android Qt5 tarball (from `teams/ci-artifacts/krita-android-*`) ships `Qt5Core`, `Qt5Gui`, `Qt5AndroidExtras`, etc. but **no `Qt5Multimedia`**. Rebuilding that tarball with the Multimedia module enabled is multi-hour work and would require pushing a new artifact version to the registry.

**Why not Qt6 `QAudioSource`**: Krita Android is Qt5-pinned (see §7.3). Qt6 multimedia on Android is mature, but we can't use it without flipping the platform.

**Tradeoff**: MediaRecorder emits M4A/AAC (lossy), while desktop's `ffmpeg -f alsa` emits PCM WAV (lossless). Downstream consumers (import → MLT via libavformat) decode both transparently, so the difference is user-invisible except for file extension and a small quality delta. If `Qt5Multimedia` becomes available (or Krita Android moves to Qt6), `QAudioInput`/`QAudioSource` → raw PCM → WAV could restore parity.

### 7.2 Audio decode & mix: libav* programmatic API over ffmpeg CLI

**Chosen**: `KisAudioMixer` replicates the desktop filter-graph string (atrim + asetpts + adelay + volume + amix) and runs it in-process via `avfilter_graph_parse2`, using `abuffer` sources (one per clip) and an `abuffersink`. Output is PCM S16LE WAV at 44.1 kHz stereo, fed to MLT like the desktop-mixed WAV. Waveform generation and duration probing likewise use `avformat_open_input` + `avcodec` + `swresample` in-process instead of `ffmpeg -f s16le` / `ffprobe`.

**Why not bundle ffmpeg in the APK**: Android restricts exec of binaries outside `nativeLibraryDir`, and fork/exec is increasingly guarded on newer API levels. Bundling ffmpeg as a native lib and dlopen'ing its entry points would work, but duplicates what libav already provides.

**Tradeoff**: Upstream `ffmpeg` has decades of corner-case handling we have to reproduce. Examples we hit or expect to hit:
- `av_buffersrc_add_frame_flags` returning `AVERROR_EOF` when a downstream filter (e.g. `atrim` at its end point) has signaled it's done. Must be treated as "stop feeding this input," not as failure. Missed this in the first version — every right-edge trim produced "mix failed" on Android.
- Packet timestamp rescaling between container time_base and encoder time_base (addressed via `av_packet_rescale_ts`)
- Audio format negotiation at the buffersink (have to set `sample_fmts`, `ch_layouts`, `sample_rates` lists via `av_opt_set_int_list` or the sink picks the wrong format)
- Draining: at end-of-input we explicitly send nullptr packets to the decoder, signal EOF to each buffersrc, drain the sink, then drain the encoder. Getting all four flush points right took iteration.

**Reuse win**: The filter-graph string syntax is identical to the CLI invocation. We build the same `[in0]atrim=start=X:end=Y,asetpts=PTS-STARTPTS,adelay=MS|MS,volume=V[a0]; … amix=inputs=N:duration=longest:normalize=0[out]` string and pass it to `avfilter_graph_parse2`, so the mix semantics are byte-close to the CLI.

**Why desktop didn't migrate yet**: Desktop `ffmpeg` subprocess path works, is proven, and any libav* bug in the new mixer would regress working functionality. Android was the stronger forcing function. A future PR could retire the CLI path on desktop too.

### 7.3 Qt5 pin on Android

Krita master's `CMakeLists.txt` branches on Qt major version: `KRITA_VERSION_STRING = 6.1.0-prealpha` under Qt6, `5.4.0-prealpha` under Qt5 — same code, different Qt bindings. Android CI (`build-tools/ci-scripts/android.yml:54`) hardcodes `--platform Android/$KDECI_ANDROID_ABI/Qt5/Shared`, so every APK Krita ships today is the Qt5 branch.

Upstream KDE's Android-Qt6 infrastructure is already production-grade:
- `invent.kde.org/sysadmin/ci-images/android-qt69-ci` and `android-qt610-ci` Docker images exist
- `invent.kde.org/sysadmin/ci-utilities/gitlab-templates/android-qt6.yml` is listed alongside Linux/Windows/macOS Qt6 templates, no "experimental" caveat
- `craft-android-qt6-googleplay-apks.yml` is used by Plasma Mobile and KDE Itinerary to publish to Google Play

**Krita-specific blockers for Qt6 Android**:
1. Krita's dep graph (~200 libs: FFmpeg, OpenEXR, OpenColorIO, OpenJPEG, libraw, libheif, Vc, Quazip, GMic, LittleCMS, …) is cached as Qt5 prebuilt tarballs in `teams/ci-artifacts/krita-android-<abi>`. Moving to Qt6 requires:
   - Creating new artifact registries (`teams/ci-artifacts/krita-android-qt6-<abi>`)
   - Rebuilding every dep from source against Qt6 Android, per ABI (x86_64 + arm64-v8a + armeabi-v7a). First CI run is hours per ABI.
2. Some source-level Qt5→Qt6 fixes (e.g., `QDebug` incomplete-type errors surface under Qt5's thinner transitive includes; Qt5-only APIs like `QRegExp`)
3. `android.yml` platform string flip `Qt5/Shared` → `Qt6/Shared`

That's a coordinated upstream project, not a session-scale change. Our Android audio work therefore had to target Qt5 APIs (`QAndroidJniObject` instead of Qt6's `QJniObject`, `QtAndroid` namespace instead of Qt6 forms).

### 7.4 Gradle heap defaults & APK zipflinger OOM

Default `org.gradle.jvmargs=-Xmx2048m` (in Qt's `_install/src/3rdparty/gradle/gradle.properties` template, which `androiddeployqt` copies into the APK project) OOM'd `com.android.zipflinger.Compressor.deflate` when packaging Krita's ~580 MB of `.so` files. Root cause: `workers.max=3` parallel compressors each held `NoCopyByteArrayOutputStream` buffers for large libs inside the same daemon heap.

**System RAM was never the bottleneck** — `free -h` showed 5-8 GB free throughout. The JVM's own `-Xmx` cap was the ceiling.

**Fix**: Bumped `Xmx` to 4 GB and dropped `workers.max` to 1 (serialized packaging). Two files edited:
- `packaging/android/apk/gradle.properties` (Krita's template, tracked in git)
- `_install/src/3rdparty/gradle/gradle.properties` (Qt's template, comes from the Qt5 deps tarball — **not tracked**, gets re-populated when `_install/` is rebuilt from scratch)

The Qt template is what actually ends up in the APK project during `androiddeployqt`. If someone does a clean `_install/` rebuild, they'll need to re-apply the heap bump (or upstream the fix to Qt, or have Krita's build-android-package.py overwrite gradle.properties after androiddeployqt runs).

**Why this wasn't a problem before**: Previous runs were incremental — gradle's content-hashed packaging only re-compressed .so files that changed. Our cmake reconfigure (from adding `find_package(FFmpeg ...)` to `libs/ui/CMakeLists.txt`) triggered full re-compression. The newer NDK (r22b → 27.2) also produces larger DWARF debug sections, compounding peak memory.

### 7.5 Content:// URI handling

ChromeOS ARC's file picker returns `content://org.chromium.arc.volumeprovider/...` URIs when the user selects a file from the Crostini shared folder. `libavformat` and `QFile` on Android both handle them, but the handling paths differ:

- `QFile::copy(content://…, dest)` works via Qt's Android file-engine plumbing.
- `avformat_open_input` does not understand `content://`.

`KisAndroidFileProxy::getFileFromContentUri()` copies the content-URI resource into `QStandardPaths::CacheLocation` and returns the cached real path. **Latent bug fixed**: the function unconditionally ran the copy even when given a real file path. For a non-content path, `QFile::fileName()` returned the full path, so the destination became `cache/ + "/" + full_path` — a malformed double-path. Copy failed silently and the caller got an empty string. This surfaced when the Android mixer started writing a WAV to a real path and `setupProducer` ran it through the proxy. Fixed with an early-return for non-`content://` inputs.

### 7.6 OGG/Vorbis container-level duration

`avformat_find_stream_info()` populates `fmtCtx->duration` from the container's metadata. For OGG/Vorbis, this is often 0 — duration has to be read from the Vorbis stream's granule positions (`stream->duration` × `stream->time_base`). `probeFileDuration` now falls back to stream-level duration when format-level is 0. Without this, OGG clips imported with `durationSeconds=0`, and `KisAudioTrackWidget::clipRect`'s "unknown duration" branch stretched the clip to span the whole document range.

### 7.7 Autosave recovery accumulation bug

Observed pattern: each Krita relaunch produced exactly 2× the number of autosave files of the previous launch (1 → 2 → 4 → 8 → 16). Two pre-existing upstream defects compound:

1. **`KisAutoSaveRecoveryDialog.cpp:34` defaults every `FileItem` to `checked=true`.** The user sees a scrollable list. Items off-screen are still checked. Hitting OK recovers everything.
2. **`KisApplication::checkAutosaveFiles` never deletes recovered files.** Files NOT checked get deleted (line 1180), but files that DO get recovered stay on disk. The in-memory document generates its own fresh autosave under a new filename; the source file is now redundant but survives and reappears in the next launch's recovery dialog.

Product: every launch recovers the previous launch's autosaves (N of them) → N new in-memory documents → N new autosave filenames. The original N stay on disk too. The dialog now shows 2N candidates. Repeat.

Fix: delete the source file after `openDocument` returns in the recovery loop. The in-memory doc's pause-autosave will write a fresh one.

**Why Android made it obvious.** The amplification condition is "many autosaves created per session." On desktop, users save explicitly (`KisDocument.cpp:1102` calls `removeAutoSaveFiles` on save) so autosaves rarely stick around long enough to compound. On Android, every `onPause` triggers an autosave, and ARC's aggressive focus/window events pause the Activity frequently. Our audio changes also increased the rate: every `sigTracksChanged` (from drag/trim/load) ultimately marks the document modified, so the next pause writes a fresh autosave. One 5-minute Android session can easily produce 10+ autosave events on the same document — enough that the dialog's "all checked" default becomes a foot-gun on the very next launch.

**Why it wasn't reported upstream.** Desktop users rarely build up autosaves; Android users are a small minority; the exponential doesn't become visually obvious until ~5+ launches without a proper save; and users who hit it probably just wiped the autosave directory rather than filing a bug.

### 7.8 WRITE_EXTERNAL_STORAGE runtime request is dead code on modern Android

`krita/main.cc` called `QtAndroid::requestPermissionsSync({"android.permission.WRITE_EXTERNAL_STORAGE"})` at startup, ignored the result apart from a debug log, and proceeded regardless. On API 30+ (Android 11) the permission grants no additional access — scoped storage is mandatory, user file I/O goes through SAF `content://` URIs (which need no permission, the picker grants the URI), and app-private storage is always accessible. The only thing the call did on modern Android was briefly add `GrantPermissionsActivity` to the transition list (usually rejected as no-op when already granted). Removed the runtime request; the manifest declaration stays so pre-Android-11 devices can still opt in if anything ever asks.
