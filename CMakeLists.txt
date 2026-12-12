# ---------------------------------------------------------------
# Build file for the Caselaw Search Engine (C++17).
#
# Build (from the project folder):
#   cmake -S . -B build -G Ninja      (step 1: configure, only needed once)
#   cmake --build build               (step 2: compile; repeat after every change)
# ---------------------------------------------------------------

cmake_minimum_required(VERSION 3.16)
project(CaselawSearchEngine LANGUAGES CXX)

# Use standard C++17 (no compiler-specific extensions).
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Build optimised code by default ("Release"); -O2 = optimisation level 2.
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O2")

# Show helpful compiler warnings.
add_compile_options(-Wall -Wextra)

# Where the compiler looks for header files:
#   include/      our own headers (.h)
#   third_party/  external single-header libraries (json.hpp)
include_directories(include third_party)

# ---------------------------------------------------------------
# Programs
# ---------------------------------------------------------------

# build_index: reads cases.jsonl and builds the index files.
# More .cpp files are added to this list as we write them.
add_executable(build_index
    src/build_index.cpp
    src/indexer.cpp
    src/docindex.cpp
    src/tokenizer.cpp
    src/lexicon.cpp
    src/forward_index.cpp
    src/inverted_index.cpp
    src/barrels.cpp
)

# search: command-line search over the index (one query or type queries).
add_executable(search
    src/search_main.cpp
    src/search.cpp
    src/indexer.cpp
    src/added.cpp
    src/semantic.cpp
    src/trie.cpp
    src/docindex.cpp
    src/tokenizer.cpp
    src/lexicon.cpp
    src/inverted_index.cpp
    src/forward_index.cpp
    src/barrels.cpp
)

# autocomplete: finishes the last word of typed text, most frequent words first.
add_executable(autocomplete
    src/autocomplete_main.cpp
    src/search.cpp
    src/indexer.cpp
    src/added.cpp
    src/semantic.cpp
    src/trie.cpp
    src/docindex.cpp
    src/tokenizer.cpp
    src/lexicon.cpp
    src/inverted_index.cpp
    src/forward_index.cpp
    src/barrels.cpp
)

# server: web server (cpp-httplib) that answers search requests as JSON.
add_executable(server
    src/server_main.cpp
    src/search.cpp
    src/indexer.cpp
    src/added.cpp
    src/semantic.cpp
    src/trie.cpp
    src/docindex.cpp
    src/tokenizer.cpp
    src/lexicon.cpp
    src/inverted_index.cpp
    src/forward_index.cpp
    src/barrels.cpp
)
# cpp-httplib uses threads, and on Windows also the socket library (ws2_32).
find_package(Threads REQUIRED)
target_link_libraries(server PRIVATE Threads::Threads)
if(WIN32)
    target_link_libraries(server PRIVATE ws2_32)
endif()

# similar: shows the words most similar to a word (GloVe vectors, cosine).
add_executable(similar
    src/similar_main.cpp
    src/search.cpp
    src/indexer.cpp
    src/added.cpp
    src/semantic.cpp
    src/trie.cpp
    src/docindex.cpp
    src/tokenizer.cpp
    src/lexicon.cpp
    src/inverted_index.cpp
    src/forward_index.cpp
    src/barrels.cpp
)

# add_cases: adds new cases (.jsonl / .json / .txt) to a finished index, no rebuild.
add_executable(add_cases
    src/add_cases_main.cpp
    src/search.cpp
    src/indexer.cpp
    src/added.cpp
    src/semantic.cpp
    src/trie.cpp
    src/docindex.cpp
    src/tokenizer.cpp
    src/lexicon.cpp
    src/inverted_index.cpp
    src/forward_index.cpp
    src/barrels.cpp
)

# Unit tests.
add_executable(test_tokenizer
    tests/test_tokenizer.cpp
    src/tokenizer.cpp
)
add_executable(test_lexicon
    tests/test_lexicon.cpp
    src/lexicon.cpp
)
add_executable(test_forward_index
    tests/test_forward_index.cpp
    src/forward_index.cpp
    src/tokenizer.cpp
    src/lexicon.cpp
)
add_executable(test_inverted_index
    tests/test_inverted_index.cpp
    src/inverted_index.cpp
    src/forward_index.cpp
    src/tokenizer.cpp
    src/lexicon.cpp
)
add_executable(test_barrels
    tests/test_barrels.cpp
    src/barrels.cpp
    src/inverted_index.cpp
    src/forward_index.cpp
    src/tokenizer.cpp
    src/lexicon.cpp
)
add_executable(test_search
    tests/test_search.cpp
    src/search.cpp
    src/indexer.cpp
    src/added.cpp
    src/semantic.cpp
    src/trie.cpp
    src/docindex.cpp
    src/tokenizer.cpp
    src/lexicon.cpp
    src/inverted_index.cpp
    src/forward_index.cpp
    src/barrels.cpp
)
add_executable(test_trie
    tests/test_trie.cpp
    src/trie.cpp
    src/lexicon.cpp
)
add_executable(test_semantic
    tests/test_semantic.cpp
    src/semantic.cpp
)
add_executable(test_added
    tests/test_added.cpp
    src/added.cpp
    src/inverted_index.cpp
    src/forward_index.cpp
    src/tokenizer.cpp
    src/lexicon.cpp
)
add_executable(test_add_cases
    tests/test_add_cases.cpp
    src/search.cpp
    src/indexer.cpp
    src/added.cpp
    src/semantic.cpp
    src/trie.cpp
    src/docindex.cpp
    src/tokenizer.cpp
    src/lexicon.cpp
    src/inverted_index.cpp
    src/forward_index.cpp
    src/barrels.cpp
)
add_executable(test_indexer
    tests/test_indexer.cpp
    src/indexer.cpp
    src/docindex.cpp
    src/tokenizer.cpp
    src/lexicon.cpp
    src/forward_index.cpp
)

# On Windows (MinGW), link the C++ runtime into the .exe so it runs
# without needing extra DLL files next to it.
if(MINGW)
    target_link_options(build_index PRIVATE -static)
    target_link_options(add_cases PRIVATE -static)
    target_link_options(search PRIVATE -static)
    target_link_options(autocomplete PRIVATE -static)
    target_link_options(server PRIVATE -static)
    target_link_options(similar PRIVATE -static)
    target_link_options(test_tokenizer PRIVATE -static)
    target_link_options(test_lexicon PRIVATE -static)
    target_link_options(test_forward_index PRIVATE -static)
    target_link_options(test_inverted_index PRIVATE -static)
    target_link_options(test_barrels PRIVATE -static)
    target_link_options(test_search PRIVATE -static)
    target_link_options(test_trie PRIVATE -static)
    target_link_options(test_semantic PRIVATE -static)
    target_link_options(test_indexer PRIVATE -static)
    target_link_options(test_added PRIVATE -static)
    target_link_options(test_add_cases PRIVATE -static)
endif()

# Lets us run all tests with the command:  ctest --test-dir build
enable_testing()
add_test(NAME tokenizer COMMAND test_tokenizer)
add_test(NAME lexicon COMMAND test_lexicon)
add_test(NAME forward_index COMMAND test_forward_index)
add_test(NAME inverted_index COMMAND test_inverted_index)
add_test(NAME barrels COMMAND test_barrels)
add_test(NAME search COMMAND test_search)
add_test(NAME trie COMMAND test_trie)
add_test(NAME semantic COMMAND test_semantic)
add_test(NAME indexer COMMAND test_indexer)
add_test(NAME added COMMAND test_added)
add_test(NAME add_cases COMMAND test_add_cases)
