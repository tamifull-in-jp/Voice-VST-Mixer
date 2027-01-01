cmake_minimum_required(VERSION 3.22)
project(TVVSM VERSION 0.64.22)
set(CMAKE_CXX_STANDARD 17)
include(FetchContent)
FetchContent_Declare(JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG 8.0.12)
FetchContent_MakeAvailable(JUCE)
# Rubber Band(v0.49): 速度/音程変換。GPLv2以降のためGPLv3として
# 利用する(アプリ全体はAGPLv3公開方針)。FFTはKissFFT(BSD系)を
# 使い、FFTW等のGPL系FFTには依存しない。CMakeListsを持たない
# ためSOURCE_SUBDIRでadd_subdirectoryを避け、単一ファイル構成
# (single/RubberBandSingle.cpp)+KissFFTを直接ビルドする。
FetchContent_Declare(RubberBand
  GIT_REPOSITORY https://github.com/breakfastquay/rubberband.git
  GIT_TAG v4.0.0
  SOURCE_SUBDIR do-not-add)
FetchContent_MakeAvailable(RubberBand)
juce_add_gui_app(TVVSM
  PRODUCT_NAME "TVVSM"
  COMPANY_NAME "tami"
  ICON_BIG Assets/icon.png
  ICON_SMALL Assets/icon.png)
# VST/ASIO公式ロゴ(v0.64.19): Steinberg公式SDK素材を無改変で埋め込む
juce_add_binary_data(TVVSMLogos SOURCES
  Assets/VST_Compatible_Logo_Steinberg_with_TM.png
  Assets/ASIO-compatible-logo-Steinberg-TM-BW.png)
target_link_libraries(TVVSM PRIVATE TVVSMLogos)
target_sources(TVVSM PRIVATE Source/Main.cpp
  ${rubberband_SOURCE_DIR}/single/RubberBandSingle.cpp
  ${rubberband_SOURCE_DIR}/src/ext/kissfft/kiss_fft.c
  ${rubberband_SOURCE_DIR}/src/ext/kissfft/kiss_fftr.c)
target_include_directories(TVVSM PRIVATE
  ${rubberband_SOURCE_DIR}
  ${rubberband_SOURCE_DIR}/src/ext/kissfft)
target_compile_definitions(TVVSM PRIVATE
  NOMINMAX=1 ALREADY_CONFIGURED=1 HAVE_KISSFFT=1 USE_BQRESAMPLER=1
  NO_TIMING=1 NO_THREADING=1 NO_THREAD_CHECKS=1)
