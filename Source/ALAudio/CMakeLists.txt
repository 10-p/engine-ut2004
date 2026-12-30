#=============================================================================
# ALAudio - OpenAL audio subsystem
#
# OpenAL-based audio with EAX support and Ogg/Vorbis streaming, and voice chat with the Speex codec.
#=============================================================================

project(ALAudio CXX)

set(SRC_FILES
  "Src/ALAudio.cpp"
  "Src/ALAudioCapture.cpp"
  "Src/ALAudioStream.cpp"
  "Src/ALAudioSubsystem.cpp"
  "Src/ALAudioVoice.cpp"
)

add_library(${PROJECT_NAME} ${LIB_TYPE} ${SRC_FILES})

target_include_directories(${PROJECT_NAME}
  PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Inc
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Src
    ${CMAKE_SOURCE_DIR}/Thirdparty/OpenAL/Inc
)

target_compile_definitions(${PROJECT_NAME} PRIVATE
  GPackage=GPackageALAudio
  ThisPackage=ALAudio
  AILCALL=
)

# From ALAudio/Src/makefile LIBS: Core, Engine, ogg, vorbis, speex
target_link_libraries(${PROJECT_NAME} PRIVATE Core Engine ogg vorbis Speex)
if(EMSCRIPTEN)
  # Compile against openal-soft's headers (its include dir precedes the Emscripten sysroot's <AL/al.h>).
  target_link_libraries(${PROJECT_NAME} PRIVATE OpenAL)
endif()
if(ANDROID)
  # SDL's application events pause the output device while the app is in the background.
  target_link_libraries(${PROJECT_NAME} PRIVATE SDL2::SDL2-static)
endif()
