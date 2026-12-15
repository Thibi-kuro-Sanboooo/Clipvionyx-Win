add_library(clip_core STATIC store.cpp)
target_link_libraries(clip_core PUBLIC clip_contract PRIVATE clip_sqlite)
