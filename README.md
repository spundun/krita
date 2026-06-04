![Picture](https://krita.org/images/krita-logo-light.svg)

## About this fork

This is a personal fork of [Krita](https://krita.org). Upstream Krita's animation features include a single experimental audio track per document; this fork extends that into a full **multi-track audio system for animation**, working on both desktop (Linux/Qt6) and Android.

The intent of the work was to evaluate Krita as an alternative to apps like FlipaClip for layered animation audio (dialogue + foley + music) and to push the work toward something that could be contributed upstream.

### Highlights

**Multi-track audio (desktop + Android)**
- Engine-independent data model (`KisAudioTrack` / `KisAudioClip` / `KisAudioTrackModel`) under `libs/ui/audio/`
- `.kra` file format v2.0 with backward-compatible v1.1 loading; audio is now embedded in the ZIP archive instead of referenced by external path
- Timeline UI: per-track volume / mute, scrollable track container, horizontal scroll synced with the animation timeline
- Non-destructive clip editing: drag within and across tracks, draggable trim handles, waveform visualization
- Audio recording with a Ready / Recording / Review modal dialog (FFmpeg subprocess on desktop, replaces Qt Multimedia which doesn't capture under ChromeOS / PipeWire)
- Multi-track playback via FFmpeg `amix` pre-mix, chosen after the MLT Tractor approach failed for reasons documented in the tradeoffs doc
- Undo / redo across track add+remove, clip drag, mute, and volume changes
- Video export pre-mixes audible tracks and respects per-clip timeline offsets

**Android port**
- Recording via `android.media.MediaRecorder` through JNI — Krita's Android Qt5 CI tarball doesn't ship `Qt5Multimedia`, so the path goes through `QAndroidJniObject` instead
- In-process audio mix via **libavfilter** — the APK ships no `ffmpeg` CLI, so the desktop filter-graph string (`atrim + asetpts + adelay + volume + amix`) is parsed by `avfilter_graph_parse2` and run in-process
- Waveform decode and duration probing via libavformat / libavcodec / libswresample (no `ffprobe` in the APK either)
- Mixer runs off the GUI thread via `QtConcurrent::run` + `QFutureWatcher` with a generation counter for stale-result rejection — fixes an ARC startup crash-loop where synchronous mix during `.kra` load collided with ARC's aggressive Activity lifecycle events
- ChromeOS ARC **stylus debounce**: ARC was fragmenting a single continuous stroke into many spurious `ACTION_UP` / `ACTION_DOWN` pairs at the Android layer; merged in `MainActivity.dispatchTouchEvent` before Qt sees them
- Pre-existing upstream **autosave-recovery exponential-growth bug** diagnosed and fixed (recovered files were never cleaned up + the recovery dialog defaulted every item to checked → each relaunch doubled the autosave count)
- Misc: `content://` URI passthrough fix, `RECORD_AUDIO` runtime permission flow, Android-DPI font sizing for record-dialog timer, Gradle heap bump to fix zipflinger OOM during APK packaging

### Detailed documentation

- [`MULTITRACK_AUDIO_SPEC.md`](MULTITRACK_AUDIO_SPEC.md) — data model, file format, playback engine, completed feature list with commit hashes, known gaps, decisions log
- [`MULTITRACK_AUDIO_TRADEOFFS.md`](MULTITRACK_AUDIO_TRADEOFFS.md) — approaches tried and why each succeeded or failed: MLT Tractor, producer hot-swap, `hide`-property mute, consumer-volume mute-all; plus Android-specific tradeoffs (libav vs. ffmpeg CLI, Qt5 pin, Gradle heap, content:// handling, OGG duration fallback, autosave amplification)
- [`ANDROID_STYLUS_NOTES.md`](ANDROID_STYLUS_NOTES.md) — diagnosis of three distinct ChromeOS ARC stylus failure modes (fragmentation, complete loss, first-stroke-invisible) and the shipped debounce fix
- [`software_stack_research.md`](software_stack_research.md) — initial comparative study of open-source multimedia engines (MLT, GStreamer, PortAudio, libsndfile) that informed the engine choice

The docs were written as a working spec — they document the dead-ends along with what shipped, since one purpose was to preserve continuity across long-running development sessions.

---

The original upstream README follows.

---

| CI Name     | Master | Stable | Release |
| ------------------- | ---------------- | ------ | ------- |
| Pipeline | [![pipeline status](https://invent.kde.org/graphics/krita/badges/master/pipeline.svg)](https://invent.kde.org/graphics/krita/-/commits/master) | [![pipeline status](https://invent.kde.org/graphics/krita/badges/krita/5.2/pipeline.svg)](https://invent.kde.org/graphics/krita/-/commits/krita/5.2) | [![Latest Release](https://invent.kde.org/graphics/krita/-/badges/release.svg)](https://invent.kde.org/graphics/krita/-/releases) |

Note: Nightly builds are not covered by this table atm

Krita is a free and open source digital painting application. It is for artists who want to create professional work from start to end. Krita is used by comic book artists, illustrators, concept artists, matte and texture painters and in the digital VFX industry.

If you are reading this on GitHub, be aware that this is just a mirror. Our real code repository is provided by KDE: https://invent.kde.org/graphics/krita.git

![Picture](https://krita.org/images/hero-image-50.webp)

### Repository Status

For branch: `master`

| Freeze type    | Status                                                               |
|----------------|----------------------------------------------------------------------|
| Feature Freeze | freeze, features are not allowed                                     |
| String Freeze  | freeze, strings are not allowed                                      |


### User Manual
https://docs.krita.org/en/user_manual.html

### Development Notes and Build Instructions

Please follow [the online documentation](https://docs.krita.org/en/untranslatable_pages/building_krita.html).

Other developer guides, notes and wiki:

https://docs.krita.org/en/untranslatable_pages.html

Apidox:

https://api.kde.org/legacy/krita/html/index.html

### Bugs and Wishes

https://bugs.kde.org/buglist.cgi?bug_status=UNCONFIRMED&bug_status=CONFIRMED&bug_status=ASSIGNED&bug_status=REOPENED&list_id=1315444&product=krita&query_format=advanced

### Discussion Forum

* https://krita-artists.org/

### IRC channel

Most of the developers hang out here. If you are interested in helping with the project this is a great place to start.

libera.chat, #krita

### Project Website

https://www.krita.org

### Nightly builds

#### Unstable

* https://cdn.kde.org/ci-builds/graphics/krita/master/

#### Stable

* https://cdn.kde.org/ci-builds/graphics/krita/krita-5.2/

#### Developers builds

##### Linux build with debug symbols in Qt and Krita

1) Go to Jobs section of Krita's CI: https://invent.kde.org/graphics/krita/-/jobs
2) Search for the latest `linux-debug-weekly` job
3) Enter the job and click on Artifacts->Browse
4) Download the AppImage

##### Linux build with ASAN in Qt and Krita

1) Go to Jobs section of Krita's CI: https://invent.kde.org/graphics/krita/-/jobs
2) Search for the latest `linux-asan-weekly` job
3) Enter the job and click on Artifacts->Browse
4) Download the AppImage
5) Set up environment variable for ASAN:
    ```bash
        export ASAN_OPTIONS=new_delete_type_mismatch=0:detect_leaks=0
    ```
