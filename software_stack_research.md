# **Architectural Framework for Multi-Track Audio Integration in Krita: A Comparative Study of Open-Source Multimedia Engines and High-Performance Timeline Strategies**

The evolution of Krita from a premier digital painting suite into a robust 2D animation platform necessitates a fundamental re-evaluation of its auditory infrastructure. While Krita provides an end-to-end solution for digital artists, its current animation audio features are widely regarded as experimental, often plagued by synchronization issues, playback artifacts, and a lack of non-linear editing capabilities.1 To reach parity with accessible yet powerful animation tools like FlipaClip, Krita must transition from a single-stream playback model to a comprehensive multi-track audio suite.4 This transition requires a sophisticated integration of open-source C++ libraries that respect the existing Qt/KDE architecture while delivering frame-accurate scrubbing, non-destructive clip manipulation, and high-performance waveform visualization.1

## **Structural Requirements for a Professional Animation Audio Suite**

The functional requirements for an upgraded audio engine in Krita are defined by the needs of professional animators who require precise timing between visual frames and auditory cues. Unlike a full Digital Audio Workstation (DAW), which focuses on complex signal processing and MIDI synthesis, an animation-centric audio suite prioritizes the temporal alignment of independent sound objects.8 The benchmark set by applications like FlipaClip includes a specific set of features that facilitate this workflow.

### **Functional Benchmarking Against FlipaClip**

FlipaClip’s success in the mobile animation market is largely attributed to its intuitive audio timeline, which supports up to six tracks on Android and eight on iOS.5 This multi-track capability allows animators to layer dialogue, sound effects (foley), and background music independently. Krita’s current implementation, which often struggles with single-file synchronization, must adopt a similar layered architecture to support professional workflows.3

| Feature Category | FlipaClip Implementation | Krita Current State (v5.2+) | Requirement for Professional Parity |
| :---- | :---- | :---- | :---- |
| **Track Count** | 6-8 tracks 5 | Single experimental stream 3 | Dynamically scalable multi-track |
| **Clip Slicing** | Position-based split 5 | Not supported | Non-destructive temporal slicing |
| **Recording** | Push-button mic input 5 | External setup required 11 | Integrated low-latency recording |
| **File Import** | wav, mp4, m4a, mp3 5 | Basic support via FFmpeg 11 | Wide format support (libsndfile/FFmpeg) |
| **Scrubbing** | Frame-locked 13 | Lagging and repetitive artifacts 3 | Hard-locked frame-accurate scrubbing |
| **Waveform** | Dynamic visualization 14 | Static/Limited display 14 | High-performance tiled visualization |

The ability to slice and move clips freely is the cornerstone of non-linear editing. In FlipaClip, a user can position the playhead and divide a clip into segments, which can then be manipulated as independent entities.5 This requires an underlying data model that treats audio as a set of references to source files with specific start and end offsets, rather than a continuous stream.15

## **Evaluation of C++ Audio Backends for Qt Integration**

Krita’s architecture, built on the KDE/Qt framework, demands a C++ audio library that is cross-platform, license-compatible (GPL), and capable of handling real-time synchronization without blocking the GUI thread.1 Several frameworks offer varying degrees of abstraction and performance.

### **The MLT Multimedia Framework (Media Lovin' Toolkit)**

The MLT framework is perhaps the most compelling candidate for Krita, given its existing integration into other major KDE projects like Kdenlive.16 MLT is designed specifically for non-linear video and audio editing, employing an object-oriented C API that maps directly to the needs of an animation timeline.15

The core of MLT is the **Tractor** object. In MLT parlance, a tractor is a multi-track container that coordinates multiple **Producers** (audio/video sources) across a series of tracks.15 This architecture provides a robust foundation for Krita's audio tracks. A **Playlist** within a track allows for back-to-back sequencing of clips, while the tractor manages the mixing of these tracks into a single output.15

