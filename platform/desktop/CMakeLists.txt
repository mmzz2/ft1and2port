if(IOS)
  # iOS 개인판 앱 두 개 (docs/APPLE_PLAN.md I0): 같은 main.cpp, 번들에 게임 자료(tools/ftlib/appdata.py)를 넣는다.
  # Xcode 생성기로 만든다 (scripts/build-apple.sh ios-sim / ios-device). 서명은 Xcode 자동 서명:
  # FT_IOS_TEAM(개발 팀 ID)이 있으면 실기기용, 없으면 시뮬레이터용 로컬 서명.
  # 실기기는 개인 무료 계정(Personal Team)만 쓴다: build-apple.sh가 무료 팀인지 확인한다 (유료 팀 금지, APPLE_PLAN 결정 2)
  set(FT_IOS_TEAM "" CACHE STRING "iOS 개발 팀 ID (실기기 서명, 개인 무료 팀만)")
  # Info.plist 원본이 바뀌면 다시 구성 (MACOSX_BUNDLE_INFO_PLIST는 구성 때 한 번 채워진다)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/platform/apple/Info-iOS.plist.in)
  set(FT_IOS_BUNDLE_PREFIX "org.ftport" CACHE STRING "번들 ID 앞부분 (이미 쓰인 ID면 개인 접미사를 붙임)")
  foreach(game ft1 ft2)
    if(game STREQUAL "ft1")
      set(name "Farland Tactics")
      set(out "FT1")
    else()
      set(name "Farland Tactics 2")
      set(out "FT2")
    endif()
    set(t ftios_${game})
    # 자료 도장: 게임 자료가 바뀌면 appdata.py가 이 파일을 고쳐 써서 앱을 다시 컴파일·링크·서명하게 한다
    # (Xcode는 실행 파일이 그대로면 서명을 건너뛰어, 나중에 넣은 자료 때문에 봉인이 깨진다)
    set(stamp ${CMAKE_CURRENT_BINARY_DIR}/${t}_data_stamp.c)
    if(NOT EXISTS ${stamp})
      file(WRITE ${stamp} "/* tools/ftlib/appdata.py --stamp */\n")
    endif()
    add_executable(${t} MACOSX_BUNDLE main.cpp ${stamp})
    target_link_libraries(${t} PRIVATE ftcore SDL3::SDL3-static)
    set_target_properties(${t} PROPERTIES
      OUTPUT_NAME ${out}
      MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/platform/apple/Info-iOS.plist.in
      MACOSX_BUNDLE_BUNDLE_NAME ${name}
      MACOSX_BUNDLE_GUI_IDENTIFIER ${FT_IOS_BUNDLE_PREFIX}.${game}
      MACOSX_BUNDLE_SHORT_VERSION_STRING 1.0.0
      MACOSX_BUNDLE_BUNDLE_VERSION 1
      XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER ${FT_IOS_BUNDLE_PREFIX}.${game}
      XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
      XCODE_ATTRIBUTE_CODE_SIGN_STYLE Automatic
      XCODE_ATTRIBUTE_DEVELOPMENT_TEAM "${FT_IOS_TEAM}"
    )
    # 게임 자료를 번들 맨 위에 (바뀐 파일만): 앱보다 먼저 빌드되는 대상. 번들 위치는
    # <이 폴더>/$CONFIGURATION$EFFECTIVE_PLATFORM_NAME/<이름>.app (Xcode가 넘기는 환경 변수로 appdata.py가 만든다)
    add_custom_target(${t}_data
      COMMAND python3 ${CMAKE_SOURCE_DIR}/tools/ftlib/appdata.py ${game}
              --xcode ${CMAKE_CURRENT_BINARY_DIR} ${out}.app --stamp ${stamp}
      VERBATIM)
    add_dependencies(${t} ${t}_data)
    # 앱 아이콘: 원본 Ft.exe 아이콘으로 만든 에셋 카탈로그 (tools/make_icon.py --ios, 원작 그림이라 private/에 둠).
    # 없으면 아이콘 없이 (안드로이드 personalRes와 같은 방식)
    set(icons ${CMAKE_SOURCE_DIR}/private/apple/${game}.xcassets)
    if(EXISTS ${icons})
      target_sources(${t} PRIVATE ${icons})
      set_source_files_properties(${icons} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
      set_target_properties(${t} PROPERTIES XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME AppIcon)
    else()
      message(STATUS "${t}: 아이콘 없음 (python3 tools/make_icon.py --ios)")
    endif()
  endforeach()
else()
  add_executable(ftdesktop WIN32 main.cpp)
  target_link_libraries(ftdesktop PRIVATE ftcore SDL3::SDL3-static)
endif()
