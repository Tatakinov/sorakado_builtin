add_library(sorakado window.cc character.cc multiple_window_manager.cc single_window_manager.cc application.cc socket.cc base_character.cc image_cache.cc texture.cc texture_cache.cc default_backend_window_factory.cc popup_backend_window_factory.cc window_manager.cc util.cc font.cc sorakado.cc font_cache.cc sorakado_factory.cc ai/base_inputbox.cc ai/inputbox_window.cc ai/inputbox_info.cc ai/inputbox.cc ai/script_inputbox.cc ai/ai.cc ai/master/character.cc ai/master/ai.cc ai/master/render_info.cc ai/master/window.cc ao/context_menu.cc ao/menu_window.cc ao/menu.cc ao/ao.cc ao/master/character.cc ao/master/ao.cc ao/master/window.cc ao/master/element.cc ao/master/surfaces.cc ao/master/seriko.cc ao/master/actor.cc ao/master/texture_cache.cc)

target_compile_options(sorakado PUBLIC -O2 -Wall)
target_compile_features(sorakado PUBLIC cxx_std_20)

find_package(jsoncpp REQUIRED)

set(INCLUDEDIRS ${PROJECT_SOURCE_DIR})
set(DEPENDENCIES ${DEPENDENCIES} jsoncpp_lib)

if (WIN32)
    set(DEPENDENCIES ${DEPENDENCIES} ws2_32)
endif()

if (UNIX)
    find_package(wayland-client REQUIRED)
    set(INCLUDEDIRS ${INCLUDEDIRS} ${WAYLAND_CLIENT_INCLUDE})
    set(DEPENDENCIES ${DEPENDENCIES} ${WAYLAND_CLIENT_LIBRARIES})
endif()

if (ENABLE_ONNXRUNTIME)
    if (WIN32)
        if (DEFINED ORT_ROOT_DIR)
            message(STATUS "OnnxRuntime enabled.")
            set(INCLUDEDIRS ${INCLUDEDIRS} ${ORT_ROOT_DIR}/include)
            set(DEPENDENCIES ${DEPENDENCIES} ${ORT_ROOT_DIR}/lib/onnxruntime.lib)
            target_compile_definitions(sorakado PRIVATE ENABLE_SUPER_RESOLUTION USE_ONNX)
        else()
            message(STATUS "OnnxRuntime disabled.")
        endif()
    else()
        find_package(onnxruntime QUIET)
        if (onnxruntime_FOUND)
            message(STATUS "OnnxRuntime found.")
            set(DEPENDENCIES ${DEPENDENCIES} onnxruntime::onnxruntime)
            target_compile_definitions(sorakado PRIVATE ENABLE_SUPER_RESOLUTION USE_ONNX)
        else()
            message(STATUS "OnnxRuntime NOT found.")
        endif()
    endif()
elseif(ENABLE_LITERT)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)

    set(LITERT_CC_SDK_DIR "" CACHE PATH "Path to unpacked litert_cc_sdk directory")
    set(LITERT_PREBUILT_DIR "" CACHE PATH "Path to platform prebuilt directory containing libLiteRt")

    if(WIN32)
        set(_LITERT_C_API_LIB_NAME "libLiteRt.dll")
    elseif(APPLE)
        set(_LITERT_C_API_LIB_NAME "libLiteRt.dylib")
    else()
        set(_LITERT_C_API_LIB_NAME "libLiteRt.so")
    endif()

# Stage litert_cc_sdk/ and the target platform's libLiteRt together.
# On Windows, litert_cc_sdk/CMakeLists.txt generates libLiteRt.lib (IMPORTED_IMPLIB)
# from libLiteRt.dll via dumpbin /exports and lib /def if libLiteRt.lib is not present.
    set(_LITERT_SDK_STAGED "${CMAKE_BINARY_DIR}/litert_cc_sdk_staged")
    file(MAKE_DIRECTORY "${_LITERT_SDK_STAGED}")
    file(COPY "${LITERT_CC_SDK_DIR}/" DESTINATION "${_LITERT_SDK_STAGED}")
    file(COPY "${LITERT_PREBUILT_DIR}/${_LITERT_C_API_LIB_NAME}" DESTINATION "${_LITERT_SDK_STAGED}")

    add_subdirectory(
        "${_LITERT_SDK_STAGED}"
        "${CMAKE_BINARY_DIR}/litert_cc_sdk_build"
        EXCLUDE_FROM_ALL
    )

# litert_cc_api declares the SDK header tree, generated includes, Abseil, and
# FlatBuffers as PUBLIC dependencies, so linking litert_cc_api propagates
# those include directories automatically.
    set(DEPENDENCIES ${DEPENDENCIES} litert_cc_api)

    if(WIN32)
        add_custom_command(TARGET sorakado POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${_LITERT_SDK_STAGED}/libLiteRt.dll"
                "$<TARGET_FILE_DIR:sorakado>/libLiteRt.dll"
        )
    elseif(ANDROID)
        set(DEPENDENCIES
            ${DEPENDENCIES}
            "${_LITERT_SDK_STAGED}/${_LITERT_C_API_LIB_NAME}"
            log android dl
        )
    elseif(UNIX)
        set(DEPENDENCIES
            ${DEPENDENCIES}
            "${_LITERT_SDK_STAGED}/${_LITERT_C_API_LIB_NAME}"
            pthread dl
        )
        if(APPLE)
            set(_LITERT_RPATH "@loader_path")
        else()
            set(_LITERT_RPATH "$ORIGIN")
        endif()
        set_target_properties(sorakado PROPERTIES
            BUILD_RPATH "${_LITERT_RPATH}"
            INSTALL_RPATH "${_LITERT_RPATH}"
        )
    endif()
    target_compile_definitions(sorakado PRIVATE ENABLE_SUPER_RESOLUTION USE_LITERT)
endif()

target_include_directories(sorakado PUBLIC ${INCLUDEDIRS})
target_link_libraries(sorakado ${DEPENDENCIES})