| MLT Component | Role in Animation Audio | Technical Mechanism |
| :---- | :---- | :---- |
| mlt\_tractor | Multi-track Manager | Coordinates parallel tracks and transitions 15 |
| mlt\_playlist | Track Sequence | Manages serial arrangement of audio clips 15 |
| mlt\_producer | Audio Source | Handles decoding via FFmpeg or libav 15 |
| mlt\_filter | Gain/Normalization | Provides real-time volume and panning adjustments 18 |
| mlt\_consumer | Output Engine | Renders to soundcard or video file 15 |

The "Tractor" model is particularly advantageous for Krita because it supports non-destructive editing out of the box. When a user "slices" a clip on the timeline, Krita does not need to modify the underlying audio file. Instead, it creates two new mlt\_producer references with modified "in" and "out" points.15 This satisfies the requirement for independent clip manipulation while maintaining high performance.

### **Qtractor Engine Analysis**

As a dedicated multi-track sequencer, Qtractor offers a direct reference for how to implement a DAW-like engine using the Qt framework.8 Qtractor supports an unlimited number of tracks and overlapping clips per track, utilizing a non-destructive, non-linear editing paradigm.8 It leverages the JACK Audio Connection Kit and ALSA for low-latency audio on Linux, but its architecture is built around standard Qt classes, making it highly portable.8

For Krita, the modularity of Qtractor's engine is instructive. It utilizes libsndfile for reading and writing sampled sound and libsamplerate for seamless sample-rate conversion.8 The engine's support for "Ghost Tracks" and automation curves (linear, spline, and cubic) provides a roadmap for future advanced features in Krita’s animation workspace.8 However, unlike MLT, which is a library designed to be embedded, Qtractor is an application; the integration would require extracting the engine logic into a library format.

### **Low-Level Audio I/O Libraries**

If the Krita team chooses to build a custom engine rather than using a framework like MLT, several low-level libraries provide the necessary I/O and DSP primitives.

* **Miniaudio:** A single-header C library for audio playback and capture. Its simplicity makes it highly attractive for cross-platform applications.21  
* **PortAudio:** A cross-platform audio I/O library that has been a standard in the industry for decades. It is reliable but requires more boilerplate code than modern alternatives.21  
* **RtAudio:** Provides a common C++ interface for real-time audio I/O across Linux (ALSA/JACK), Windows (ASIO/WASAPI), and macOS (CoreAudio).23

The choice between a high-level framework (MLT) and a low-level library (PortAudio/RtAudio) involves a trade-off between development speed and granular control. Given Krita's current struggles with FFmpeg-based audio sync, a higher-level framework that abstracts the complexities of frame-accurate seeking and resampling (like MLT) may be more strategically sound.11

## **Timeline Widget Architecture and UI Integration**

The visual representation of a multi-track audio timeline requires a highly performant and interactive GUI. Krita’s existing animation timeline must be extended to accommodate multiple audio tracks with dragging, slicing, and waveform visualization capabilities.10

### **The Graphics View Framework (QGraphicsScene)**

For complex 2D graphical manipulation, the QGraphicsView framework is the standard within Qt.26 It provides a QGraphicsScene that can manage a large number of custom QGraphicsItem objects.27 This is ideal for an animation timeline where each audio clip is an item that can be moved, resized, and interacted with.7

In this architecture, the timeline is a QGraphicsView where the horizontal axis represents time (frames) and the vertical axis represents tracks.7 Each audio clip is a QGraphicsItem that stores metadata such as its source file path and temporal boundaries. This allows for fluid interaction:

1. **Moving Clips:** Dragging an item updates its TimelinePosition property, which the audio engine uses to re-calculate the mix.5  
2. **Slicing Clips:** A "slice" command at the playhead position divides one QGraphicsItem into two, each with adjusted in/out points.5  
3. **Lasso Selection:** QGraphicsScene natively supports "rubber-band" selection, allowing users to move groups of clips simultaneously.8

| UI Component | Qt Class | Implementation Responsibility |
| :---- | :---- | :---- |
| **Timeline Container** | QGraphicsView | Handles zooming, panning, and coordinate mapping 26 |
| **Timeline Surface** | QGraphicsScene | Manages clip items and handles collision/alignment 27 |
| **Audio Clip** | QGraphicsItem | Renders waveform and handles mouse events 7 |
| **Playhead** | QGraphicsLineItem | Visualizes the current time and handles scrubbing 7 |
| **Track Header** | QWidget | Displays track names, mute/solo buttons, and volume 7 |

