"""python3 who.py LIBRARY   Ask a freshly built plug-in who it is: kind, four characters, name, and what it asks of the host."""
import ctypes
import sys

library = ctypes.CDLL(sys.argv[1])
library.orng_au_who.argtypes = [ctypes.c_char_p, ctypes.c_size_t]
library.orng_au_who.restype = ctypes.c_uint32
room = ctypes.create_string_buffer(128)
n = library.orng_au_who(room, 128)
if n < 6 or room.raw[0] not in (0, 1, 3):
    sys.exit("The plug-in is neither an effect nor an instrument, nor one for notes alone, or has no name.")
print(("effect", "instrument", "", "notes")[room.raw[0]])
print(room.raw[1:5].decode("ascii"))
print(room.raw[5:n].decode("ascii"))
# What it wants beside its sound, as orng_wants says: 1 a second input, 2 the song, 4 notes going out. 0 without that function.
library.orng_au_wants.argtypes = []
library.orng_au_wants.restype = ctypes.c_uint32
print(library.orng_au_wants())
