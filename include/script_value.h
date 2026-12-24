// SPDX-License-Identifier: CC0-1.0
// The values of the script language (src/game/script_value.cpp) and the records they point to. A script is
// a program in a small Lisp, stored in the level as the lists its evaluator walks
// (script_machine.cpp): code and data are the same values.
//
// A value is a tag and one word. Numbers, bools and symbols are held in the word. Vectors,
// matrices, quadratics, pairs and triples are floats in a reference-counted payload
// (script_memory.cpp), which copies of the value share: the copy constructor and the assignment add a
// reference and the destructor drops one. Lists, closures and bound methods are entries of the
// garbage-collected pools.
#ifndef SCRIPT_VALUE_H
#define SCRIPT_VALUE_H

#include "common.h"

struct ScriptCell;
struct ScriptScope;
struct ScriptClosure;
struct ScriptBoundMethod;   // script_builtin.h
struct BufferedStream;
struct PaddedQuadratic;     // shapes.h
struct Vec4;                // placed_object.h
struct Mat3;                // placed_object.h
struct Mat4A;               // shapes.h
struct ValueRange;          // value_range.h
struct ScriptMatrix;        // script_builtins.cpp
struct BaseObject;          // base_object.h
struct PlacedObject;        // placed_object.h
struct PlayingSound;        // playing_sound.h

// The kinds of value. The tags below SCRIPT_TAG_INT carry no payload: they are the empty list and
// the operators of ScriptFormKind.
enum ScriptValueTag {
    SCRIPT_TAG_UNSET = -1,
    SCRIPT_TAG_EMPTY_LIST = 0x00,
    SCRIPT_TAG_INT = 0x14,
    SCRIPT_TAG_FLOAT = 0x15,
    SCRIPT_TAG_VECTOR = 0x16,
    SCRIPT_TAG_MATRIX = 0x17,
    SCRIPT_TAG_QUADRATIC = 0x18,    // the coefficients of c0 + c1 t + c2 t^2
    SCRIPT_TAG_FLOAT_PAIR = 0x19,
    SCRIPT_TAG_FLOAT_TRIPLE = 0x1A,
    SCRIPT_TAG_BOOL = 0x1B,
    SCRIPT_TAG_SYMBOL = 0x1C,       // a name, as its number in the level's table of names; evaluates to the variable's value
    SCRIPT_TAG_BUILTIN = 0x1D,      // a built-in function, as its index in g_scriptBuiltins
    SCRIPT_TAG_LIST = 0x1E,
    SCRIPT_TAG_CLOSURE = 0x1F,
    SCRIPT_TAG_OBJECT = 0x20,       // a game object, or null
    SCRIPT_TAG_METHOD = 0x21,       // an object's method, bound to it
    SCRIPT_TAG_NOTHING = 0x22,      // the result of a function that returns none
};

// The operators that make a list a special form when they head it (EvalScriptExpression). A list
// with any other head is a call.
enum ScriptFormKind {
    SCRIPT_FORM_ASSIGN = 1,
    SCRIPT_FORM_DEFINE = 2,
    SCRIPT_FORM_ASSERT = 5,
    SCRIPT_FORM_IF = 6,
    SCRIPT_FORM_OR = 7,
    SCRIPT_FORM_AND = 8,
    SCRIPT_FORM_COND = 9,
    SCRIPT_FORM_ELSE = 10,          // heads the clause of cond and case that always matches
    SCRIPT_FORM_CASE = 11,
    SCRIPT_FORM_LET = 12,
    SCRIPT_FORM_WHILE = 13,
    SCRIPT_FORM_LAMBDA = 14,
    SCRIPT_FORM_SEQUENCE = 15,
    SCRIPT_FORM_IMPORT = 16,
    SCRIPT_FORM_QUOTE = 17,
    SCRIPT_FORM_REST = 19           // in a parameter list: the next parameter takes the remaining arguments as a list
};

// The payloads of the pairs (often a range: low, high) and the triples.
struct ScriptFloatPair { f32 v[2]; };
struct ScriptFloatTriple { f32 v[3]; };

struct ScriptValue {
    s32 tag;                    // its ScriptValueTag or, at the head of a form, its ScriptFormKind
    union {
        s32 i;                  // an int, a bool (0 or 1), a symbol's key, a built-in's index
        f32 f;
        void* p;                // an object of any class, or any payload
        f32* floats;            // the payload of a vector, matrix, quadratic, pair or triple, by index
        Vec4* vector;
        Mat4A* matrix;
        ScriptMatrix* matrixRows; // a matrix, copied row by row
        Mat3* rotation;         // a matrix's first three rows
        PaddedQuadratic* quadratic;
        ScriptFloatPair* pair;
        ValueRange* range;      // a pair, as a range
        ScriptFloatTriple* triple;
        ScriptCell* list;       // the first cell of a list
        ScriptClosure* closure;
        ScriptBoundMethod* method;
        BaseObject* object;     // an object, when a function needs its BaseObject part
        PlacedObject* placed;   // an object, when a function needs its frame
        PlayingSound* sound;    // a playing sound, which scripts hold as an int
    };

    // The vector of a vector value.
    Vec4* Vector() const { return vector; }

    ScriptValue();
    ScriptValue(const ScriptValue& src);
    ~ScriptValue();
    ScriptValue& operator=(const ScriptValue& src);
};

typedef char check_ScriptValue[sizeof(ScriptValue) == 8 ? 1 : -1];

// Whether a value is the bool false, or the bool true. For or, and, cond and while only the bool false is false. Both
// macros evaluate value twice.
#define IS_BOOL_FALSE(value) ((value).tag == SCRIPT_TAG_BOOL && (value).i == 0)
#define IS_BOOL_TRUE(value) ((value).tag == SCRIPT_TAG_BOOL && (value).i != 0)

// A cell of a list: an item and the rest of the list.
struct ScriptCell {
    ScriptValue value;
    ScriptCell* next;

    ScriptCell() { value.tag = SCRIPT_TAG_UNSET; }
};

typedef char check_ScriptCell[sizeof(ScriptCell) == 0xC ? 1 : -1];

// A key bound to a value: a variable of a scope, by its symbol's key, or an object's custom
// property, by its id.
struct ScriptBinding {
    s32 key;
    ScriptValue value;
    ScriptBinding* next;

    ScriptBinding() { value.tag = SCRIPT_TAG_UNSET; }
};

typedef char check_ScriptBinding[sizeof(ScriptBinding) == 0x10 ? 1 : -1];

// The custom properties of an object, newest first.
struct ScriptBindingList {
    ScriptBinding* head;
};

typedef char check_ScriptBindingList[sizeof(ScriptBindingList) == 4 ? 1 : -1];

// A function of the script: what a lambda evaluates to.
struct ScriptClosure {
    ScriptScope* scope;         // the scope the lambda was evaluated in, the parent of each call's scope
    ScriptCell* params;         // the parameters' symbols, with a SCRIPT_FORM_REST before the last when it takes a rest list
    s32 paramCount;             // the parameters before the rest marker
    s32 takesRest;              // whether a call gathers its remaining arguments into a list
    ScriptCell* body;           // the expressions a call evaluates in order
};

typedef char check_ScriptClosure[sizeof(ScriptClosure) == 0x14 ? 1 : -1];

#endif