### **Waveform Visualization Strategies**

A professional animator relies on the waveform to time frames to specific audio peaks. High-performance waveform rendering is critical, especially when the user is zooming in or out.14

One effective strategy is **Tiled Waveform Rendering**. In this model, the waveform is not drawn as a single long path, which would be memory-intensive. Instead, it is rendered into discrete pixmap tiles.31 As the user scrolls or zooms, only the visible tiles are rendered and cached.31 This approach ensures that the UI remains responsive even with multi-track, hour-long audio files.

Alternatively, Krita could utilize a plotting library like **QCustomPlot**, which is designed for high-performance 2D data visualization.32 QCustomPlot handles real-time data updates efficiently and includes built-in support for zooming and panning, which could significantly reduce the development time for the waveform display.30

## **Frame-Accurate Scrubbing and Synchronization**

Frame-accurate scrubbing is the most difficult technical hurdle in multimedia applications. It requires the audio engine to produce the exact sound samples corresponding to a single frame of animation, regardless of the speed or direction of movement.33

### **The Challenge of Asynchronous Seeking**

In many video frameworks, seeking is an asynchronous, non-blocking operation. While this is good for smooth video playback, it is problematic for frame-accurate animation.29 If an artist moves the playhead to frame 48, they must hear the audio precisely at frame 48 immediately. Lag or "repeating" artifacts occur when the audio buffer is not updated fast enough or when it fails to clear old data during a seek operation.3

Professional cinematic editors like Unreal Engine's Sequencer address this through **Synchronous Scrubbing**. When enabled, this option aligns the audio and animation frames exactly where the playhead is located, prioritizing alignment over scrubbing responsiveness.29 For Krita, this means the audio engine must be capable of:

1. **Fast Decoding:** Using FFmpeg’s libavcodec to rapidly seek to a specific timestamp.11  
2. **Synchronous Output:** A "push" model where the UI movement triggers an immediate audio buffer update.33  
3. **GOP Awareness:** Recognizing that video-based audio sources (like mp4) require decoding from the nearest I-frame to achieve accuracy.34

### **Mathematical Foundations of Sync**

To achieve frame-accuracy, Krita must maintain a strict mapping between the animation's frame rate ($F_fps$) and the audio's sample rate ($A_sr$). The sample index ($I_sample$) for any given frame ($N$) is calculated as:

$$
I_sample = N \times \frac{A_sr}{F_fps}
$$
Because $\frac{A_sr}{F_fps}$ is rarely an integer (e.g., $\frac{44100}{24} = 1837.5$), the engine must handle fractional sample offsets through interpolation to prevent "jitter" during playback.35 Using a high-quality resampling library like librubberband or libsamplerate is essential for maintaining audio fidelity during these conversions.8

## **Implementing the Recording Subsystem**

Push-button recording transforms Krita from an editor into an authoring tool. This requires a robust interface with the system's microphone and a low-latency path to the timeline.5

### **Audio Input and Latency Compensation**

Recording in a multi-track environment introduces the problem of **Input Latency**. There is a delay between when the sound enters the microphone and when it is processed and written to the project.20 To ensure that a "lip-sync" recording aligns with the animation, Krita must implement latency compensation.

| Latency Source | Mitigation Strategy |
| :---- | :---- |
| **Hardware Buffer** | Use low-latency APIs (ASIO, CoreAudio, JACK) 8 |
| **Software Processing** | Minimize DSP on the input path 35 |
| **Buffer Alignment** | Shift the recorded clip backward by the measured latency 20 |

Qtractor provides a model for this, allowing users to set a capture latency compensation (in frames) to ensure perfect alignment.20 Krita's implementation should automate this by measuring the round-trip latency of the system.

### **Real-Time Visualization during Recording**

