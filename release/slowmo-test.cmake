# v0.2.0-alpha plus keep speed: a room too heavy for 30 full frames per second
# drops frames instead of running in slow motion.  Not measured on a device.
# Use it exactly as release/v0.2.0-alpha.cmake (its header has the commands).
include("${CMAKE_CURRENT_LIST_DIR}/v0.2.0-alpha.cmake")
set(ISAAC_VITA_GUEST_LINK_ID test:slowmo CACHE STRING "" FORCE)
set(ISAAC_VITA_FULLSPEED_KEEP_SPEED ON CACHE BOOL "" FORCE)
