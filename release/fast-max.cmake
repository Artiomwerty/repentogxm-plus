# fast.cmake plus three more OFF-by-default speed-ups.  Their tests have NOT
# been run for this recipe: they need the game executable (render chain), the
# official Lua 5.3.3 source (computed goto) or MSVC (draw packet).
include("${CMAKE_CURRENT_LIST_DIR}/fast.cmake")
set(ISAAC_VITA_GUEST_LINK_ID test:fast-max CACHE STRING "" FORCE)
set(ISAAC_VITA_RENDER_CHAIN_NATIVE ON CACHE BOOL "" FORCE)
set(ISAAC_VITA_LUA_VM_COMPUTED_GOTO ON CACHE BOOL "" FORCE)
set(ISAAC_VITA_GL_DRAW_PACKET ON CACHE STRING "" FORCE)
