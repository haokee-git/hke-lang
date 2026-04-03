set(HLSP_SOURCES
  main.cpp
  server.cpp
  json.cpp
  ../common/diag.cpp
  ../hke/lexer.cpp
  ../hke/parser.cpp
  ../hke/sema.cpp
  ../hke/codegen.cpp
  ../hke/compiler.cpp
)

add_executable(hlsp ${HLSP_SOURCES})
target_include_directories(hlsp PRIVATE ${CMAKE_SOURCE_DIR}/src)
