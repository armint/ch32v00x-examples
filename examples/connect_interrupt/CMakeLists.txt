
file(GLOB ADDITIONAL_SOURCES
        "${PROJECT_SOURCE_DIR}/examples/debugserial/DebugSerial.cpp"
        "${PROJECT_SOURCE_DIR}/examples/debugserial/SerialWritable.cpp"
)


add_example(
        connect-interrupt
        ${ADDITIONAL_SOURCES}
)

target_include_directories(connect-interrupt.elf PUBLIC "../debugserial")