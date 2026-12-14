# Research-only function-call tracer, not shipped.
set(TARGET GSSTracer)

add_library(${TARGET} SHARED
    src/BytecodeDump.cpp
    src/dllmain.cpp
    src/ParamText.cpp
    src/TraceFilter.cpp
    src/TraceHeader.cpp
    src/TraceText.cpp
    src/Tracer.cpp
    src/TracerConfig.cpp
    src/TracerLog.cpp
)

target_include_directories(${TARGET} PRIVATE src)
target_link_libraries(${TARGET} PUBLIC UE4SS PRIVATE GSSCommon)
