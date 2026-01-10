
file(GLOB ADDITIONAL_SOURCES
        "${PROJECT_SOURCE_DIR}/examples/debugserial/DebugSerial.cpp"
        "${PROJECT_SOURCE_DIR}/examples/debugserial/SerialWritable.cpp"
)

add_example(
        flash
        ${ADDITIONAL_SOURCES}
)

target_include_directories(flash.elf PUBLIC "../debugserial")