As the user records, a live waveform should be generated on the timeline. This provides visual confirmation that the signal is being captured and allows the artist to see the timing relative to the animation frames.30 This requires a dedicated "Capture Thread" that feeds data to both the disk-writer and the UI-painter simultaneously.35

## **Integration Strategy with Krita’s Architecture**

Krita's existing codebase provides both opportunities and constraints for this integration. The application is currently undergoing a major transition to Qt 6, which influences the choice of multimedia backends.6

### **QtMultimedia vs. External Frameworks**

The QtMultimedia module provides basic audio and video functionality, but it is often criticized for its lack of low-level control and platform-specific inconsistencies.38 For a tool requiring frame-accurate, multi-track non-linear editing, QtMultimedia may be insufficient.38

| Framework | Pros for Krita | Cons for Krita |
| :---- | :---- | :---- |
| **QtMultimedia** | Native Qt API, minimal size 39 | Limited multi-track and scrubbing control 38 |
| **GStreamer** | Robust, excellent filter support 39 | Complex pipeline, large redistributable 38 |
| **FFmpeg/libav** | Industry standard, wide format support 11 | Low-level C API, high implementation overhead 11 |
| **MLT Framework** | Built for NLE, KDE-friendly 16 | Additional dependency, C-based API 15 |

Given Krita's history of using FFmpeg for animation export, a hybrid approach using **MLT as the primary engine** (which itself uses FFmpeg for decoding) is the most logical path.11 This allows Krita to leverage the high-level multitrack abstractions of MLT while maintaining the broad codec support of FFmpeg.

### **Threading and Real-Time Safety**

Real-time audio programming imposes strict constraints on the code that runs in the audio callback. This code must be **Deterministic**. It cannot perform operations that might block or have variable execution times, such as:

* Allocating memory (malloc, new).40  
* Acquiring mutexes or locks.40  
* Performing file I/O or system calls.40

Krita’s audio engine must separate the "Management Thread" (which handles GUI interaction and clip placement) from the "Audio Thread" (which handles mixing and output).35 Communication between these threads should use lock-free data structures, such as ring buffers, to ensure that audio playback never stutters, even when Krita is busy rendering a complex brush stroke.16

## **Data Persistence and Project Format**

Upgrading to a multi-track system will require changes to Krita's internal file format (.kra). Currently, Krita projects store animation metadata in XML.1 To support non-linear audio, the project file must now store a "manifest" of audio clips.

### **Proposed XML Schema for Multi-Track Audio**

A professional schema should follow the principles of the **MLT Tractor** or **Qtractor Session** formats.8

XML

\<audio\_tracks\>  
  \<track id\="1" name\="Dialogue" volume\="1.0" muted\="false"\>  
    \<clip id\="101" source\="voice\_take\_01.wav" timeline\_start\="24" in\_point\="0.5" duration\="2.5" /\>  
    \<clip id\="102" source\="voice\_take\_01.wav" timeline\_start\="120" in\_point\="10.0" duration\="1.5" /\>  
  \</track\>  
  \<track id\="2" name\="BGM" volume\="0.6" muted\="false"\>  
    \<clip id\="201" source\="background\_music.mp3" timeline\_start\="0" in\_point\="0" duration\="600" /\>  
  \</track\>  
\</audio\_tracks\>

This structure allows for "Importing Multiple Files" into the same or different tracks, "Slicing" (by creating separate entries with different in\_point and duration), and "Moving Clips Freely" (by changing timeline\_start).5

## **Advanced Synchronization: Dealing with Variable Frame Rates**

Krita projects are often exported at standard frame rates (24, 30, 60 fps), but during the creative process, an animator may experiment with different speeds.11 The audio engine must adapt to these changes dynamically.

If Krita's project FPS is changed from 24 to 12, the audio clips should not "stretch" in pitch unless the user explicitly requests it. Instead, the temporal mapping must be re-calculated so that a clip starting at frame 24 now starts at frame 12, maintaining its absolute time position.8 Conversely, if the user wants to "slow down" the animation and the audio simultaneously, the engine must use a time-stretching algorithm like WSOLA (Waveform Similarity Overlap-Add) provided by librubberband to change the tempo without affecting the pitch.8

