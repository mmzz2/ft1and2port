cmake_minimum_required(VERSION 3.22)
project(ft_engine LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(FT_BUILD_DESKTOP "SDL3 데스크톱 실행 파일 빌드" ON)
option(FT_BUILD_TOOLS "헤드리스 검증 도구(fttool) 빌드" ON)
option(FT_BUILD_ANDROID "Android 공유 라이브러리 libmain.so (Gradle externalNativeBuild에서 켬)" OFF)

# 우리 코드에만 적용하는 경고·인코딩 옵션 (SDL 등 외부 코드에는 적용하지 않음)
add_library(ft_warnings INTERFACE)
if(MSVC)
  target_compile_options(ft_warnings INTERFACE /W4 /utf-8 /permissive-)
  target_compile_definitions(ft_warnings INTERFACE _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
  target_compile_options(ft_warnings INTERFACE -Wall -Wextra)
endif()

if(FT_BUILD_ANDROID)
  set(CMAKE_POSITION_INDEPENDENT_CODE ON)  # 정적 ftcore를 공유 라이브러리에 링크
endif()

# 게임 로직·리소스 라이브러리 (SDL 의존 없음)
add_subdirectory(engine)

if(FT_BUILD_TOOLS)
  add_subdirectory(platform/tool)
endif()

# PC 가져오기 도구 ftimport.exe (공개 배포판용, libogg·libvorbis를 받아 빌드)
option(FT_BUILD_IMPORTER "PC 가져오기 도구(ftimport) 빌드" ON)
if(FT_BUILD_IMPORTER AND NOT FT_BUILD_ANDROID)
  add_subdirectory(platform/importer)
endif()

if(FT_BUILD_DESKTOP)
  include(FetchContent)
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(
    SDL3
    URL https://github.com/libsdl-org/SDL/archive/refs/tags/release-3.4.22.tar.gz
  )
  FetchContent_MakeAvailable(SDL3)
  add_subdirectory(platform/desktop)
endif()

# Android: SDLActivity가 libSDL3.so와 libmain.so(SDL_main)를 읽는다. 데스크톱 main.cpp를 그대로 쓰고
# 안드로이드 전용 부분(자산 풀기·시작 방식·터치 보조)은 SDL_PLATFORM_ANDROID로 나눈다
# SDL 소스는 Gradle이 받아 둔 폴더를 FETCHCONTENT_SOURCE_DIR_SDL3로 넘긴다 (SDLActivity Java 파일도 거기서)
if(FT_BUILD_ANDROID)
  include(FetchContent)
  set(SDL_SHARED ON CACHE BOOL "" FORCE)
  set(SDL_STATIC OFF CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(
    SDL3
    URL https://github.com/libsdl-org/SDL/archive/refs/tags/release-3.4.22.tar.gz
  )
  FetchContent_MakeAvailable(SDL3)
  add_library(main SHARED platform/desktop/main.cpp)
  target_link_libraries(main PRIVATE ftcore SDL3::SDL3-shared)
endif()
