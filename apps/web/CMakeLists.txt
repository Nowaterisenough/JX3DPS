# Configure from the repository root with emcmake cmake.
add_executable(jx3dps_solo_wasm wasm/module.cpp)
target_link_libraries(jx3dps_solo_wasm PRIVATE JX3DPS)
target_compile_features(jx3dps_solo_wasm PRIVATE cxx_std_23)
target_compile_options(jx3dps_solo_wasm PRIVATE -fexceptions)
target_link_options(jx3dps_solo_wasm PRIVATE
    --no-entry -fexceptions
    -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=worker,node
    -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=1048576 -sFILESYSTEM=0
    "-sEXPORTED_FUNCTIONS=_jx3dps_create,_jx3dps_destroy,_jx3dps_call,_jx3dps_abi_version" "-sEXPORTED_RUNTIME_METHODS=ccall")
set(site "${CMAKE_BINARY_DIR}/out")
set(art "${CMAKE_SOURCE_DIR}/apps/desktop/data")
set_target_properties(jx3dps_solo_wasm PROPERTIES OUTPUT_NAME jx3dps SUFFIX ".mjs" RUNTIME_OUTPUT_DIRECTORY "${site}")

# Copy inputs on every build (including frontend-only edits) without touching unchanged files.
add_custom_target(web_assets ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "${site}/ui"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/index.html" "${site}"
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different "${CMAKE_CURRENT_SOURCE_DIR}/ui" "${site}/ui"
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different "${CMAKE_SOURCE_DIR}/data/images/JX3/Icons" "${site}/icons"
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different "${art}/team" "${site}/icons"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${art}/icons.json" "${art}/skill_icons50.json"
        "${art}/season50_icons.json" "${art}/season50_icons.png"
        "${art}/equipment50_icons.json" "${art}/equipment50_icons.png" "${site}"
    VERBATIM)
add_dependencies(jx3dps_solo_wasm web_assets)

add_subdirectory("${CMAKE_SOURCE_DIR}/src/raid" "${CMAKE_BINARY_DIR}/src/raid")
add_executable(jx3dps_raid_wasm wasm/raid_module.cpp)
target_link_libraries(jx3dps_raid_wasm PRIVATE jx3dps_raid)
target_compile_options(jx3dps_raid_wasm PRIVATE -fexceptions)
target_link_options(jx3dps_raid_wasm PRIVATE
    --no-entry -fexceptions
    -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=worker,node
    -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=4194304 -sFILESYSTEM=0
    "-sEXPORTED_FUNCTIONS=_raid_request" "-sEXPORTED_RUNTIME_METHODS=ccall")
set_target_properties(jx3dps_raid_wasm PROPERTIES OUTPUT_NAME raids SUFFIX ".mjs")
find_program(WEB_NODE NAMES node nodejs REQUIRED NO_CMAKE_FIND_ROOT_PATH)
add_custom_target(jx3dps_web ALL
    COMMAND "${WEB_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/raid/build.cjs"
            "$<TARGET_FILE:jx3dps_solo_wasm>" "$<TARGET_FILE:jx3dps_raid_wasm>" "${site}/raid.html"
    DEPENDS jx3dps_solo_wasm jx3dps_raid_wasm
    VERBATIM)
