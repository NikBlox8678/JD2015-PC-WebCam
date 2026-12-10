"""Read-only controller inventory through the same SDL build as the game."""
from pathlib import Path
import ctypes as c
root=Path(__file__).resolve().parents[2]
sdl=c.CDLL(str(root/'build/SDL3.dll'))
sdl.SDL_Init.argtypes=[c.c_uint32];sdl.SDL_Init.restype=c.c_bool
sdl.SDL_GetError.restype=c.c_char_p
sdl.SDL_GetGamepads.argtypes=[c.POINTER(c.c_int)];sdl.SDL_GetGamepads.restype=c.POINTER(c.c_uint32)
sdl.SDL_GetGamepadNameForID.argtypes=[c.c_uint32];sdl.SDL_GetGamepadNameForID.restype=c.c_char_p
sdl.SDL_GetGamepadTypeForID.argtypes=[c.c_uint32];sdl.SDL_GetGamepadTypeForID.restype=c.c_int
sdl.SDL_free.argtypes=[c.c_void_p]
if not sdl.SDL_Init(0x2000):raise RuntimeError(sdl.SDL_GetError())
count=c.c_int()
ids=sdl.SDL_GetGamepads(c.byref(count))
print(f'SDL gamepads connected: {count.value}')
for i in range(count.value):
    identifier=ids[i]
    print(identifier,sdl.SDL_GetGamepadNameForID(identifier).decode(),f'type={sdl.SDL_GetGamepadTypeForID(identifier)}')
sdl.SDL_free(ids)
sdl.SDL_Quit()
