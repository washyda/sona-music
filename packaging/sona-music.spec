%{!?package_version:%global package_version 0.2.12}
%global debug_package %{nil}

Name:           sona-music
Version:        %{package_version}
Release:        1%{?dist}
Summary:        Modern Qt 6 desktop music player for Navidrome and OpenSubsonic
License:        Apache-2.0

Obsoletes:      gpui-apple-music < 1.0
Provides:       gpui-apple-music = %{version}-%{release}

Requires:       qt6-qtbase
Requires:       qt6-qtbase-gui
Requires:       qt6-qtdeclarative
Requires:       qt6-qtmultimedia
Requires:       qt6-qtsvg

Source0:        sona-music
Source1:        sona-music.desktop
Source2:        sona-music.svg
Source3:        LICENSE

%description
Sona Music is a modern C++20 and Qt 6 Quick desktop player for Navidrome and
OpenSubsonic servers, featuring 160Hz GPU-accelerated rendering, a 3D vinyl
record shelf, Coverflow, synchronized dual-language lyrics, and system tray
integration.

%prep

%build

%install
install -Dm0755 %{SOURCE0} %{buildroot}%{_bindir}/sona-music
install -Dm0644 %{SOURCE1} %{buildroot}%{_datadir}/applications/sona-music.desktop
install -Dm0644 %{SOURCE2} %{buildroot}%{_datadir}/icons/hicolor/scalable/apps/sona-music.svg
install -Dm0644 %{SOURCE3} %{buildroot}%{_licensedir}/%{name}/LICENSE

%files
%license %{_licensedir}/%{name}/LICENSE
%{_bindir}/sona-music
%{_datadir}/applications/sona-music.desktop
%{_datadir}/icons/hicolor/scalable/apps/sona-music.svg

%changelog
* Sat Dec 19 2026 Sona Music contributors - 0.2.12-1
- Restore playback queues and positions per account and improve audio device switching
- Update Now Playing, animated cover colors, synchronized lyrics and window controls
- Add cache management and reduce memory use during startup, browsing and playback
- Fix asynchronous request cleanup and window teardown

* Thu Dec 10 2026 Sona Music contributors - 0.2.11-1
- Expose starredLoading/starredError state in LibraryController and add loading, empty, and retry fallbacks across RecordShelfView favorites and library tabs; update 3D shelf modelEpoch on rowsInserted
- Polish transcode resume state in PlayerController, reset album reload flag properly, and add empty/loading/error states and genre filter pill to CoverflowView
- Include follow-up review fixes across CoverImageProvider, LyricsController, PlayerController, SubsonicClient, and QML views

* Thu Dec 10 2026 Sona Music contributors - 0.2.10-1
- Fix C++ shutdown lifetime, thread-safety, and QQuickImageResponse::cancel() leak hazards across CoverImageProvider, CoverColorExtractor, and SubsonicClient
- Move saved credentials out of settings.ini into 0700/0600 atomic files, debounce volume persistence, strictly percent-encode Subsonic query parameters, and enforce Text.PlainText across metadata surfaces
- Harden PlayerController stream switching, pause-mode transcoded seeking, tail end-of-media replay, and mute/volume restore; fix LyricsController interlude detection and structured lyric parsing
- Add PlaylistListModel::get(int) for Coverflow playlists mode, fix SegmentedTabs binding overwrites, lazy-load RecordShelfView sub-views and fix rightmost vinyl sleeve hit-testing, fix reversed smoothstep shader edges, and harden single-instance runtime socket handling

* Sun Dec 06 2026 Sona Music contributors - 0.2.9-1
- Stabilize lyric click seek position in PlayerController to prevent stale pre-seek events, FFmpeg frame-boundary undershoots, and transcoded integer-second timeOffset truncation from briefly flashing the previous lyric line

* Sun Dec 06 2026 Sona Music contributors - 0.2.8-1
- Lazy-load rare/active-only lyrics subtrees (karaoke WordFlow, active glow, translation, interlude/intro breathing dots) via shared Component + Loader (~63% fewer QQuickItems per viewport)
- Gate smoothPosMs interpolation and QQuickWindow visibility to eliminate idle 10Hz scene-graph dirtying and FBO repaints
- Optimize lyrics viewport bokeh shader from 9-tap to 5-tap rotated cross and downsample ambient mesh backdrop to 256x144 @ 24 FPS
- Add O(1) sequential playback fast-path in LyricsController::updatePosition

* Sun Dec 06 2026 Sona Music contributors - 0.2.7-1
- Fix idle-resume return to active lyric (and intro top) after scrolling far away
- Sanitize invisible/control characters and blank lines in parsed lyrics and enforce Text.PlainText with balanced hover pill padding

* Sun Dec 06 2026 Sona Music contributors - 0.2.6-1
- Fix AppleLyricsView initial delegate width collapse, post-polish scroll alignment drift, and hover pill bounds on last/interlude lines
- Ensure fast reopening of NowPlayingView syncs activeTab and resets scroll-lock cleanly

* Sun Dec 06 2026 Sona Music contributors - 0.2.5-1
- Fix manual lyrics wheel/touchpad scroll lock so playback never interrupts user scrolling
- Upgrade lyrics transition to 160Hz differential spring-cascade physics, active OutBack scale pop, and single-pass viewport optical depth-of-field + smooth edge fade

* Sun Dec 06 2026 Sona Music contributors - 0.2.4-1
- Use authoritative track duration and server-side timeOffset seeking for transcoded streams so clocks, progress bars, and lyrics stay accurate

* Sun Dec 06 2026 Sona Music contributors - 0.2.3-1
- Upgrade Now Playing lyrics to 160Hz Apple Music experience (liquid cascade scroll, word-by-word karaoke sweep, focus depth & edge fade, inline intro/interlude breathing dots)
- Add flowing GPU ambient cover mesh shader backdrop in NowPlayingView

* Sun Dec 06 2026 Sona Music contributors - 0.2.2-1
- Release GPU scene graph resources on hide-to-tray and bound RHI atlas to 2048x1024
- Eliminate duplicate QQuickPixmapCache storage for 512px artwork and downscale color analysis
- Add 6-slot LIFO cover download queue with true request cancellation on scroll
- Remove QVariantMap heap allocations from 3D RecordShelf scrolling and paginate Songs library
- Preload next track cover artwork and lyrics 15s before track completion

* Sun Dec 06 2026 Sona Music contributors - 0.2.0-1
- Replace legacy Rust client with Qt 6 Quick Sona Music desktop client
- Add custom icon, 160Hz threaded rendering, and Linux system tray support
