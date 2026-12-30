if(NOT DEFINED PUBLISH_DIR OR NOT IS_DIRECTORY "${PUBLISH_DIR}")
    message(FATAL_ERROR "Publish directory does not exist: ${PUBLISH_DIR}")
endif()

file(GLOB PDB_FILES LIST_DIRECTORIES false "${PUBLISH_DIR}/*.pdb")

if(PDB_FILES)
    list(LENGTH PDB_FILES PDB_COUNT)
    file(REMOVE ${PDB_FILES})
    message(STATUS "Removed ${PDB_COUNT} PDB debugging symbol file(s) from publish output.")
else()
    message(STATUS "No PDB debugging symbol files found in publish output.")
endif()
