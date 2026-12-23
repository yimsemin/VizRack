// -*- mode: c++ -*-
// Single source of truth for every user-facing string in the Windows UI layer.
//
//   VIZRACK_STR(Id, "English", "한국어")
//
// The macro is expanded three times (enum, English table, Korean table), so a
// row that is missing a column does not compile. Add a row here and fill BOTH
// languages; never write a raw L"..." literal in a menu, dialog or overlay.
//
// "{}" markers are std::format placeholders filled by the caller. Percent signs
// are literal. Keep entries grouped by the screen they belong to.

// ── Application / generic ────────────────────────────────────────────────────
VIZRACK_STR(AppName,                    "VizRack", "VizRack")
VIZRACK_STR(DialogTitleUnhandledError,  "Unhandled error", "처리되지 않은 오류")
VIZRACK_STR(DialogTitleStartupFailed,   "VizRack failed to start", "VizRack 시작 실패")
VIZRACK_STR(MsgComInitFailed,           "COM initialization failed.", "COM 초기화에 실패했습니다.")
VIZRACK_STR(MsgUnknownError,            "An unknown error occurred.", "알 수 없는 오류가 발생했습니다.")

// ── Capture state (shown in the window title) ────────────────────────────────
VIZRACK_STR(CaptureStopped,       "Stopped", "중지")
VIZRACK_STR(CaptureDisconnected,  "Disconnected", "연결 끊김")
VIZRACK_STR(CaptureConnecting,    "Connecting", "연결 중")
VIZRACK_STR(CaptureRunning,       "Capturing", "캡처 중")
VIZRACK_STR(CaptureBackoff,       "Waiting to reconnect", "재연결 대기")
VIZRACK_STR(CaptureUnknown,       "Unknown", "알 수 없음")

// ── Window title ────────────────────────────────────────────────────────────
VIZRACK_STR(TitleCheckingDevice,   "Checking output device", "출력 장치 확인 중")
VIZRACK_STR(TitleFrontLrMetering,  "Front L/R metering", "Front L/R 측정")

// ── Menu bar ────────────────────────────────────────────────────────────────
VIZRACK_STR(MenuFile,              "File", "파일")
VIZRACK_STR(MenuView,              "View", "보기")
VIZRACK_STR(MenuHelp,              "Help", "도움말")
VIZRACK_STR(MenuPlugin,            "Plug-in", "플러그인")

// ── View menu ───────────────────────────────────────────────────────────────
VIZRACK_STR(MenuOutputDevice,      "Output device", "출력 장치")
VIZRACK_STR(MenuFollowDefault,     "Follow the Windows default output", "Windows 기본 출력 자동 추적")
VIZRACK_STR(MenuAlwaysOnTop,       "Always on top", "항상 위")
VIZRACK_STR(MenuBorderless,        "Hide window border", "창 테두리 숨김")
VIZRACK_STR(MenuShowOverlayText,   "Show overlay text", "화면 안내 문구 표시")
VIZRACK_STR(MenuOpacity,           "Opacity", "투명도")
VIZRACK_STR(MenuLanguage,          "Language", "언어")
VIZRACK_STR(MenuLanguageAuto,      "Automatic", "자동")
VIZRACK_STR(MenuLanguageEnglish,   "English", "English")
VIZRACK_STR(MenuLanguageKorean,    "한국어", "한국어")
VIZRACK_STR(MenuExit,              "Exit", "종료")
VIZRACK_STR(DeviceDefaultSuffix,   " (default)", " (기본)")

// ── Plug-in menu ────────────────────────────────────────────────────────────
VIZRACK_STR(MenuPluginUseAutoDetect, "Auto-detect and use", "자동 검색하여 사용")
VIZRACK_STR(MenuPluginPickFile,      "Choose VST3 file...", "VST3 파일 선택...")
VIZRACK_STR(MenuPluginPickFolder,    "Choose VST3 bundle folder...", "VST3 번들 폴더 선택...")
VIZRACK_STR(MenuPluginInstallPage,   "Open the official install page...", "공식 설치 페이지 열기...")
VIZRACK_STR(MenuPluginProperties,    "Properties...", "속성 보기...")
VIZRACK_STR(MenuHelpGithub,          "Open the GitHub repository", "GitHub 저장소 열기")
VIZRACK_STR(MenuAbout,               "About VizRack", "VizRack 정보")
VIZRACK_STR(MenuCredits,             "Credits", "크레딧")

