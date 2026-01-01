
file(GLOB ADDITIONAL_SOURCES
        "DebugSerial.cpp"
        "SerialWritable.cpp"
        )


add_example(
        debugserial
        ${ADDITIONAL_SOURCES}
)
