include(FetchContent)

# The pinned upstream release still declares compatibility with CMake 3.5.
if(CMAKE_VERSION VERSION_GREATER_EQUAL 4.0)
    set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
endif()
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)

set(BUILD_SHARED_LIBS OFF)
set(WHISPER_BUILD_TESTS OFF)
set(WHISPER_BUILD_EXAMPLES OFF)
set(WHISPER_BUILD_SERVER OFF)
set(WHISPER_BUILD_IS_DEV OFF)
set(WHISPER_COREML OFF)
set(GGML_METAL OFF)
set(GGML_NATIVE OFF)
set(GGML_OPENMP OFF)
set(GGML_CCACHE OFF)
# The archive has no Git history. Keep upstream probes out of the parent worktree.
set(GIT_EXE FALSE)

set(RESONANCE_WHISPER_URL
    "https://codeload.github.com/ggml-org/whisper.cpp/tar.gz/refs/tags/v1.9.6"
    CACHE STRING "URL or local path to the pinned whisper.cpp source archive")
FetchContent_Declare(whisper_cpp
    URL "${RESONANCE_WHISPER_URL}"
    URL_HASH "SHA256=7ab15dc88022d2425ad94dcffd8abbf1b6d7018089b4e48d6b40780738e0b445"
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
)
FetchContent_MakeAvailable(whisper_cpp)