// ── Built-in plug-in display names ──────────────────────────────────────────
VIZRACK_STR(PluginNameOscilloscope,  "Oscilloscope", "오실로스코프")
VIZRACK_STR(PluginNameArtVisualizer, "Art Visualizer", "아트 비주얼라이저")
VIZRACK_STR(PluginNameCampfire,      "Campfire", "캠프파이어")
VIZRACK_STR(PluginNameSpectrum3d,    "Classic Cascade", "클래식 캐스케이드")
VIZRACK_STR(PluginNameJoyDivision,   "Joy Division", "Joy Division")
VIZRACK_STR(PluginNameStarGuitar,    "Star Guitar", "Star Guitar")
VIZRACK_STR(PluginNameRhythmRipple,  "Rhythm Ripple", "리듬 리플")
VIZRACK_STR(PluginNameCumulativeSpectrum, "Cumulative Spectrum", "누적 스펙트럼")

// ── VST3 file picker ────────────────────────────────────────────────────────
VIZRACK_STR(PickerFolderTitleFmt,  "Select the {} .vst3 bundle folder", "{} .vst3 번들 폴더 선택")
VIZRACK_STR(PickerFileTitleFmt,    "Select {} VST3", "{} VST3 선택")
VIZRACK_STR(PickerFilterVst3,      "VST3 module (*.vst3)", "VST3 모듈 (*.vst3)")
VIZRACK_STR(PickerFilterAllFiles,  "All files", "모든 파일")

// ── Plug-in properties dialog ────────────────────────────────────────────────
VIZRACK_STR(PluginPropertiesVersion,  "Version", "버전")
VIZRACK_STR(PluginPropertiesEdition,  "Edition", "에디션")
VIZRACK_STR(PluginPropertiesFile,     "File", "파일")
VIZRACK_STR(PluginPropertiesNotFound,
    "Not found yet — select or auto-detect this plug-in first.",
    "아직 찾지 못했습니다 — 먼저 이 플러그인을 선택하거나 자동 검색하세요.")

// ── About / Credits dialogs ─────────────────────────────────────────────────
VIZRACK_STR(AboutDescription,
    "A lightweight portable visualizer that reacts to whatever is playing on Windows.\n"
    "It only reads sound through WASAPI shared loopback and never touches the playback path.",
    "Windows에서 재생 중인 음악에 반응하는 가벼운 포터블 비주얼라이저입니다.\n"
    "WASAPI 공유 loopback으로 소리를 읽기만 하며 재생 경로에 개입하지 않습니다.")
VIZRACK_STR(CreditsIntro,
    "Some built-in visualizers take after a designer, artist or era. The names and works\n"
    "below stay with their owners and are not covered by VizRack's MIT License.",
    "일부 내장 비주얼라이저는 특정 디자이너·아티스트·시대를 모티브로 합니다. 아래의 이름과\n"
    "작품은 각 권리자에게 귀속되며 VizRack의 MIT License 적용 대상이 아닙니다.")

// ── MessageBox: opening a browser / URL ─────────────────────────────────────
VIZRACK_STR(DialogTitleBrowserFailed,     "Could not open browser", "브라우저 열기 실패")
VIZRACK_STR(MsgInstallPageOpenFailed,     "Could not open the official install page.", "공식 설치 페이지를 열지 못했습니다.")
VIZRACK_STR(MsgDefaultBrowserOpenFailed,  "Could not open the default browser.", "기본 브라우저를 열지 못했습니다.")

// ── MessageBox: plug-in errors (titles only; detail text stays English) ─────
VIZRACK_STR(DialogTitlePortableStorage,     "Portable storage is not writable", "포터블 저장소 쓰기 불가")
VIZRACK_STR(DialogTitleBuiltinStartFailed,  "Built-in visualizer failed to start", "내장 플러그인 시작 실패")
VIZRACK_STR(DialogTitleVst3LoadFailed,      "VST3 load failed", "VST3 로딩 실패")
VIZRACK_STR(DialogTitleSupportedPluginMissing, "Supported plug-in not found", "지원 플러그인을 찾지 못함")
VIZRACK_STR(DialogTitleIncompatibleVst3,    "Incompatible VST3", "호환되지 않는 VST3")

