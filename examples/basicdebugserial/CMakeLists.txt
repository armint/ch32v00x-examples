
file(GLOB ADDITIONAL_SOURCES
        BasicDebugSerial.cpp
        BasicSerialWritable.cpp
)


add_example(
        basicdebugserial
        ${ADDITIONAL_SOURCES}
)
