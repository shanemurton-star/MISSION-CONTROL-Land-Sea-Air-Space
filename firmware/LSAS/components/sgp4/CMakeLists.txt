idf_component_register(
    SRCS "brent.cpp" "sgp4coord.cpp" "sgp4ext.cpp" "sgp4io.cpp"
         "sgp4pred.cpp" "sgp4unit.cpp" "visible.cpp"
    INCLUDE_DIRS "."
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error=maybe-uninitialized)
