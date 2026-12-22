# PC 가져오기 도구 ftimport.exe (공개 배포판과 함께 나눠 주는 Windows 명령줄 도구)
# 다른 PC에서 VC++ 재배포 패키지 없이 돌도록 C 런타임을 정적으로 링크한다. 그래서 ftcore를 쓰지 않고
# 가져오기에 필요한 소스만 직접 넣는다. OGG 압축용 libogg·libvorbis(BSD)는 소스를 받아 여기서 빌드한다
include(FetchContent)
FetchContent_Declare(
  xiph_ogg
  URL https://github.com/xiph/ogg/releases/download/v1.3.5/libogg-1.3.5.tar.gz
  SOURCE_SUBDIR no-cmake  # 받기만 (그쪽 CMake는 쓰지 않음)
)
FetchContent_Declare(
  xiph_vorbis
  URL https://github.com/xiph/vorbis/releases/download/v1.3.7/libvorbis-1.3.7.tar.gz
  SOURCE_SUBDIR no-cmake
)
FetchContent_MakeAvailable(xiph_ogg xiph_vorbis)

set(OGG_DIR ${xiph_ogg_SOURCE_DIR})
set(VORBIS_DIR ${xiph_vorbis_SOURCE_DIR})
# configure가 만드는 ogg/config_types.h 대신 (MSVC는 os_types.h가 직접 정의하므로 다른 컴파일러용)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/gen/ogg/config_types.h
  "#ifndef __CONFIG_TYPES_H__\n#define __CONFIG_TYPES_H__\n#include <stdint.h>\n"
  "typedef int16_t ogg_int16_t;\ntypedef uint16_t ogg_uint16_t;\ntypedef int32_t ogg_int32_t;\n"
  "typedef uint32_t ogg_uint32_t;\ntypedef int64_t ogg_int64_t;\ntypedef uint64_t ogg_uint64_t;\n#endif\n")

add_library(ftimport_xiph STATIC
  ${OGG_DIR}/src/bitwise.c ${OGG_DIR}/src/framing.c
  ${VORBIS_DIR}/lib/analysis.c ${VORBIS_DIR}/lib/bitrate.c ${VORBIS_DIR}/lib/block.c
  ${VORBIS_DIR}/lib/codebook.c ${VORBIS_DIR}/lib/envelope.c ${VORBIS_DIR}/lib/floor0.c
  ${VORBIS_DIR}/lib/floor1.c ${VORBIS_DIR}/lib/info.c ${VORBIS_DIR}/lib/lookup.c
  ${VORBIS_DIR}/lib/lpc.c ${VORBIS_DIR}/lib/lsp.c ${VORBIS_DIR}/lib/mapping0.c
  ${VORBIS_DIR}/lib/mdct.c ${VORBIS_DIR}/lib/psy.c ${VORBIS_DIR}/lib/registry.c
  ${VORBIS_DIR}/lib/res0.c ${VORBIS_DIR}/lib/sharedbook.c ${VORBIS_DIR}/lib/smallft.c
  ${VORBIS_DIR}/lib/synthesis.c ${VORBIS_DIR}/lib/vorbisenc.c ${VORBIS_DIR}/lib/window.c
)
target_include_directories(ftimport_xiph PUBLIC ${OGG_DIR}/include ${VORBIS_DIR}/include
                                                 ${CMAKE_CURRENT_BINARY_DIR}/gen)
target_include_directories(ftimport_xiph PRIVATE ${VORBIS_DIR}/lib)
if(MSVC)
  target_compile_options(ftimport_xiph PRIVATE /W0)
  target_compile_definitions(ftimport_xiph PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(ftimport_xiph PRIVATE -w)
endif()

set(ENGINE ${CMAKE_SOURCE_DIR}/engine)
# 원본 글꼴 만들기 (game/fontgen.cpp): 글자 목록에 이벤트 디코더(game/event.cpp)를 쓴다
add_executable(ftimport main.cpp
  ${ENGINE}/core/fatimage.cpp ${ENGINE}/core/import.cpp ${ENGINE}/core/gamefs.cpp ${ENGINE}/core/szdd.cpp
  ${ENGINE}/game/fontgen.cpp ${ENGINE}/game/event.cpp ${ENGINE}/core/pe.cpp)
target_include_directories(ftimport PRIVATE ${ENGINE})
target_link_libraries(ftimport PRIVATE ftimport_xiph ft_warnings)
set_property(TARGET ftimport ftimport_xiph PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
