find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Gui Test)

function(qxlsx_add_test name)
    add_executable(${name} ${name}.cpp ziputils.cpp ziputils.h)
    target_link_libraries(${name} PRIVATE
        QXlsx::QXlsx
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Test
    )
    target_compile_definitions(${name} PRIVATE
        QXLSX_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
    )
    # Next to the library, so a shared QXlsx is found on Windows.
    set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR})
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
endfunction()

qxlsx_add_test(tst_cellreference)
qxlsx_add_test(tst_document)
qxlsx_add_test(tst_zippackage)
