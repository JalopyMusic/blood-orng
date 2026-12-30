"""python3 who.py LIBRARY   Ask a freshly built plug-in who it is: kind, four characters, name."""
import ctypes
import sys

library = ctypes.CDLL(sys.argv[1])
library.orng_au_who.argtypes = [ctypes.c_char_p, ctypes.c_size_t]
library.orng_au_who.restype = ctypes.c_uint32
room = ctypes.create_string_buffer(128)
n = library.orng_au_who(room, 128)
if n < 6 or room.raw[0] > 1:
    sys.exit("The plug-in is neither an effect nor an instrument, or has no name.")
print(("effect", "instrument")[room.raw[0]])
print(room.raw[1:5].decode("ascii"))
print(room.raw[5:n].decode("ascii"))