6) Run the AppImage in the modified environment

##### Windows build with ASAN in Qt and Krita

1) Go to Jobs section of Krita's CI: https://invent.kde.org/graphics/krita/-/jobs
2) Search for the latest `windows-asan-weekly` job
3) Enter the job and click on Artifacts->Browse
4) Download the .zip file
5) Open terminal
6) Set up environment variable for ASAN:
    ```
        set ASAN_OPTIONS=new_delete_type_mismatch=0:detect_leaks=0
    ```
7) Change working directory to `c:\path\where\you\downloaded\krita-5.3.0-prealpha-git12345\bin`.
   That is important, otherwise ASAN will not be able to locate llvm-symbolizer.exe and the
   backtraces generated by ASAN will not contain proper symbols.
    ```
        cd c:\path\where\you\downloaded\krita-5.3.0-prealpha-git12345\bin
    ```
8) Run krita
    ```
        krita.com
    ```

### License

Krita as a whole is licensed under the GNU Public License, Version 3. Individual files may have a different, but compatible license.

### AI Moratorium

Since the Krita developer community cannot currently find consensus on whether the use of AI tools to assist development is acceptable or not, we have decided to put a moratorium on the use of these tools until October 2026. 

The reason for pushing this off to October are:

1) if we'd allow the use of AI in development right now, the backlash from our users and supporters will be furious.
2) KDE as a whole does not have a policy in place, and if our policy would conflict with KDE's we'd potentially have to revert contributions made with AI
3) The development of AI itself might change for the better or the worse in the next period. Microsoft is already backtracking from their CoPilot brand. Acceptance of AI can change for better or worse. The environmental impact of AI could lessen.

Until we make a decision, the use of AI when working on Krita is not allowed.
