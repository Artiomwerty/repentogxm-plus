# smooth.cmake plus one log record for every game update of 30 ms or more: how
# much of it was images, sounds, files or Lua.  For finding the cause of a
# stutter, not for playing.
include("${CMAKE_CURRENT_LIST_DIR}/smooth.cmake")
set(ISAAC_VITA_GUEST_LINK_ID test:stutter-log CACHE STRING "" FORCE)
set(ISAAC_VITA_PHASE_PROFILE ON CACHE STRING "" FORCE)
set(ISAAC_VITA_UPDATE_HITCH_PROBE ON CACHE BOOL "" FORCE)
set(ISAAC_VITA_FRAME_SPIKE_PROFILE ON CACHE STRING "" FORCE)
set(ISAAC_VITA_LUA_COST_PROFILE ON CACHE STRING "" FORCE)
set(ISAAC_VITA_ROOM_LOG_MARKERS ON CACHE STRING "" FORCE)
