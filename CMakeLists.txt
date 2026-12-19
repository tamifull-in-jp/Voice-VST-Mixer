cmake_minimum_required(VERSION 3.22)
project(LatencyProbe VERSION 0.61.2)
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
juce_add_gui_app(LatencyProbe
  PRODUCT_NAME "LatencyProbe"
  COMPANY_NAME "tami"
  ICON_BIG Assets/icon.png
  ICON_SMALL Assets/icon.png)
target_sources(LatencyProbe PRIVATE Source/Main.cpp
  ${rubberband_SOURCE_DIR}/single/RubberBandSingle.cpp
  ${rubberband_SOURCE_DIR}/src/ext/kissfft/kiss_fft.c
  ${rubberband_SOURCE_DIR}/src/ext/kissfft/kiss_fftr.c)
target_include_directories(LatencyProbe PRIVATE
  ${rubberband_SOURCE_DIR}
  ${rubberband_SOURCE_DIR}/src/ext/kissfft)
target_compile_definitions(LatencyProbe PRIVATE
  NOMINMAX=1 ALREADY_CONFIGURED=1 HAVE_KISSFFT=1 USE_BQRESAMPLER=1
  NO_TIMING=1 NO_THREADING=1 NO_THREAD_CHECKS=1)
juce_generate_juce_header(LatencyProbe)
target_compile_definitions(LatencyProbe PRIVATE
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_PLUGINHOST_VST3=1
  JUCE_USE_MP3AUDIOFORMAT=1 # 音声ファイル再生でMP3を読む(v0.39)
  # ASIO有効化(v0.30): JUCE同梱ヘッダを使う。外部配布時はSteinbergとの
  # ASIOライセンス契約が必要（未契約のまま配布しないこと）。
  $<$<PLATFORM_ID:Windows>:JUCE_ASIO=1>
  JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:LatencyProbe,JUCE_PRODUCT_NAME>"
  JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:LatencyProbe,JUCE_VERSION>")
if(MSVC)
  target_compile_options(LatencyProbe PRIVATE /utf-8)
endif()
if(WIN32)
  # アプリ音声取り込み(プロセスループバック, v0.30)用。
  # advapi32はVCバス→APO送信(v0.61)の
  # ConvertStringSecurityDescriptorToSecurityDescriptorW用。
  target_link_libraries(LatencyProbe PRIVATE mmdevapi ole32 advapi32)
endif()
target_link_libraries(LatencyProbe PRIVATE
  juce::juce_audio_utils
  juce::juce_dsp
  juce::juce_recommended_config_flags
  juce::juce_recommended_lto_flags
  juce::juce_recommended_warning_flags)
