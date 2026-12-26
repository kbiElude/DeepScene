# Utils: what no other library owns and any of them could use. It depends on third-party code and the system, and on nothing of this project (a test,
# Layout, checks that). Each part is a folder: images (PNG and GIF files, comparing and putting images together), binary_io (bytes in and out), command_line (the arguments of a program, and the numbers in them), json,
# hashing (xxHash), cpu (what the processor can do), graphics (what the texels of a texture are, named in the words of no API), parallel (a loop over several threads, and a cheap mutex), statistics (a series of timings), strings (what is done to ASCII text), files (a file from the network, checked, unpacked, and
# the file system under them), ui (a window drawn with ImGui) and d3d12 (a command list run and waited for, a texture cleared).
file(GLOB_RECURSE Sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
                                            "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

add_library(Utils STATIC ${Sources})

# The stripes of XXH64 are done by StableHasherAvx2 (stable_hasher_avx2.cpp), which is built for AVX2 and nothing else is: StableHasher calls it only on a processor that has it.
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/hashing/stable_hasher_avx2.cpp" PROPERTIES COMPILE_OPTIONS "/arch:AVX2")

# stable_hasher.cpp uses the xxHash that ships with Zstandard.
target_include_directories(Utils PRIVATE "${APIInterceptor_SOURCE_DIR}/deps/zstd/lib/common")
target_include_directories(Utils PUBLIC  "${DemoVRPlayer_SOURCE_DIR}/src/libs")
target_link_libraries     (Utils PUBLIC  ImGui miniz bcrypt setupapi winhttp d3d12 dxgi)

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${Sources})