### **Handling Audio Artifacts during Scrubbing**

User reports in Krita communities frequently mention "corrupted" and "repeating" sounds during scrubbing.3 This is often due to the "Cut-and-paste" audio scrubbing method, where short buffers are played repeatedly as the user moves the playhead.42 A more modern approach is **Timeline Stretching Audio Scrubbing**, which uses time-stretching algorithms to play the audio at the speed of the user's mouse movement.42 This creates a more natural "analog-like" scrubbing experience, similar to what is found in high-end video editors like Premiere Pro or Kdenlive.16

## **Strategic Roadmap for Development**

Based on the research and evaluation of the available frameworks, a tactical roadmap for Krita’s audio upgrade is proposed.

### **Phase 1: Engine Foundation (MLT Integration)**

The first phase should focus on replacing the current experimental audio backend with the MLT framework.15 This involves:

* Implementing the mlt\_tractor as the primary multitrack controller.  
* Developing a C++ wrapper for the MLT C API that adheres to Krita's coding standards and utilizes QScopedPointer for resource management.25  
* Ensuring cross-platform stability by bundling the necessary MLT and FFmpeg shared libraries.11

### **Phase 2: Timeline UI and Clip Manipulation**

Once the engine is stable, the UI must be rebuilt using the QGraphicsView framework.26

* Create a KisAudioTrack widget that acts as a container for audio clips.  
* Implement KisAudioClipItem (subclass of QGraphicsItem) to represent individual segments.7  
* Add "Slice" and "Merge" functionality to the context menu of these items.5  
* Implement "Snapping" logic to ensure that clips can be easily aligned to frame boundaries or other clips.44

### **Phase 3: High-Performance Visualization**

To provide the visual feedback necessary for professional work, the waveform display must be optimized.

* Implement tiled pixmap rendering to handle long audio files without GUI lag.31  
* Add a "Background Waveform Generation" process that pre-calculates waveform data when a file is imported, storing it in a temporary cache.31  
* Integrate "Ghost Track" visualization, allowing the waveform of one track to be faintly visible on another to assist with sync.8

### **Phase 4: Recording and Latency Management**

The final phase introduces authoring capabilities.

* Integrate RtAudio or miniaudio for cross-platform audio capture.21  
* Implement an "Audio Recording Docker" with a standard record/stop interface.5  
* Add automated latency calibration to ensure that recorded audio is perfectly aligned with the animation frames.20

## **Addressing Cross-Platform and Distribution Challenges**

Krita’s cross-platform nature (Windows, macOS, Linux, and Android) presents unique challenges for audio distribution.1

### **The FFmpeg Licensing and Bundling Issue**

Krita has already made significant strides in bundling a subset of FFmpeg to simplify the user experience.11 This bundled version supports modern codecs like AV1, VP9, and VP8.11 To support the full range of audio formats (mp3, aac, etc.) while respecting licensing constraints, Krita must continue to provide a clear path for users to "link" to a full FFmpeg binary if the bundled version is restricted.11

### **OS-Specific Backend Optimization**

On Linux, Krita should prioritize the JACK and ALSA backends for professional users who require low-latency performance.8 On Windows, the engine should utilize WASAPI (Windows Audio Session API) for a modern, low-latency path that does not require the user to install specialized ASIO drivers.8 On macOS, CoreAudio remains the gold standard.6 The chosen framework (MLT) or library (RtAudio) must handle these transitions transparently.23

## **Final Conclusion on System Architecture**

To upgrade Krita’s audio features to a level comparable with FlipaClip, the development team must move beyond "experimental" single-stream audio and embrace a non-linear, multi-track architecture. The **MLT framework** provides the most viable path forward, offering a ready-made "Tractor" and "Playlist" model that integrates naturally with Krita’s KDE-based architecture.

By combining the MLT engine with a **QGraphicsScene-based timeline** and **tiled waveform visualization**, Krita can deliver a professional-grade audio suite. This system will not only support the basic "import, slice, and move" workflow but will also provide the frame-accurate scrubbing and recording features essential for high-end 2D animation. This architectural shift will finally eliminate the audio lag and corruption issues that have hindered Krita’s animation community, positioning the application as a formidable competitor in the professional animation market.