// ── "Supported plug-in required" dialog ─────────────────────────────────────
VIZRACK_STR(DialogTitlePluginRequired, "Supported plug-in required", "지원 플러그인 필요")
VIZRACK_STR(DialogBodyPluginRequiredFmt,
    "{} was not found. Install a Windows x64 VST3 plug-in first.\n\n"
    "[Yes] Open the official install page\n"
    "[No] Pick a .vst3 file you already installed\n"
    "[Cancel] Choose later from the Plug-in menu",
    "{}을(를) 찾지 못했습니다. 먼저 Windows x64 VST3 플러그인을 설치해야 합니다.\n\n"
    "[예] 공식 설치 페이지 열기\n"
    "[아니요] 이미 설치한 .vst3 파일 직접 선택\n"
    "[취소] 나중에 플러그인 메뉴에서 선택")

// ── Shared overlay hints (right-click control captions) ─────────────────────
VIZRACK_STR(HintRightClickOptions, "RIGHT CLICK: OPTIONS", "우클릭: 옵션")
VIZRACK_STR(InspiredBy, "Inspired by {}", "영감의 출처 · {}")
VIZRACK_STR(MenuColorPalette, "Color palette", "색상 팔레트")
VIZRACK_STR(MenuSelectedPalette, "{} (selected)", "{} (선택됨)")
VIZRACK_STR(MenuSettingValue, "{} · {}", "{} · {}")
VIZRACK_STR(MenuVisualizerOptions, "Visualizer options…", "시각화 옵션…")
VIZRACK_STR(MenuRestoreVisualizerDefaults, "Restore default options", "기본 옵션 복원")

// ── Oscilloscope view ──────────────────────────────────────────────────────
VIZRACK_STR(ScopeTitleHistory,   "Oscilloscope · Time history", "오실로스코프 · 시간 기록")
VIZRACK_STR(ScopeTitleWaveform,  "Oscilloscope · Instant waveform", "오실로스코프 · 순간 파형")
VIZRACK_STR(ScopeOverlayRates, "{} Hz · {}", "{} Hz · {}")
VIZRACK_STR(ScopeFrameRateValue, "{} FPS", "초당 {}프레임")
VIZRACK_STR(ScopePlaySomeAudio,  "Play some audio to see it here", "시스템 소리를 재생해 보세요")
VIZRACK_STR(ScopeMenuModeWaveform,  "Instant waveform", "순간 파형")
VIZRACK_STR(ScopeMenuModeHistory,   "Time history (~15 s)", "시간 기록 (약 15초)")
VIZRACK_STR(ScopeMenuScaleSmall,    "Small (50%)", "작게 (50%)")
VIZRACK_STR(ScopeMenuScaleNormal,   "Normal (70%)", "보통 (70%)")
VIZRACK_STR(ScopeMenuScaleLarge,    "Large (100%)", "크게 (100%)")
VIZRACK_STR(ScopeMenuSmoothingOff,    "Off", "끔")
VIZRACK_STR(ScopeMenuSmoothingLight,  "Light", "약하게")
VIZRACK_STR(ScopeMenuSmoothingStrong, "Strong", "강하게")
VIZRACK_STR(ScopeMenuDisplayMode,   "Display mode", "표시 방식")
VIZRACK_STR(ScopeMenuWaveformSize,  "Waveform size", "파형 크기")
VIZRACK_STR(ScopeMenuLineStability, "Line stabilization", "선 안정화")
VIZRACK_STR(ScopeMenuFrameRate,     "Frame rate", "프레임 속도")

// ── Campfire view ──────────────────────────────────────────────────────────
VIZRACK_STR(CampfireRotateLeft, "Rotate left 15°", "왼쪽으로 15° 회전")
VIZRACK_STR(CampfireRotateRight, "Rotate right 15°", "오른쪽으로 15° 회전")
VIZRACK_STR(CampfireResetAngle, "Reset rotation", "회전 각도 초기화")
VIZRACK_STR(CampfireRotationHint, "Drag horizontally or press ← / → to rotate", "좌우 드래그 또는 ← / → 키로 회전")
VIZRACK_STR(CampfireMenuFlameAmount,    "Flame amount", "불길 양")
VIZRACK_STR(CampfireMenuHighQuality,    "High quality", "고화질")
VIZRACK_STR(CampfireMenuFlameSpeed,     "Flame growth and fade speed", "불길 생성·소멸 속도")
VIZRACK_STR(CampfireMenuFlameMerge,     "Flame merging", "불길 합쳐짐 정도")
VIZRACK_STR(CampfireMenuFlameResponse,  "Flame audio reaction", "불꽃 음악 반응")
VIZRACK_STR(CampfireMenuStarSpeed,      "Star drift speed", "별 이동 속도")
VIZRACK_STR(CampfireMenuStarBrightness, "Star base brightness", "별 평소 밝기")
VIZRACK_STR(CampfireMenuStarResponse,   "Star audio reaction", "별 음악 반응")
VIZRACK_STR(CampfireMenuSparkAmount,    "Spark amount", "불티 양")
VIZRACK_STR(CampfireMenuSparkIntensity, "Spark intensity", "불티 강도")

