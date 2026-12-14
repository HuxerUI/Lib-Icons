foreach (var IN ITEMS PROBE_BINARY FULL_BINARY)
    if (NOT DEFINED ${var} OR NOT EXISTS "${${var}}")
        message(FATAL_ERROR "Missing required test binary ${var}: ${${var}}")
    endif ()
endforeach ()

file(SIZE "${PROBE_BINARY}" PROBE_SIZE)
file(SIZE "${FULL_BINARY}" FULL_SIZE)

message(STATUS "icons_size_probe: ${PROBE_SIZE} bytes; icons_contract_tests (full registry): ${FULL_SIZE} bytes (config=${BUILD_CONFIG})")

if (BUILD_CONFIG MATCHES "^(Release|RelWithDebInfo|MinSizeRel)$")
    math(EXPR DIFF "${FULL_SIZE} - ${PROBE_SIZE}")
    # Full 2,194-icon registry adds >191 KiB of icon bytecode and table metadata;
    # a 3-icon probe binary must be strictly smaller by at least 150 KiB in optimized builds.
    if (DIFF LESS 153600)
        message(FATAL_ERROR "Dead-stripping check failed: probe (${PROBE_SIZE} B) is not significantly smaller than full catalog (${FULL_SIZE} B)")
    endif ()
endif ()
