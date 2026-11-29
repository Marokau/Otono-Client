if(NOT DEFINED EXPLORER OR NOT DEFINED ROOT OR NOT DEFINED FIXTURE)
    message(FATAL_ERROR "UI harness paths were not supplied")
endif()

function(run_cli workdir)
    execute_process(COMMAND "${EXPLORER}" ${ARGN} WORKING_DIRECTORY "${workdir}"
        RESULT_VARIABLE result ERROR_VARIABLE errors)
    if(NOT result STREQUAL "0")
        message(FATAL_ERROR "UI CLI failed (${ARGN}): ${result}\n${errors}")
    endif()
endfunction()

file(MAKE_DIRECTORY "${FIXTURE}/assets")
# Stage both archives so the executable keeps the fixture as its working directory.
foreach(archive IN ITEMS Map.wz UI.wz)
    file(CREATE_LINK "${ROOT}/assets/${archive}" "${FIXTURE}/assets/${archive}" COPY_ON_ERROR RESULT linked)
    if(NOT linked STREQUAL "0")
        message(FATAL_ERROR "Could not stage ${archive}: ${linked}")
    endif()
endforeach()
run_cli("${FIXTURE}" --dump-ui-schema)
file(READ "${FIXTURE}/docs/UI_SCHEMA.md" schema)
foreach(path IN ITEMS
    "Login.img/Title/BtGuestLogin/normal/0"
    "Login.img/WorldSelect/BtWorld/0/normal/0"
    "Login.img/WorldSelect/channel/0/normal"
    "Login.img/CharSelect/charInfo"
    "Login.img/NewChar/charSet"
    "StatusBar.img/base/backgrnd"
    "StatusBar2.img/mainBar"
    "UIWindow2.img/KeyConfig/backgrnd"
    "UIWindow2.img/MiniMap/MinMap/nw"
    "UIWindow2.img/QuestAlarm/backgrndmax"
    "UIWindow2.img/Equip/character/backgrnd"
    "UIWindow2.img/Item/backgrnd"
    "UIWindow2.img/Stat/main/backgrnd"
    "UIWindow2.img/Skill/main/backgrnd"
    "UIWindow2.img/Quest/list/backgrnd")
    string(FIND "${schema}" "\n${path}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "Schema is missing ${path}")
    endif()
endforeach()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files
    "${FIXTURE}/docs/UI_SCHEMA.md" "${ROOT}/docs/UI_SCHEMA.md" RESULT_VARIABLE stale)
if(NOT stale STREQUAL "0")
    message(FATAL_ERROR "docs/UI_SCHEMA.md differs from the runtime dump")
endif()

foreach(screen IN ITEMS login world_select channel_select char_select char_create hud_widgets key_config minimap
    quest_helper equipment inventory stats skills quest_log)
    set(png "${ROOT}/build/screenshots/${screen}.png")
    file(REMOVE "${png}")
    run_cli("${ROOT}" --screenshot-test "${screen}")
    file(READ "${png}" header LIMIT 24 HEX)
    file(SIZE "${png}" bytes)
    if(NOT header STREQUAL "89504e470d0a1a0a0000000d49484452000003c00000021c" OR bytes LESS 2048)
        message(FATAL_ERROR "Invalid or empty screenshot: ${png}")
    endif()
endforeach()

file(GLOB sources "${ROOT}/src/client/*.cpp")
foreach(source IN LISTS sources)
    file(STRINGS "${source}" primitive REGEX "DrawRectangle[A-Za-z]*\\(")
    if(source STREQUAL "${ROOT}/src/client/EntryFlow.cpp")
        # The full-viewport fade is compositing, independent of the UI artwork.
        list(REMOVE_ITEM primitive "        DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Fade(BLACK, transitionOpacity));")
    endif()
    if(primitive)
        message(FATAL_ERROR "Primitive UI chrome in ${source}: ${primitive}")
    endif()
endforeach()