// ── Star Guitar view ───────────────────────────────────────────────────────
// {} placeholders are filled at the call site from
// StarGuitarEngine::kBandCutoffsHz (see StarGuitarView::showOptionsMenu),
// not written here, so these can't drift from the engine's actual band
// split the way a hardcoded range could.
VIZRACK_STR(StarGuitarMenuLowSensitivity,     "Low sensitivity (< {} Hz)", "저역 민감도 (< {} Hz)")
VIZRACK_STR(StarGuitarMenuMidSensitivity,     "Mid sensitivity ({} Hz–{} kHz)", "중역 민감도 ({} Hz–{} kHz)")
VIZRACK_STR(StarGuitarMenuTrebleSensitivity,  "Treble sensitivity ({}–{} kHz)", "고역 민감도 ({}–{} kHz)")
VIZRACK_STR(StarGuitarMenuAirSensitivity,     "Air sensitivity (> {} kHz)", "초고역 민감도 (> {} kHz)")
VIZRACK_STR(RhythmRippleMenuSensitivity,      "Sensitivity", "민감도")
VIZRACK_STR(RhythmRippleMenuSyncDelay,        "Sync delay", "동기화 지연")
VIZRACK_STR(RhythmRippleSyncDelayValue,       "{} ms", "{} ms")

