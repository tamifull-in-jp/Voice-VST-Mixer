cmake_minimum_required(VERSION 3.22)
project(LatencyProbe VERSION 0.47.0)
set(CMAKE_CXX_STANDARD 17)
include(FetchContent)
FetchContent_Declare(JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG 8.0.12)
FetchContent_MakeAvailable(JUCE)
juce_add_gui_app(LatencyProbe
  PRODUCT_NAME "LatencyProbe"
  COMPANY_NAME "tami"
  ICON_BIG Assets/icon.png
  ICON_SMALL Assets/icon.png)
target_sources(LatencyProbe PRIVATE Source/Main.cpp)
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
  # アプリ音声取り込み(プロセスループバック, v0.30)用
  target_link_libraries(LatencyProbe PRIVATE mmdevapi ole32)
endif()
target_link_libraries(LatencyProbe PRIVATE
  juce::juce_audio_utils
  juce::juce_dsp
  juce::juce_recommended_config_flags
  juce::juce_recommended_lto_flags
  juce::juce_recommended_warning_flags)
