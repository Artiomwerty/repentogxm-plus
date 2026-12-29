# slowmo-test.cmake plus two exact speed-ups that v0.2.0-alpha ships OFF.
# Their host tests pass (test_sse_lower_semantics.py --cc gcc with 300
# iterations, test_heap_import_lean2.sh).  No device measurement.
include("${CMAKE_CURRENT_LIST_DIR}/slowmo-test.cmake")
set(ISAAC_VITA_GUEST_LINK_ID test:fast CACHE STRING "" FORCE)
set(ISAAC_VITA_TRANSLATED_CPU_F32_VFP ON CACHE BOOL "" FORCE)
set(ISAAC_VITA_HEAP_IMPORT_LEAN2 ON CACHE BOOL "" FORCE)
