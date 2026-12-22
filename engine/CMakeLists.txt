add_library(ftcore STATIC
  core/szdd.cpp
  core/gamefs.cpp
  core/bmp.cpp
  core/surface.cpp
  core/font.cpp
  core/audio.cpp
  core/fatimage.cpp
  core/import.cpp
  core/pe.cpp
  game/mapdata.cpp
  game/maprender.cpp
  game/apd.cpp
  game/anim.cpp
  game/scene.cpp
  game/text.cpp
  game/message.cpp
  game/event.cpp
  game/event_scene.cpp
  game/event_battle.cpp
  game/event_dialogs.cpp
  game/event_unitlist.cpp
  game/event_pad.cpp
  game/event_shop.cpp
  game/visual.cpp
  game/visual2.cpp
  game/visual2_scenes.cpp
  game/event_bonus.cpp
  game/event_town.cpp
  game/event_ft2.cpp
  game/settings.cpp
  game/event_magic.cpp
  game/event_attack.cpp
  game/win32ui.cpp
  game/tables.cpp
  game/rules.cpp
  game/state.cpp
  game/exetext.cpp
  game/import_screen.cpp
  game/fontgen.cpp
  game/fontgen_ft.cpp
  game/battle.cpp
)
target_include_directories(ftcore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(ftcore PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../third_party/stb)
# 외부 코드(stb_vorbis)는 우리 경고 옵션 없이 따로 빌드한다
add_library(ft_stb_vorbis STATIC core/stb_vorbis_impl.c)
target_include_directories(ft_stb_vorbis PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../third_party/stb)
target_link_libraries(ftcore PRIVATE ft_stb_vorbis)
target_link_libraries(ftcore PUBLIC ft_warnings)

# FreeType (FTL): 앱 가져오기에서 이용자가 넣은 Windows 글꼴(gulim.ttc·batang.ttc)로 글꼴 만들기 (game/fontgen_ft.cpp).
# 안드로이드는 Gradle이 받아 둔 소스(.sdl/freetype)를 FETCHCONTENT_SOURCE_DIR_FREETYPE로 넘긴다
include(FetchContent)
foreach(opt ZLIB BZIP2 PNG HARFBUZZ BROTLI)
  set(FT_DISABLE_${opt} ON CACHE BOOL "" FORCE)
endforeach()
set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)
FetchContent_Declare(
  freetype
  URL https://github.com/freetype/freetype/archive/refs/tags/VER-2-13-3.tar.gz
)
FetchContent_MakeAvailable(freetype)
if(MSVC)
  target_compile_options(freetype PRIVATE /W0)
else()
  target_compile_options(freetype PRIVATE -w)
endif()
target_link_libraries(ftcore PRIVATE freetype)
