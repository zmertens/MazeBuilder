set(BUILDINFO_TEMPLATE_DIR ${CMAKE_CURRENT_LIST_DIR})
set(BUILDINFO_INCLUDE_DIR "${CMAKE_BINARY_DIR}/generated/include")
set(BUILDINFO_HEADER "${BUILDINFO_INCLUDE_DIR}/MazeBuilder/buildinfo.h")
string(TIMESTAMP TIMESTAMP)

find_program(GIT_PATH git)
set(COMMIT_SHA "'unknown'")
if(GIT_PATH)
  execute_process(COMMAND ${GIT_PATH} log --pretty=format:'%h' -n 1
                  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
                  OUTPUT_VARIABLE _sha
                  ERROR_QUIET)
  if(_sha)
    set(COMMIT_SHA "${_sha}")
  endif()
endif()

configure_file(
  "${BUILDINFO_TEMPLATE_DIR}/buildinfo.h.in"
  "${BUILDINFO_HEADER}" @ONLY
)

function(BuildInfo target)
  target_include_directories(${target} PUBLIC $<BUILD_INTERFACE:${BUILDINFO_INCLUDE_DIR}>)
endfunction()
