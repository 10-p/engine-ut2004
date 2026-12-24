#=============================================================================
# GLTest - draws synthetic scenes through a GL render device and writes them as PPM files, without game assets
# (UE_BUILD_GLTEST=ON; native Linux and the web). tools/dev/gltest/run.sh compares the devices with it, web.mjs runs
# the web build in a headless Chromium.
#=============================================================================

project(GLTest CXX)

add_executable(${PROJECT_NAME} Src/GLTest.cpp)
target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_SOURCE_DIR}/Source/Engine/Src)
set(GLTEST_PACKAGES Engine Core Fire IpDrv OpenGL4Drv zlib ogg vorbis)
if(EMSCRIPTEN)
  target_link_libraries(${PROJECT_NAME} -Wl,--whole-archive ${GLTEST_PACKAGES} WebRTCDrv -Wl,--no-whole-archive)
  target_link_options(${PROJECT_NAME} PRIVATE
    -O2 --profiling-funcs -pthread -sUSE_SDL=2 -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=268435456
    -sSTACK_SIZE=2097152 -sNO_DISABLE_EXCEPTION_CATCHING -sFORCE_FILESYSTEM -sEXIT_RUNTIME=0
    "-sEXPORTED_RUNTIME_METHODS=['callMain','FS']"
    "SHELL:--js-library ${CMAKE_SOURCE_DIR}/vendor/glue/net-shim.js"
    "SHELL:--preload-file ${CMAKE_SOURCE_DIR}/Engine/Config/web/Default.ini@/System/Default.ini"
    "SHELL:--preload-file ${CMAKE_SOURCE_DIR}/Engine/Config/web/DefUser.ini@/System/DefUser.ini")
  set_target_properties(${PROJECT_NAME} PROPERTIES SUFFIX ".html")
else()
  target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_SOURCE_DIR}/Source/OpenGLDrv/Inc/linuxGL)
  target_link_libraries(${PROJECT_NAME}
    -Wl,--whole-archive ${GLTEST_PACKAGES} OpenGLDrv -Wl,--no-whole-archive
    SDL2::SDL2-static dl pthread m)
  if(UE_PTR_BYTES EQUAL 4)
    target_link_options(${PROJECT_NAME} PRIVATE -m32)
  endif()
  target_link_options(${PROJECT_NAME} PRIVATE -Wl,-export-dynamic)
endif()
