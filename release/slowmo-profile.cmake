# slowmo-test.cmake plus the timing log: every 120 frames the port writes how
# long update, render and the rest took.  For finding the slow part, not for
# playing: the logging itself costs time.
include("${CMAKE_CURRENT_LIST_DIR}/slowmo-test.cmake")
set(ISAAC_VITA_GUEST_LINK_ID test:slowmo-profile CACHE STRING "" FORCE)
set(ISAAC_VITA_PHASE_PROFILE ON CACHE STRING "" FORCE)
set(ISAAC_VITA_LUA_COST_PROFILE ON CACHE STRING "" FORCE)
set(ISAAC_VITA_ROOM_LOG_MARKERS ON CACHE STRING "" FORCE)