// ── Cumulative spectrum view ──────────────────────────────────────────────
VIZRACK_STR(CumulativeSpectrumStatusTime, "{} ({})", "{} ({})")
VIZRACK_STR(CumulativeSpectrumLegend, "Legend:", "범례:")
VIZRACK_STR(CumulativeSpectrumWaiting, "Waiting for audio", "소리 대기 중")
VIZRACK_STR(CumulativeSpectrumRunning, "Analysis enabled", "누적 켜짐")
VIZRACK_STR(CumulativeSpectrumPaused,  "Paused", "일시정지됨")
VIZRACK_STR(CumulativeSpectrumPause,   "Pause", "일시정지")
VIZRACK_STR(CumulativeSpectrumResume,  "Resume", "재개")
VIZRACK_STR(CumulativeSpectrumReset,   "Clear analysis history", "누적 기록 지우기")
VIZRACK_STR(CumulativeSpectrumShowLive, "Show live spectrum", "실시간 스펙트럼 표시")
VIZRACK_STR(CumulativeSpectrumLive, "Live spectrum", "실시간 스펙트럼")
VIZRACK_STR(CumulativeSpectrumFrMenu, "Headphone FR comparison", "이어폰·헤드폰 FR 비교")
VIZRACK_STR(CumulativeSpectrumFrLoadDeviation, "Load target deviation…", "목표 대비 편차 불러오기…")
VIZRACK_STR(CumulativeSpectrumFrLoadMeasurement, "Load measurement and target…", "측정 응답과 목표 응답 불러오기…")
VIZRACK_STR(CumulativeSpectrumFrClear, "Remove FR comparison", "FR 비교 지우기")
VIZRACK_STR(CumulativeSpectrumFrPickDeviation, "Select a measured-minus-target FR file", "측정 응답에서 목표 응답을 뺀 FR 편차 파일 선택")
VIZRACK_STR(CumulativeSpectrumFrPickMeasurement, "Select the measured headphone response", "이어폰·헤드폰의 측정 응답 파일 선택")
VIZRACK_STR(CumulativeSpectrumFrPickTarget, "Select a target for the same measurement rig", "같은 측정 장비 기준의 목표 응답 파일 선택")
VIZRACK_STR(CumulativeSpectrumFrFilter, "Frequency response files (*.txt, *.csv, *.tsv)", "주파수 응답 파일 (*.txt, *.csv, *.tsv)")
VIZRACK_STR(CumulativeSpectrumFrInvalidCurve, "Could not read the curve. Choose a TXT or CSV file with frequency in Hz and response in dB.", "응답을 읽을 수 없습니다. 주파수(Hz)와 응답(dB)이 들어 있는 TXT 또는 CSV 파일을 선택하세요.")
VIZRACK_STR(CumulativeSpectrumFrInvalidDeviation, "Could not read the deviation. Choose an AutoEq CSV with an error column or a two-column file with frequency (Hz) and deviation (dB).", "편차를 읽을 수 없습니다. error 열이 있는 AutoEq CSV 또는 주파수(Hz)와 편차(dB) 두 열이 있는 파일을 선택하세요.")
VIZRACK_STR(CumulativeSpectrumFrRange, "The response data must cover at least two shared spectrum bands.", "응답 데이터가 스펙트럼의 공통 대역을 두 개 이상 포함해야 합니다.")
VIZRACK_STR(CumulativeSpectrumFrLegend, "FR estimate · {}", "FR 적용 예상 · {}")
VIZRACK_STR(CumulativeSpectrumFrLegendTarget, "FR estimate · {} / {}", "FR 적용 예상 · {} / {}")
VIZRACK_STR(CumulativeSpectrumFrBand, "FR  {:.1f} dB ({:+.1f} dB)", "FR 적용  {:.1f} dB ({:+.1f} dB)")
VIZRACK_STR(CumulativeSpectrumDecibels, "{} dB", "{} dB")
VIZRACK_STR(CumulativeSpectrumHertz, "{} Hz", "{} Hz")
VIZRACK_STR(CumulativeSpectrumKilohertz, "{} kHz", "{} kHz")
VIZRACK_STR(CumulativeSpectrumReferenceMenu, "Reference spectrum", "기준 스펙트럼")
VIZRACK_STR(CumulativeSpectrumTrackLoad, "Load reference track…", "기준 트랙 불러오기…")
VIZRACK_STR(CumulativeSpectrumTrackCancel, "Cancel track analysis", "트랙 분석 취소")
VIZRACK_STR(CumulativeSpectrumTrackPick, "Choose a reference track", "기준 트랙 선택")
VIZRACK_STR(CumulativeSpectrumTrackFilter, "Audio files", "오디오 파일")
VIZRACK_STR(CumulativeSpectrumTrackLoading, "Analyzing {}…", "{} 분석 중…")
VIZRACK_STR(CumulativeSpectrumTrackSource, "Reference track: {}", "기준 트랙: {}")
VIZRACK_STR(CumulativeSpectrumTrackFailed, "Could not read the reference track. Try another audio file.", "기준 트랙을 읽을 수 없습니다. 다른 오디오 파일을 선택하세요.")
VIZRACK_STR(CumulativeSpectrumTrackNoAudio, "This track has too little audible audio to measure a spectrum.", "스펙트럼을 측정할 만큼 소리가 담긴 구간이 없습니다.")
VIZRACK_STR(CumulativeSpectrumTrackUnavailable, "Track analysis requires Windows media features.", "트랙을 분석하려면 Windows 미디어 기능이 필요합니다.")
VIZRACK_STR(CumulativeSpectrumNoReference, "Hide reference spectrum", "기준 스펙트럼 숨기기")
VIZRACK_STR(CumulativeSpectrumPopularMusic, "Elowsson & Friberg (2017)", "Elowsson & Friberg (2017)")
VIZRACK_STR(CumulativeSpectrumPopularMusicChoice, "Popular music average", "대중음악 평균")
VIZRACK_STR(CumulativeSpectrumMusicNoise, "AES75 (2023)", "AES75 (2023)")
VIZRACK_STR(CumulativeSpectrumMusicNoiseChoice, "Music-Noise", "Music-Noise")
VIZRACK_STR(CumulativeSpectrumPopularMusicSource, "Elowsson & Friberg (2017) · popular music average", "Elowsson & Friberg (2017) · 대중음악 평균")
VIZRACK_STR(CumulativeSpectrumMusicNoiseSource, "AES75 (2023) Music-Noise test signal", "AES75 (2023) Music-Noise 시험 신호")
VIZRACK_STR(CumulativeSpectrumOpenSource, "View source", "출처 보기")
VIZRACK_STR(CumulativeSpectrumGuideMenu, "Frequency regions", "음역대 구분")
VIZRACK_STR(CumulativeSpectrumGuideNone, "Hide frequency regions", "음역대 구분 숨기기")
VIZRACK_STR(CumulativeSpectrumGuideHarley, "Robert Harley", "Robert Harley")
VIZRACK_STR(CumulativeSpectrumGuideHarleyChoice, "Ten frequency regions", "10대역")
VIZRACK_STR(CumulativeSpectrumGuideStereophile, "Stereophile", "Stereophile")
VIZRACK_STR(CumulativeSpectrumGuideStereophileChoice, "Bass, midrange, and treble", "저·중·고역")
VIZRACK_STR(CumulativeSpectrumRegionBass, "Bass", "저역")
VIZRACK_STR(CumulativeSpectrumRegionLowMid, "Lower midrange", "하부 중역")
VIZRACK_STR(CumulativeSpectrumRegionMid, "Midrange", "중역")
VIZRACK_STR(CumulativeSpectrumRegionUpperMid, "Upper midrange", "상부 중역")
VIZRACK_STR(CumulativeSpectrumRegionTreble, "Treble", "고역")
VIZRACK_STR(CumulativeSpectrumRegionDeepBass, "Deep bass", "극저역")
VIZRACK_STR(CumulativeSpectrumRegionMidBass, "Midbass", "중간 저역")
VIZRACK_STR(CumulativeSpectrumRegionUpperBass, "Upper bass", "상부 저역")
VIZRACK_STR(CumulativeSpectrumRegionLowerTreble, "Lower treble", "하부 고역")
VIZRACK_STR(CumulativeSpectrumRegionMiddleTreble, "Middle treble", "중간 고역")
VIZRACK_STR(CumulativeSpectrumRegionUpperTreble, "Upper treble", "상부 고역")
VIZRACK_STR(CumulativeSpectrumRegionTopOctave, "Top octave", "최상위 옥타브")
VIZRACK_STR(CumulativeSpectrumRegionRange, "{} ({}–{} Hz)", "{} ({}–{} Hz)")
VIZRACK_STR(CumulativeSpectrumBandRange, "{:.1f}–{:.1f} Hz", "{:.1f}–{:.1f} Hz")
VIZRACK_STR(CumulativeSpectrumBandAudio, "Captured mix  {:.1f} dB", "재생 신호  {:.1f} dB")
VIZRACK_STR(CumulativeSpectrumBandReference, "Reference  {:.1f} dB", "기준 스펙트럼  {:.1f} dB")
VIZRACK_STR(CumulativeSpectrumBandDifference, "Difference  {:+.1f} dB", "기준 대비  {:+.1f} dB")
VIZRACK_STR(CumulativeSpectrumBandUnavailable, "No captured level for this band", "이 대역의 재생 신호 값 없음")

