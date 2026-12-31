# fast.cmake aimed at stutter instead of frame rate:
#  - sheets drawn in the last 5 s stay in memory instead of being decoded again;
#  - image cache cap 24 MB instead of 12; the 16 MB free-memory guard is
#    unchanged, so the cache still shrinks first when memory runs low;
#  - music is fed between the sounds and images of a long load, so it should
#    not run dry on a floor change;
#  - larger decoded PNG rows may be reused too (same 4 MB reserve).
#  - the room backup made on every door (73 + 40 ms before v0.2.0's own work on
#    it) resets and copies only what changed;
#  - the four copies of the floor's rooms take 16 MB of the game's 81 MB heap
#    instead of 41, which puts off the out-of-memory crash of long sessions;
#  - button prompts use the game's own Vita icons;
# Not run on a device.
include("${CMAKE_CURRENT_LIST_DIR}/fast.cmake")
set(ISAAC_VITA_GUEST_LINK_ID test:smooth3 CACHE STRING "" FORCE)
set(ISAAC_VITA_IMAGE_RETAIN_ADMIT_TOUCHED ON CACHE STRING "" FORCE)
set(ISAAC_VITA_IMAGE_RETAIN_BUDGET_MB 24 CACHE STRING "" FORCE)
set(ISAAC_VITA_NATIVE_PNG_REUSE_LARGE ON CACHE BOOL "" FORCE)
set(ISAAC_VITA_LOAD_MUSIC_FEED ON CACHE BOOL "" FORCE)
set(ISAAC_VITA_ROOM_BACKUP_FAST ON CACHE BOOL "" FORCE)
set(ISAAC_VITA_ROOM_BACKUP_COMPACT ON CACHE BOOL "" FORCE)
set(ISAAC_VITA_BUTTON_ICONS ON CACHE BOOL "" FORCE)
# fast.cmake's F32_VFP grows the program by 2.4 MB (19.1 -> 21.5 MB). Here that
# memory is worth more to the image cache, so it is off, as in the release.
set(ISAAC_VITA_TRANSLATED_CPU_F32_VFP OFF CACHE BOOL "" FORCE)
