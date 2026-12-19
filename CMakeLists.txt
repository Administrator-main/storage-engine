cmake_minimum_required(VERSION 3.20)

project(StorageCore
    VERSION 0.1.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_options(
    -Wall
    -Wextra
    -Wpedantic
)

add_library(storagecore_engine
    src/kv_store.cpp
)

target_include_directories(
    storagecore_engine PUBLIC include
)

add_executable(storagecore
    src/main.cpp
)

target_link_libraries(
    storagecore PRIVATE storagecore_engine
)

enable_testing()

add_executable(test_kv_store
    tests/test_kv_store.cpp
)

target_link_libraries(
    test_kv_store PRIVATE storagecore_engine
)

add_test(
    NAME kv_store_tests
    COMMAND test_kv_store
)

target_sources(storagecore_engine PRIVATE
    src/binary_record.cpp
)

add_executable(binary_demo
    src/binary_demo.cpp
)

target_link_libraries(
    binary_demo PRIVATE storagecore_engine
)

target_sources(storagecore_engine PRIVATE
    src/wal.cpp
)

add_executable(wal_demo
    src/wal_demo.cpp
)

target_link_libraries(
    wal_demo PRIVATE storagecore_engine
)

add_executable(test_wal
    tests/test_wal.cpp
)

target_link_libraries(
    test_wal PRIVATE storagecore_engine
)

add_test(
    NAME wal_tests
    COMMAND test_wal
)

target_sources(storagecore_engine PRIVATE
    src/wal_recovery.cpp
    src/persistent_kv_store.cpp
)

add_executable(persistent_demo
    src/persistent_demo.cpp
)

target_link_libraries(
    persistent_demo PRIVATE storagecore_engine
)

add_executable(test_recovery
    tests/test_recovery.cpp
)

target_link_libraries(
    test_recovery PRIVATE storagecore_engine
)

add_test(
    NAME recovery_tests
    COMMAND test_recovery
)

target_sources(storagecore_engine PRIVATE
    src/crc32.cpp
)

add_executable(test_crc32
    tests/test_crc32.cpp
)

target_link_libraries(
    test_crc32 PRIVATE storagecore_engine
)

add_test(
    NAME crc32_tests
    COMMAND test_crc32
)

target_sources(storagecore_engine PRIVATE
    src/wal_format.cpp
)

add_executable(wal_inspector
    src/wal_inspector.cpp
)

target_link_libraries(
    wal_inspector PRIVATE storagecore_engine
)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_test(
    NAME wal_inspector_tests
    COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_wal_inspector.py
        $<TARGET_FILE:persistent_demo>
        $<TARGET_FILE:wal_inspector>
)

target_sources(storagecore_engine PRIVATE
    src/wal_frame.cpp
)

add_executable(test_wal_frame
    tests/test_wal_frame.cpp
)

target_link_libraries(
    test_wal_frame PRIVATE storagecore_engine
)

add_test(
    NAME wal_frame_tests
    COMMAND test_wal_frame
)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_test(
    NAME wal_v3_tests
    COMMAND
        ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_wal_v3.py
        $<TARGET_FILE:persistent_demo>
        $<TARGET_FILE:wal_inspector>
)

target_sources(storagecore_engine PRIVATE
    src/sstable.cpp
)

add_executable(test_sstable
    tests/test_sstable.cpp
)

target_link_libraries(
    test_sstable PRIVATE storagecore_engine
)

add_test(
    NAME sstable_tests
    COMMAND test_sstable
)

add_executable(test_sstable_reader
    tests/test_sstable_reader.cpp
)

target_link_libraries(
    test_sstable_reader PRIVATE storagecore_engine
)

add_test(
    NAME sstable_reader_tests
    COMMAND test_sstable_reader
)

target_sources(storagecore_engine PRIVATE
    src/memtable.cpp
    src/flush.cpp
)

add_executable(test_memtable
    tests/test_memtable.cpp
)

target_link_libraries(
    test_memtable PRIVATE storagecore_engine
)

add_test(
    NAME memtable_tests
    COMMAND test_memtable
)

target_sources(storagecore_engine PRIVATE
    src/sstable_set.cpp
)

add_executable(test_lsm_read
    tests/test_lsm_read.cpp
)

target_link_libraries(
    test_lsm_read PRIVATE storagecore_engine
)

add_test(
    NAME lsm_read_tests
    COMMAND test_lsm_read
)

target_sources(storagecore_engine PRIVATE
    src/lsm_store.cpp
)

add_executable(test_lsm_store
    tests/test_lsm_store.cpp
)

target_link_libraries(
    test_lsm_store PRIVATE storagecore_engine
)

add_test(
    NAME lsm_store_tests
    COMMAND test_lsm_store
)

add_executable(test_lsm_crash
    tests/test_lsm_crash.cpp
)

target_link_libraries(
    test_lsm_crash PRIVATE storagecore_engine
)

add_test(
    NAME lsm_crash_tests
    COMMAND test_lsm_crash
)

target_sources(storagecore_engine PRIVATE
    src/compaction.cpp
)

add_executable(test_compaction
    tests/test_compaction.cpp
)

target_link_libraries(
    test_compaction PRIVATE storagecore_engine
)

add_test(
    NAME compaction_tests
    COMMAND test_compaction
)

target_sources(storagecore_engine PRIVATE
    src/manifest.cpp
)

add_executable(test_manifest
    tests/test_manifest.cpp
)

target_link_libraries(
    test_manifest PRIVATE storagecore_engine
)

add_test(
    NAME manifest_tests
    COMMAND test_manifest
)

add_executable(test_lsm_compaction
    tests/test_lsm_compaction.cpp
)

target_link_libraries(
    test_lsm_compaction PRIVATE storagecore_engine
)

add_test(
    NAME lsm_compaction_tests
    COMMAND test_lsm_compaction
)

add_executable(test_manifest_crash
    tests/test_manifest_crash.cpp
)

target_link_libraries(
    test_manifest_crash PRIVATE storagecore_engine
)

add_test(
    NAME manifest_crash_tests
    COMMAND test_manifest_crash
)

add_executable(test_garbage_collection
    tests/test_garbage_collection.cpp
)

target_link_libraries(
    test_garbage_collection PRIVATE storagecore_engine
)

add_test(
    NAME garbage_collection_tests
    COMMAND test_garbage_collection
)

find_package(Threads REQUIRED)

target_link_libraries(
    storagecore_engine PUBLIC Threads::Threads
)

add_executable(test_concurrent_lsm
    tests/test_concurrent_lsm.cpp
)

target_link_libraries(
    test_concurrent_lsm PRIVATE storagecore_engine
)

add_test(
    NAME concurrent_lsm_tests
    COMMAND test_concurrent_lsm
)

add_executable(benchmark_lsm
    benchmarks/benchmark_lsm.cpp
)

target_link_libraries(
    benchmark_lsm PRIVATE storagecore_engine
)
