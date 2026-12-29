# fast-max.cmake plus cheaper picture and fewer image reloads:
#  - laser sprites sampled without smoothing (slightly blockier lasers);
#  - the short full-screen glow drawn at half size;
#  - sheets drawn in the last 5 s are kept in memory instead of decoded again
#    (same 12 MB budget).
# The vitaGL library was compiled with the laser option; nothing here has run
# on a device, and the other two options' tests need the game executable.
include("${CMAKE_CURRENT_LIST_DIR}/fast-max.cmake")
set(ISAAC_VITA_GUEST_LINK_ID test:all-out CACHE STRING "" FORCE)
set(ISAAC_VITA_LASER_ATLAS_NEAREST ON CACHE BOOL "" FORCE)
set(ISAAC_VITA_TRANSIENT_BLOOM_HALF_RES ON CACHE BOOL "" FORCE)
set(ISAAC_VITA_IMAGE_RETAIN_ADMIT_TOUCHED ON CACHE STRING "" FORCE)