// ── Art visualizer view ────────────────────────────────────────────────────
VIZRACK_STR(ArtMenuScene,   "Scene", "장면")
VIZRACK_STR(ArtOverlaySelection, "{} · {}", "{} · {}")

// Shared rendering choices
VIZRACK_STR(Renderer, "Rendering", "렌더링")
VIZRACK_STR(RenderGpu, "GPU (default)", "GPU (기본값)")
VIZRACK_STR(RetryGpu, "Retry GPU", "GPU 다시 시도")
VIZRACK_STR(RenderCpu, "CPU", "CPU")
VIZRACK_STR(RenderCpuFallback, "CPU (automatic fallback)", "CPU (자동 전환됨)")

// ── 3D spectrum view ───────────────────────────────────────────────────────
VIZRACK_STR(SpectrumMenuRotation, "Rotate left-right (Y axis)", "좌우 회전 (Y축)")
VIZRACK_STR(SpectrumMenuPitch,    "Tilt up-down (X axis)", "상하 기울기 (X축)")
VIZRACK_STR(SpectrumMenuPerspective, "Perspective (camera distance)", "원근감 (카메라 거리)")
VIZRACK_STR(SpectrumViewPresets, "View presets", "시점 프리셋")
VIZRACK_STR(SpectrumViewDefault,  "Default view", "기본 시점")
VIZRACK_STR(SpectrumViewFront,    "Front", "정면")
VIZRACK_STR(SpectrumViewSide,     "Side", "옆면")
VIZRACK_STR(SpectrumViewBack,     "Back", "뒷면")
VIZRACK_STR(SpectrumViewLow,      "Looking up", "올려다보기")
VIZRACK_STR(HintDragRotate,       "DRAG: ROTATE  WHEEL: PERSPECTIVE", "드래그: 회전  휠: 원근")
VIZRACK_STR(SpectrumMenuTilt,     "Tilt / perspective", "기울기 / 원근")
VIZRACK_STR(SpectrumMenuDepth,    "Trail length (Z: time)", "잔상 길이 (Z축: 지난 시간)")
VIZRACK_STR(SpectrumMenuHeight,   "Wave height (Y: loudness)", "파형 높이 (Y축: 소리 크기)")
