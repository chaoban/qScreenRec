# qScreenRec 自動化測試（Qt Test + CTest）
#
# 開啟：cmake -DQSR_BUILD_TESTS=ON …，或直接執行 scripts\test.ps1
# 原則：每個測試只編譯它需要的原始檔，主程式 qScreenRec.exe 的建置方式完全不變。
#
# 標籤（ctest -L <label>）：
#   unit         單元測試，幾秒內跑完，每次修改都要跑
#   ui           會建立視窗元件的測試（也屬於 unit）
#   integration  真的錄影＋呼叫 ffmpeg.exe，需要已登入的桌面與 ffmpeg（scripts\test.ps1 -Integration）

find_package(Qt6 REQUIRED COMPONENTS Test)

get_filename_component(QSR_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(SRC "${QSR_ROOT}/src")
get_filename_component(QSR_QT_BIN_DIR "${Qt6_DIR}/../../../bin" ABSOLUTE)

# 每個測試的完整 Qt Test 輸出另存 build-tests/test-logs/<測試名稱>.txt（scripts\test.ps1 失敗時會印出來）。
# 原因：從沒有主控台視窗的行程（例如遠端代跑）執行時，Qt Test 寫到 stdout 的內容會改送 OutputDebugString，
# ctest 的 --output-on-failure 就什麼都看不到；寫進檔案則一定有內容。
set(QSR_TEST_LOG_DIR "${CMAKE_BINARY_DIR}/test-logs")
file(MAKE_DIRECTORY "${QSR_TEST_LOG_DIR}")

# 整合測試用的 ffmpeg：執行時環境變數 QSR_FFMPEG 優先，其次 third_party/ffmpeg/ffmpeg.exe，最後自動尋找
set(QSR_TEST_FFMPEG "${QSR_ROOT}/third_party/ffmpeg/ffmpeg.exe")

# qsr_add_test(<name> LABELS <labels...> [SOURCES <src...>] [LIBS <libs...>] [TIMEOUT <sec>])
function(qsr_add_test name)
    cmake_parse_arguments(T "" "TIMEOUT" "LABELS;SOURCES;LIBS" ${ARGN})
    if(NOT T_TIMEOUT)
        set(T_TIMEOUT 120)
    endif()
    qt_add_executable(${name} ${name}.cpp ${T_SOURCES})
    set_target_properties(${name} PROPERTIES WIN32_EXECUTABLE OFF) # 主控台程式，測試輸出才看得到
    target_include_directories(${name} PRIVATE "${SRC}" "${PROJECT_BINARY_DIR}")
    target_compile_definitions(${name} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
        QSR_TEST_FFMPEG="${QSR_TEST_FFMPEG}")
    if(MSVC)
        target_compile_options(${name} PRIVATE /utf-8 /W3)
    endif()
    target_link_libraries(${name} PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test ${T_LIBS})
    # 兩份輸出：紀錄檔（一定有內容）＋ stdout（給 ctest --output-on-failure）
    add_test(NAME ${name} COMMAND ${name} -o "${QSR_TEST_LOG_DIR}/${name}.txt,txt" -o "-,txt")
    set_tests_properties(${name} PROPERTIES
        LABELS "${T_LABELS}"
        TIMEOUT ${T_TIMEOUT}
        # PATH：讓測試執行檔找得到 Qt 的 DLL（CMake 3.22 以上）
        # QT_FORCE_STDERR_LOGGING：沒有主控台視窗時也照常寫到 stdout，不改送 OutputDebugString
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${QSR_QT_BIN_DIR};QT_FORCE_STDERR_LOGGING=set:1")
endfunction()

# ── 與平台無關的單元測試 ─────────────────────────────────────────
qsr_add_test(tst_settings LABELS unit
    SOURCES ${SRC}/core/settings.cpp ${SRC}/core/settings.h)

qsr_add_test(tst_ffmpeg LABELS unit
    SOURCES ${SRC}/core/ffmpeg.cpp ${SRC}/core/ffmpeg.h
            ${SRC}/core/settings.cpp ${SRC}/core/settings.h)

qsr_add_test(tst_watermark LABELS unit
    SOURCES ${SRC}/core/watermark.cpp ${SRC}/core/watermark.h)

qsr_add_test(tst_license LABELS unit
    SOURCES ${SRC}/core/license.cpp ${SRC}/core/license.h)

qsr_add_test(tst_hotkeyedit LABELS unit ui
    SOURCES ${SRC}/ui/hotkeyedit.cpp ${SRC}/ui/hotkeyedit.h)

# ── 需要 Windows API 的測試 ─────────────────────────────────────
if(WIN32)
    set(QSR_CAPTURE_SOURCES
        ${SRC}/capture/capturer.cpp     ${SRC}/capture/capturer.h
        ${SRC}/capture/dxgicapturer.cpp ${SRC}/capture/dxgicapturer.h
        ${SRC}/capture/gdicapturer.cpp  ${SRC}/capture/gdicapturer.h)
    set(QSR_RECORDER_SOURCES
        ${SRC}/core/recorder.cpp  ${SRC}/core/recorder.h
        ${SRC}/core/ffmpeg.cpp    ${SRC}/core/ffmpeg.h
        ${SRC}/core/watermark.cpp ${SRC}/core/watermark.h
        ${SRC}/core/settings.cpp  ${SRC}/core/settings.h
        ${QSR_CAPTURE_SOURCES})

    qsr_add_test(tst_hotkey LABELS unit
        SOURCES ${SRC}/core/hotkey.cpp ${SRC}/core/hotkey.h
        LIBS user32)

    qsr_add_test(tst_autostart LABELS unit
        SOURCES ${SRC}/core/autostart.cpp ${SRC}/core/autostart.h)

    qsr_add_test(tst_capturer LABELS unit
        SOURCES ${QSR_CAPTURE_SOURCES}
        LIBS d3d11 dxgi user32 gdi32)

    qsr_add_test(tst_recorder LABELS unit
        SOURCES ${QSR_RECORDER_SOURCES}
        LIBS d3d11 dxgi winmm user32 gdi32)

    qsr_add_test(tst_settingsdialog LABELS unit ui
        SOURCES ${SRC}/ui/settingsdialog.cpp ${SRC}/ui/settingsdialog.h
                ${SRC}/ui/hotkeyedit.cpp     ${SRC}/ui/hotkeyedit.h
                ${SRC}/ui/theme.cpp          ${SRC}/ui/theme.h
                ${SRC}/core/autostart.cpp    ${SRC}/core/autostart.h
                ${SRC}/core/watermark.cpp    ${SRC}/core/watermark.h
                ${SRC}/core/settings.cpp     ${SRC}/core/settings.h
                ${QSR_CAPTURE_SOURCES}
        LIBS d3d11 dxgi dwmapi user32 gdi32 advapi32)

    qsr_add_test(tst_recorder_integration LABELS integration TIMEOUT 600
        SOURCES ${QSR_RECORDER_SOURCES}
        LIBS d3d11 dxgi winmm user32 gdi32)
endif()
