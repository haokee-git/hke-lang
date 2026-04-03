set(HKE_SOURCES
  main.cpp
  lexer.cpp
  parser.cpp
  sema.cpp
  codegen.cpp
  compiler.cpp
  ../common/diag.cpp
)

add_executable(hke ${HKE_SOURCES})
target_include_directories(hke PRIVATE ${CMAKE_SOURCE_DIR}/src)
