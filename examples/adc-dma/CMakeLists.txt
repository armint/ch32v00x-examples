
file(GLOB ADDITIONAL_SOURCES
        "${PROJECT_SOURCE_DIR}/examples/debugserial/DebugSerial.cpp"
        "${PROJECT_SOURCE_DIR}/examples/debugserial/SerialWritable.cpp"
)

add_example(
        adc-dma
        ${ADDITIONAL_SOURCES}
)

target_include_directories(adc-dma.elf PUBLIC "../debugserial")