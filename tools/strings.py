#!/usr/bin/env python3
"""strings.py - what Magic Lantern's list of modules says about Filmback: a header for ml/.

GPL-2.0-or-later. Part of Filmback.
"""
import os

HERE = os.path.dirname(os.path.abspath(__file__))
SAYS = [
    ("Name", "Filmback"),
    ("Summary", "The camera as a film camera. Trash opens it."),
    ("Description", "Load a film, shoot raw, develop the whole roll in the camera."),
    ("Author", "au12"),
    ("License", "GPL-2.0-or-later"),
    ("Version", open(os.path.join(HERE, "..", "VERSION")).read().strip()),
    ("Website", "https://github.com/au12/Filmback-EOSR"),
]
for i, (name, value) in enumerate(SAYS):
    print('static char __module_string_%d_name[] MODULE_STRINGS_SECTION = "%s";' % (i, name))
    print('static char __module_string_%d_value[] MODULE_STRINGS_SECTION = "%s";' % (i, value))
print("#define MODULE_STRINGS() MODULE_STRINGS_START() \\")
for i in range(len(SAYS)):
    print("    MODULE_STRING(__module_string_%d_name, __module_string_%d_value) \\" % (i, i))
print("    MODULE_STRINGS_END()")