juce_generate_juce_header(TVVSM)
target_compile_definitions(TVVSM PRIVATE
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_PLUGINHOST_VST3=1
  JUCE_USE_MP3AUDIOFORMAT=1 # 音声ファイル再生でMP3を読む(v0.39)
  # ASIO有効化(v0.30): JUCE同梱ヘッダを使う。配布はASIO SDKの
  # GPLv3選択（全体AGPLv3）で、Steinbergとの個別契約は使わない。
  # 商標表記はTHIRD_PARTY_LICENSES.md参照(v0.64.18)。
  $<$<PLATFORM_ID:Windows>:JUCE_ASIO=1>
  JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:TVVSM,JUCE_PRODUCT_NAME>"
  JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:TVVSM,JUCE_VERSION>")
if(MSVC)
  target_compile_options(TVVSM PRIVATE /utf-8)
endif()
if(WIN32)
  # アプリ音声取り込み(プロセスループバック, v0.30)用。
  # advapi32はVCバス→APO送信(v0.61)とAPO自動導入(v0.62)の
  # レジストリ/DACL操作用。shell32はUAC昇格(ShellExecuteExW)と
  # 引数解析(CommandLineToArgvW)用。
  target_link_libraries(TVVSM PRIVATE mmdevapi ole32 advapi32 shell32)

  # APO自動導入(v0.62): apo-probe v0.2.0 のDLLをビルドし、exeへ
  # RCDATAリソースとして埋め込む。配布物はexe単体のままで済み、
  # workflowのupload対象(exeだけ)を変えずに済む。導入時は
  # ApoInstaller.h がリソースから展開してProgram Filesへ置く。
  # 静的CRT必須: audiodg(SYSTEM)が読むDLLをVC++再頒布に依存させない。
  # マニフェスト埋め込み禁止もAPOの作法通り(apo-probeと同じ)。
  add_library(ApoProbeDll SHARED Source/Apo/ApoProbe.cpp Source/Apo/ApoProbe.def)
  # DLLの出力先を全コンフィグ共通の固定パスにする(v0.62.1)。
  # 既定ではVSマルチコンフィグでDebug/Releaseごとにパスが変わるため、
  # $<TARGET_FILE:ApoProbeDll> を単一出力のfile(GENERATE)へ入れると
  # "Evaluation file to be written multiple times with different
  # content" でConfigureが落ちる(v0.62.0のビルド失敗)。固定パスなら
  # ジェネレータ式なしで.rcに実パスを書ける。
  set(APO_DLL_DIR "${CMAKE_CURRENT_BINARY_DIR}/ApoDllBin")
  set_target_properties(ApoProbeDll PROPERTIES
    OUTPUT_NAME ApoProbe
    RUNTIME_OUTPUT_DIRECTORY "${APO_DLL_DIR}"
    ARCHIVE_OUTPUT_DIRECTORY "${APO_DLL_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${APO_DLL_DIR}"
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  foreach(_apo_config IN LISTS CMAKE_CONFIGURATION_TYPES)
    string(TOUPPER "${_apo_config}" _apo_config_upper)
    set_target_properties(ApoProbeDll PROPERTIES
      "RUNTIME_OUTPUT_DIRECTORY_${_apo_config_upper}" "${APO_DLL_DIR}"
      "ARCHIVE_OUTPUT_DIRECTORY_${_apo_config_upper}" "${APO_DLL_DIR}"
      "LIBRARY_OUTPUT_DIRECTORY_${_apo_config_upper}" "${APO_DLL_DIR}")
  endforeach()
  target_compile_definitions(ApoProbeDll PRIVATE NOMINMAX UNICODE _UNICODE)
  target_link_libraries(ApoProbeDll PRIVATE ole32 advapi32)
  if(MSVC)
    target_link_options(ApoProbeDll PRIVATE /MANIFEST:NO)
    target_compile_options(ApoProbeDll PRIVATE /utf-8)
  endif()
  # 再生APO吸収(v0.64.10): 未使用再生エンドポイントのGFXスロットへ
  # 入れる別DLL。マイクAPOとは別CLSID・別共有メモリ。固定パス出力+
  # 静的CRT+/MANIFEST:NO はマイクAPOと同じ作法。RCDATA 103で埋め込む。
  add_library(RenderApoDll SHARED Source/Apo/RenderApo.cpp Source/Apo/RenderApo.def)
  set(RENDER_APO_DLL_DIR "${CMAKE_CURRENT_BINARY_DIR}/RenderApoDllBin")
  set_target_properties(RenderApoDll PROPERTIES
    OUTPUT_NAME TvVsmRenderApo
    PREFIX ""
    RUNTIME_OUTPUT_DIRECTORY "${RENDER_APO_DLL_DIR}"
    ARCHIVE_OUTPUT_DIRECTORY "${RENDER_APO_DLL_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${RENDER_APO_DLL_DIR}"
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  foreach(_render_config IN LISTS CMAKE_CONFIGURATION_TYPES)
    string(TOUPPER "${_render_config}" _render_config_upper)
    set_target_properties(RenderApoDll PROPERTIES
      "RUNTIME_OUTPUT_DIRECTORY_${_render_config_upper}" "${RENDER_APO_DLL_DIR}"
      "ARCHIVE_OUTPUT_DIRECTORY_${_render_config_upper}" "${RENDER_APO_DLL_DIR}"
      "LIBRARY_OUTPUT_DIRECTORY_${_render_config_upper}" "${RENDER_APO_DLL_DIR}")
  endforeach()
  target_compile_definitions(RenderApoDll PRIVATE NOMINMAX UNICODE _UNICODE)
  target_link_libraries(RenderApoDll PRIVATE ole32 advapi32)
  if(MSVC)
    target_link_options(RenderApoDll PRIVATE /MANIFEST:NO)
    target_compile_options(RenderApoDll PRIVATE /utf-8)
  endif()
  # 生成.rcがDLLの固定パスを指す。CMAKE_CURRENT_BINARY_DIRは
  # スラッシュ区切りなので、.rcの文字列でバックスラッシュが
  # エスケープとして解釈される心配もない。add_dependenciesで
  # DLL→rcコンパイルの順序を保証し、OBJECT_DEPENDSでDLLが
  # 作り直されたら.rcも再コンパイルさせる(Makefile/Ninja系。
  # VSの増分ビルドでは効かない場合があるが、GitHub Actionsは
  # 毎回クリーンビルドなので問題にならない)。
  # code_page指定は、ビルドパスに日本語が含まれてもrc.exeが
  # UTF-8として読めるようにするため(ローカルビルド対策)。
  # OBS直結プラグイン(v0.63): 公式ヘッダ(obs-studio 30.2.3)を
  # FetchContentで取得し、Source/Obs/ObsPlugin.cppをDLLビルドして
  # APO DLLと同じくexeへRCDATA(102)埋め込みする。導入時は
  # ObsInstaller.hが %ProgramData%\obs-studio\plugins へ展開する(v0.63.1)
  # (書けない環境では管理者確認)。リンク先obs.dllのインポートライブラリは
  # 配布物に無いため、使う2関数(obs_register_sourceマクロの実体obs_register_source_s含む)の.defからlib.exeで生成する。
  FetchContent_Declare(ObsStudio
    GIT_REPOSITORY https://github.com/obsproject/obs-studio.git
    GIT_TAG 30.2.3
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR do-not-add)
  FetchContent_MakeAvailable(ObsStudio)
  add_library(LatencyProbeObs SHARED Source/Obs/ObsPlugin.cpp)
  set(OBS_DLL_DIR "${CMAKE_CURRENT_BINARY_DIR}/ObsDllBin")
  set_target_properties(LatencyProbeObs PROPERTIES
    OUTPUT_NAME latencyprobe-obs
    PREFIX ""
    RUNTIME_OUTPUT_DIRECTORY "${OBS_DLL_DIR}"
    ARCHIVE_OUTPUT_DIRECTORY "${OBS_DLL_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${OBS_DLL_DIR}"
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  foreach(_obs_config IN LISTS CMAKE_CONFIGURATION_TYPES)
    string(TOUPPER "${_obs_config}" _obs_config_upper)
    set_target_properties(LatencyProbeObs PROPERTIES
      "RUNTIME_OUTPUT_DIRECTORY_${_obs_config_upper}" "${OBS_DLL_DIR}"
      "ARCHIVE_OUTPUT_DIRECTORY_${_obs_config_upper}" "${OBS_DLL_DIR}"
      "LIBRARY_OUTPUT_DIRECTORY_${_obs_config_upper}" "${OBS_DLL_DIR}")
  endforeach()
  target_include_directories(LatencyProbeObs PRIVATE
    "${obsstudio_SOURCE_DIR}/libobs")
  target_compile_definitions(LatencyProbeObs PRIVATE NOMINMAX UNICODE _UNICODE)
  if(MSVC)
    target_compile_options(LatencyProbeObs PRIVATE /utf-8)
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/obs_import.def"
      "LIBRARY obs\nEXPORTS\n    obs_register_source_s\n    obs_source_output_audio\n")
    add_custom_command(
      OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/obs_import.lib"
      COMMAND "${CMAKE_AR}" /nologo
        "/def:${CMAKE_CURRENT_BINARY_DIR}/obs_import.def"
        "/out:${CMAKE_CURRENT_BINARY_DIR}/obs_import.lib"
        /machine:x64
      DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/obs_import.def"
      COMMENT "Generating obs.dll import library")
    add_custom_target(ObsImportLib
      DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/obs_import.lib")
    add_dependencies(LatencyProbeObs ObsImportLib)
    target_link_libraries(LatencyProbeObs PRIVATE
      "${CMAKE_CURRENT_BINARY_DIR}/obs_import.lib")
  endif()
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/ApoDll.rc"
    "#pragma code_page(65001)\n101 RCDATA \"${APO_DLL_DIR}/ApoProbe.dll\"\n102 RCDATA \"${OBS_DLL_DIR}/latencyprobe-obs.dll\"\n103 RCDATA \"${RENDER_APO_DLL_DIR}/TvVsmRenderApo.dll\"\n")
  set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/ApoDll.rc"
    PROPERTIES OBJECT_DEPENDS "${APO_DLL_DIR}/ApoProbe.dll;${OBS_DLL_DIR}/latencyprobe-obs.dll;${RENDER_APO_DLL_DIR}/TvVsmRenderApo.dll")
  target_sources(TVVSM PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/ApoDll.rc")
  add_dependencies(TVVSM ApoProbeDll LatencyProbeObs RenderApoDll)
endif()
target_link_libraries(TVVSM PRIVATE
  juce::juce_audio_utils
  juce::juce_dsp
  juce::juce_recommended_config_flags
  juce::juce_recommended_lto_flags
  juce::juce_recommended_warning_flags)
