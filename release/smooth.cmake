# fast.cmake aimed at stutter instead of frame rate:
#  - sheets drawn in the last 5 s stay in memory instead of being decoded again;
#  - image cache cap 24 MB instead of 12; the 16 MB free-memory guard is
#    unchanged, so the cache still shrinks first when memory runs low;
#  - music is fed between the sounds and images of a long load, so it should
#    not run dry on a floor change;
#  - larger decoded PNG rows may be reused too (same 4 MB reserve).
# Not run on a device.
include("${CMAKE_CURRENT_LIST_DIR}/fast.cmake")
set(ISAAC_VITA_GUEST_LINK_ID test:smooth CACHE STRING "" FORCE)
set(ISAAC_VITA_IMAGE_RETAIN_ADMIT_TOUCHED ON CACHE STRING "" FORCE)
set(ISAAC_VITA_IMAGE_RETAIN_BUDGET_MB 24 CACHE STRING "" FORCE)
set(ISAAC_VITA_NATIVE_PNG_REUSE_LARGE ON CACHE BOOL "" FORCE)
set(ISAAC_VITA_LOAD_MUSIC_FEED ON CACHE BOOL "" FORCE)
