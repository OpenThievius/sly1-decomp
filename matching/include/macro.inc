# SPDX-License-Identifier: CC0-1.0
#
# Label macros for assembly listings, for GNU as. A listing starts with `.include "macro.inc"`
# and is assembled with include/ on the path. They cover the forms the project's listings use
# and nothing else.

.ifndef SLY1_MACRO_INC
.set SLY1_MACRO_INC, 1

# glabel NAME: a function starts. A global function symbol, opened for the debugging directives.
.macro glabel name, binding=global
    .\binding "\name"
    .type "\name", @function
"\name":
    .ent "\name"
.endm

# endlabel NAME: a function ends; its size runs from its label to here.
.macro endlabel name
    .size "\name", . - "\name"
    .end "\name"
.endm

# alabel NAME: a second entry point inside a function.
.macro alabel name, binding=global
    .\binding "\name"
    .type "\name", @function
"\name":
    .aent "\name"
.endm

# jlabel NAME: a jump-table target inside a function.
.macro jlabel name, binding=global
    .\binding "\name"
"\name":
.endm

# dlabel NAME: a datum starts. A global object symbol.
.macro dlabel name, binding=global
    .\binding "\name"
    .type "\name", @object
"\name":
.endm

# enddlabel NAME: a datum ends; its size runs from its label to here.
.macro enddlabel name
    .size "\name", . - "\name"
.endm

# nonmatching NAME[, SIZE]: marks a symbol that is not yet C; it emits nothing.
.macro nonmatching name, size=1
.endm

.endif