#### **Works cited**

1. Graphics / Krita · GitLab \- KDE Invent, accessed April 1, 2026, [https://invent.kde.org/graphics/krita](https://invent.kde.org/graphics/krita)  
2. GitHub \- KDE/krita: Krita is a free and open source cross-platform application that offers an end-to-end solution for creating digital art files from scratch built on the KDE and Qt frameworks., accessed April 1, 2026, [https://github.com/kde/krita](https://github.com/kde/krita)  
3. Audio help : r/krita \- Reddit, accessed April 1, 2026, [https://www.reddit.com/r/krita/comments/ds6qh2/audio\_help/](https://www.reddit.com/r/krita/comments/ds6qh2/audio_help/)  
4. FlipaClip: Draw 2D Animation \- Apps on Google Play, accessed April 1, 2026, [https://play.google.com/store/apps/details?id=com.vblast.flipaclip\&hl=en](https://play.google.com/store/apps/details?id=com.vblast.flipaclip&hl=en)  
5. Adding Audio to your Animation \- FlipaClip Knowledge Base, accessed April 1, 2026, [https://support.flipaclip.com/article/58-adding-audio-to-your-animation](https://support.flipaclip.com/article/58-adding-audio-to-your-animation)  
6. Qt (software) \- Wikipedia, accessed April 1, 2026, [https://en.wikipedia.org/wiki/Qt\_(software)](https://en.wikipedia.org/wiki/Qt_\(software\))  
7. hasielhassan/QtEditorialTimelineWidget: Non linear editor timeline widget for python Qt bindings \- GitHub, accessed April 1, 2026, [https://github.com/hasielhassan/QtEditorialTimelineWidget](https://github.com/hasielhassan/QtEditorialTimelineWidget)  
8. Qtractor \- An Audio/MIDI multi-track sequencer, accessed April 1, 2026, [https://www.qtractor.org/](https://www.qtractor.org/)  
9. Qtractor Manual & How-To's \- OlderGeeks.com, accessed April 1, 2026, [https://www.oldergeeks.com/downloads/files/qtractor-manual-and-howtos.pdf](https://www.oldergeeks.com/downloads/files/qtractor-manual-and-howtos.pdf)  
10. How to Add Audio to a Project in Krita \- Step-by-Step Animation Guide \- YouTube, accessed April 1, 2026, [https://www.youtube.com/watch?v=3ri5vpd4GK0](https://www.youtube.com/watch?v=3ri5vpd4GK0)  
11. Render Animation \- Krita Manual, accessed April 1, 2026, [https://docs.krita.org/en/reference\_manual/render\_animation.html](https://docs.krita.org/en/reference_manual/render_animation.html)  
12. Adding Audio for Free \- FlipaClip Knowledge Base, accessed April 1, 2026, [https://support.flipaclip.com/article/68-adding-audio-for-free](https://support.flipaclip.com/article/68-adding-audio-for-free)  
13. FlipaClip: Draw 2D Animation \- Apps on Google Play, accessed April 1, 2026, [https://play.google.com/store/apps/details?id=com.vblast.flipaclip](https://play.google.com/store/apps/details?id=com.vblast.flipaclip)  
14. How to import audio in Krita (Timeline Syncing) \- YouTube, accessed April 1, 2026, [https://www.youtube.com/watch?v=ic5Ef86GZAg](https://www.youtube.com/watch?v=ic5Ef86GZAg)  
15. Documentation \- MLT, accessed April 1, 2026, [https://www.mltframework.org/docs/framework/](https://www.mltframework.org/docs/framework/)  
16. mikeroyal/Audio-and-Video-Editing-Guide \- GitHub, accessed April 1, 2026, [https://github.com/mikeroyal/Audio-and-Video-Editing-Guide](https://github.com/mikeroyal/Audio-and-Video-Editing-Guide)  
17. MLT Multimedia Framework 7.8.0 Free Download, accessed April 1, 2026, [https://mlt-media-lovin-toolkit.soft112.com/](https://mlt-media-lovin-toolkit.soft112.com/)  
18. mlt/NEWS at master · mltframework/mlt \- GitHub, accessed April 1, 2026, [https://github.com/mltframework/mlt/blob/master/NEWS](https://github.com/mltframework/mlt/blob/master/NEWS)  
19. How to decode audio streams in C/C++ using libav\* | Étienne Paul André, accessed April 1, 2026, [https://etiand.re/posts/2025/01/how-to-decode-audio-streams-in-c-cpp-using-libav/](https://etiand.re/posts/2025/01/how-to-decode-audio-streams-in-c-cpp-using-libav/)  
20. An Audio/MIDI multi-track sequencer \- Downloads \- Qtractor, accessed April 1, 2026, [https://www.qtractor.org/qtractor-downloads.html](https://www.qtractor.org/qtractor-downloads.html)  
21. A list of open-source C++ libraries \- cppreference.com, accessed April 1, 2026, [https://en.cppreference.com/w/cpp/links/libs.html](https://en.cppreference.com/w/cpp/links/libs.html)  
22. What open-source C++ audio libraries do you all recommend in 2024? I'm just looking for something that plays multiple audio files and music. No 3D sound needed. \- Reddit, accessed April 1, 2026, [https://www.reddit.com/r/gameenginedevs/comments/1bz6r9o/what\_opensource\_c\_audio\_libraries\_do\_you\_all/](https://www.reddit.com/r/gameenginedevs/comments/1bz6r9o/what_opensource_c_audio_libraries_do_you_all/)  
23. C++ Audio Library Options (2018) \- Superpowered, accessed April 1, 2026, [https://superpowered.com/audio-library-list](https://superpowered.com/audio-library-list)  
24. libmlt-7.22.0-bp156.1.6 \- SUSE Package Hub \-, accessed April 1, 2026, [https://packagehub.suse.com/packages/libmlt/7\_22\_0-bp156\_1\_6/](https://packagehub.suse.com/packages/libmlt/7_22_0-bp156_1_6/)  
25. 442578 – Krita crashes after the mp4 file is created. \- KDE Bug Tracker, accessed April 1, 2026, [https://bugs.kde.org/show\_bug.cgi?id=442578](https://bugs.kde.org/show_bug.cgi?id=442578)  
26. The Qt Graphics View Framework. | Qt Training Services \- LearnQt, accessed April 1, 2026, [https://www.learnqt.guide/qt-graphics-view-framework](https://www.learnqt.guide/qt-graphics-view-framework)  
27. QGraphicsScene Class | Qt Widgets | Qt 6.11.0, accessed April 1, 2026, [https://doc.qt.io/qt-6/qgraphicsscene.html](https://doc.qt.io/qt-6/qgraphicsscene.html)  
28. qgraphicsscene.cpp source code \[qtbase/src/widgets/graphicsview/qgraphicsscene.cpp\] \- Codebrowser, accessed April 1, 2026, [https://codebrowser.dev/qt5/qtbase/src/widgets/graphicsview/qgraphicsscene.cpp.html](https://codebrowser.dev/qt5/qtbase/src/widgets/graphicsview/qgraphicsscene.cpp.html)  
29. Sequencer Cinematic Editor Unreal Engine \- Epic Games Developers, accessed April 1, 2026, [https://dev.epicgames.com/documentation/en-us/unreal-engine/sequencer-cinematic-editor-unreal-engine](https://dev.epicgames.com/documentation/en-us/unreal-engine/sequencer-cinematic-editor-unreal-engine)  
30. umutonuryasar/Signal-Processing-Toolbox \- GitHub, accessed April 1, 2026, [https://github.com/umutonuryasar/Signal-Processing-Toolbox](https://github.com/umutonuryasar/Signal-Processing-Toolbox)  
31. waveform.h Example File | Qt Multimedia| Felgo Documentation, accessed April 1, 2026, [https://felgo.com/doc/qt5/qtmultimedia-multimedia-spectrum-app-waveform-h/](https://felgo.com/doc/qt5/qtmultimedia-multimedia-spectrum-app-waveform-h/)  
32. Qt Plotting Widget QCustomPlot \- Introduction, accessed April 1, 2026, [https://www.qcustomplot.com/](https://www.qcustomplot.com/)  
33. How to Perform Scrubbing \- Win32 apps | Microsoft Learn, accessed April 1, 2026, [https://learn.microsoft.com/en-us/windows/win32/medfound/how-to-perform-scrubbing](https://learn.microsoft.com/en-us/windows/win32/medfound/how-to-perform-scrubbing)  
34. DirectShow \- DTSMediaSoft, accessed April 1, 2026, [https://dtsmedia.co.uk/pages/directshow.htm](https://dtsmedia.co.uk/pages/directshow.htm)  
35. Realtime audio application, improving performance \- Stack Overflow, accessed April 1, 2026, [https://stackoverflow.com/questions/26832382/realtime-audio-application-improving-performance](https://stackoverflow.com/questions/26832382/realtime-audio-application-improving-performance)  
36. Qt-Audio-Spectrum-Analyzer/Qt\_code/mainwindow.cpp at master \- GitHub, accessed April 1, 2026, [https://github.com/danielholanda/Qt-Audio-Spectrum-Analyzer/blob/master/Qt\_code/mainwindow.cpp](https://github.com/danielholanda/Qt-Audio-Spectrum-Analyzer/blob/master/Qt_code/mainwindow.cpp)  
37. 291632 – multimedia/qt6-multimedia: QtMultimedia should prefer FFmpeg to GStreamer \- FreeBSD Bugzilla, accessed April 1, 2026, [https://bugs.freebsd.org/bugzilla/show\_bug.cgi?id=291632](https://bugs.freebsd.org/bugzilla/show_bug.cgi?id=291632)  
38. Qt Multimedia GStreamer backend \- Qt Documentation, accessed April 1, 2026, [https://doc.qt.io/qt-6/qtmultimedia-gstreamer.html](https://doc.qt.io/qt-6/qtmultimedia-gstreamer.html)  
39. QtMultimedia, FFMpeg, Gstreamer: comparing multimedia frameworks | UlduzSoft, accessed April 1, 2026, [https://www.ulduzsoft.com/2016/06/qtmultimedia-ffmpeg-gstreamer-comparing-multimedia-frameworks/](https://www.ulduzsoft.com/2016/06/qtmultimedia-ffmpeg-gstreamer-comparing-multimedia-frameworks/)  
40. C++ Standard Library for Real-time Audio \- Timur Doumler \- ADC21 \- YouTube, accessed April 1, 2026, [https://www.youtube.com/watch?v=vn7563IAQ\_E](https://www.youtube.com/watch?v=vn7563IAQ_E)  
41. Making music: Architecting realtime audio development with QML \- DevDes 2021 \- Qt, accessed April 1, 2026, [https://www.qt.io/resources/videos/making-music-architecting-realtime-audio-development-with-qml-devdes-2021](https://www.qt.io/resources/videos/making-music-architecting-realtime-audio-development-with-qml-devdes-2021)  
42. Timeline stretching implementation of audio scrubbing · Issue \#1098 · mltframework/mlt, accessed April 1, 2026, [https://github.com/mltframework/mlt/issues/1098](https://github.com/mltframework/mlt/issues/1098)  
43. How to install FFMpeg into Krita and export animations \- YouTube, accessed April 1, 2026, [https://www.youtube.com/watch?v=9WouIDzsO0s](https://www.youtube.com/watch?v=9WouIDzsO0s)  
44. KDE Applications 19.04.0 Full Log Page, accessed April 1, 2026, [https://kde.org/announcements/changelogs/applications/19.04.0/](https://kde.org/announcements/changelogs/applications/19.04.0/)  
45. How To Download FFMPEG For Krita \- Exporting Animations Tutorial \- YouTube, accessed April 1, 2026, [https://www.youtube.com/watch?v=gLb1rGZu7AY](https://www.youtube.com/watch?v=gLb1rGZu7AY)
