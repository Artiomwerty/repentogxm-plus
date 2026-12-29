# smooth.cmake without the Repentance water surface and floor colour tint, as
# the port's original effects profile does: fewer full-screen passes on the
# floors that use them, and those floors look plainer.
include("${CMAKE_CURRENT_LIST_DIR}/smooth.cmake")
set(ISAAC_VITA_GUEST_LINK_ID test:smooth-lite CACHE STRING "" FORCE)
set(ISAAC_VITA_EFFECTS_PROFILE_WATER OFF CACHE STRING "" FORCE)
set(ISAAC_VITA_EFFECTS_PROFILE_KEEP_COLOR_MODIFIER OFF CACHE STRING "" FORCE)
