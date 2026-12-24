#=============================================================================
# OpenGL4Drv - native OpenGL 4.1 core / OpenGL ES 3.0 / WebGL 2 render device
#
# Every pass draws through a GLSL program. SDL2 only; no GL library is linked: the entry points are
# resolved at run time (OpenGL4Api.cpp), and the module declares its own GL types and constants.
#=============================================================================

project(OpenGL4Drv CXX)

set(SRC_FILES
  "Src/GL4Transcode.cpp"
  "Src/OpenGL4Api.cpp"
  "Src/OpenGL4Drv.cpp"
  "Src/OpenGL4MaterialState.cpp"
  "Src/OpenGL4Programs.cpp"
  "Src/OpenGL4RenderDevice.cpp"
  "Src/OpenGL4RenderInterface.cpp"
  "Src/OpenGL4Resource.cpp"
)

add_library(${PROJECT_NAME} ${LIB_TYPE} ${SRC_FILES})

target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Inc)

target_compile_definitions(${PROJECT_NAME} PRIVATE
  GPackage=OpenGL4Drv
)

if(EMSCRIPTEN)
  target_link_libraries(${PROJECT_NAME} PRIVATE Core Engine)
else()
  target_link_libraries(${PROJECT_NAME} PRIVATE Core Engine SDL2::SDL2-static)
endif()

# The ASTC and ETC2 encoders of a GPU without S3TC: gl4es's build makes the library, nothing else of gl4es is used.
if(TARGET texencoders)
  target_link_libraries(${PROJECT_NAME} PRIVATE texencoders)
  target_compile_definitions(${PROJECT_NAME} PRIVATE GL4_TEXENCODERS)
endif()
