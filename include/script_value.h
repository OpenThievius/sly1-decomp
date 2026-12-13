// SPDX-License-Identifier: CC0-1.0
// The script machine's value (src/game/value.cpp): a tag and one word. Written for this project
// from what retail's code does.
//
// Eight bytes. The copy constructor and the assignment copy words 0x0 and 0x4
// and nothing else; CompareScriptNumbers walks its two arguments 8 bytes apart; the records that hold
// one put the next field right after it (ScriptValueNode: 0xC-byte entries of g_valueNodePool, next at
// +8; KeyedScriptValue: 0x10-byte entries of g_keyedValuePool, the value at +4, next at +0xC). A caller's
// local takes a 16-byte stack slot because GCC 2.95 gives a BLKmode local (two words, 4-byte
// aligned: no integer mode on a strict-alignment target) the EE's biggest alignment, 16; the
// slot is the compiler's, not the value's. The lq/sq copies around the callers' values move
// the 16- and 64-byte payloads that a tag 0x16..0x18 value points to (AcquireVectorPayload,
// AcquireMatrixPayload, AcquireQuadraticPayload; CloneScriptValue), never a value.
//
// A class: the constructor leaves the value unset (tag -1), the copy constructor and the
// assignment take a reference on the source's payload, and the destructor releases the value's
// own. A function that gives a value back returns it by value.
#ifndef SCRIPT_VALUE_H
#define SCRIPT_VALUE_H

#include "common.h"

struct ScriptValueNode;
struct ScriptFunctionRecord;
struct ScriptHostCall;     // script_builtin.h
struct BufferedStream;
struct Vec4;

// Tags: the setters, AreScriptValuesEqual (the comparison), CloneScriptValue (the deep copy),
// ReleaseScriptValuePayload / AddRefScriptValuePayload (the payload's release and reference), ReadScriptValueChain (the reader).
//   below 0x14: an operator node of ReadScriptValueChain, no payload (ScriptFormKind)
//   0x14 int (SetScriptValueInt)              0x15 float (SetScriptValueFloat)
//   0x16 vector, 16 bytes (SetScriptValueVector) 0x17 matrix, 0x40 bytes (SetScriptValueMatrix)
//   0x18 quadratic, 16 bytes (SetScriptValueQuadratic) 0x19 two floats (SetScriptValuePair)
//   0x1A three floats (SetScriptValueTriple)     0x1B bool (SetScriptValueBool)
//   0x1C symbol: a name's key (SetScriptValueSymbol) 0x1D built-in index (SetScriptValueBuiltin)
//   0x1E a chain of nodes (SetScriptValueChain) 0x1F a ScriptFunctionRecord (SetScriptValueFunction)
//   0x20 object pointer (SetScriptValueObject)   0x21 ScriptHostCall (SetScriptValueHostFunction)
//   0x22 nothing: SetScriptValueTag sets the tag alone (the built-ins' empty result)
//   -1 unset (the constructor)
enum ScriptValueTag {
    SCRIPT_TAG_EMPTY_LIST = 0x00,   // the empty list (also the first operator node kind)
    SCRIPT_TAG_INT = 0x14,
    SCRIPT_TAG_FLOAT = 0x15,
    SCRIPT_TAG_VECTOR = 0x16,
    SCRIPT_TAG_MATRIX = 0x17,
    SCRIPT_TAG_QUADRATIC = 0x18,    // three coefficients (c0, c1, c2) of a curve in a 16-byte payload: FitScriptQuadratic builds one with FitQuadraticCurve; the aim curves, spring gains and BlendQuad properties (ARG_QUADRATIC) hold them
    SCRIPT_TAG_FLOAT_PAIR = 0x19,
    SCRIPT_TAG_FLOAT_TRIPLE = 0x1A,
    SCRIPT_TAG_BOOL = 0x1B,
    SCRIPT_TAG_SYMBOL = 0x1C,       // a name: its key, which EvalScriptExpression looks up as a variable (EvalScriptVariable); the level's reader stores every name this way
    SCRIPT_TAG_BUILTIN = 0x1D,      // a built-in function: its index into g_scriptBuiltins, which EvalScriptCall calls through
    SCRIPT_TAG_LIST = 0x1E,
    SCRIPT_TAG_FUNCTION = 0x1F,
    SCRIPT_TAG_OBJECT = 0x20,       // a game object's pointer (GetScriptWorld, GetScriptCamera, FindScriptObject; an event handler's first argument)
    SCRIPT_TAG_HOST_FUNCTION = 0x21, // a ScriptHostCall: an object's method bound to it (ReadPropertyValue of a PROP_CALLABLE property)
    SCRIPT_TAG_NOTHING = 0x22,
    SCRIPT_TAG_UNSET = -1
};

// The operator node kinds below 0x14 that head a special form (EvalScriptExpression dispatches on
// the head node's tag); any other head (3, 4 and 0x12 included) makes the list a call. [inference] for the form names.
enum ScriptFormKind {
    SCRIPT_FORM_ASSIGN = 1,
    SCRIPT_FORM_DEFINE = 2,
    SCRIPT_FORM_ASSERT = 5,
    SCRIPT_FORM_IF = 6,
    SCRIPT_FORM_OR = 7,
    SCRIPT_FORM_AND = 8,
    SCRIPT_FORM_COND = 9,
    SCRIPT_FORM_ELSE = 10,          // the clause head of cond and case that always matches
    SCRIPT_FORM_CASE = 11,
    SCRIPT_FORM_LET = 12,
    SCRIPT_FORM_WHILE = 13,
    SCRIPT_FORM_LAMBDA = 14,
    SCRIPT_FORM_SEQUENCE = 15,
    SCRIPT_FORM_IMPORT = 16,
    SCRIPT_FORM_QUOTE = 17,
    SCRIPT_FORM_REST = 0x13         // in a parameter list: the next parameter takes the rest
};

// The payloads of tags 0x19 (two floats) and 0x1A (three floats): pooled (AcquirePairPayload,
// AcquireTriplePayload) and copied into the pooled block as one value (object_properties.cpp,
// SetExtraObjectPropertyPair, script_builtins.cpp).
struct ScriptValuePair { f32 v[2]; };
struct ScriptValueTriple { f32 v[3]; };

struct ScriptValue {
    s32 tag;                    // 0x00: the constructor (-1), the setters, ReleaseScriptValuePayload, AddRefScriptValuePayload
    union {
        s32 i;                  // 0x04: 0x14 0x1B 0x1D 0x21 (SetScriptValueInt, SetScriptValueBool, SetScriptValueBuiltin, SetScriptValueHostFunction)
        f32 f;                  // 0x04: 0x15 (SetScriptValueFloat, ConvertScriptValueToFloat, AreScriptValuesEqual)
        f32* v;                 // 0x04: 0x16..0x1A, the pooled floats (SetScriptValueVector..SetScriptValueTriple, AreScriptValuesEqual)
        void* p;                // 0x04: the word as an untyped pointer, the tag selecting its kind: 0x1C a symbol's key (SetScriptValueSymbol; the reader stores the stream's word);
                                //       0x20 an object of any kind (SetScriptValueObject: a class object, an animation player, a state walker, none of a common type);
                                //       and every pooled payload where one function serves several tags (CloneScriptValue, ReleaseScriptValuePayload, AreScriptValuesEqual)
                                //       or a built-in views a vector or matrix argument as the type its callee takes (Mat3, Mat4A, Quad16, Vec4)
        ScriptValueNode* node;  // 0x04: 0x1E (SetScriptValueChain, CloneScriptValue)
        ScriptFunctionRecord* rec; // 0x04: 0x1F (SetScriptValueFunction, CloneScriptValue)
        ScriptHostCall* host;   // 0x04: 0x21, set as `i` by SetScriptValueHostFunction (EvalScriptCall, CompareScriptValues)
    };

    // The 16-byte vector a tag 0x16 or 0x18 value points to (FindScriptObjectsInBox). Inlined on an
    // element past the first of an array, its `this` is a sum the inliner copies into a fresh
    // pseudo with no pointer flag, so a read through it is reloaded after a store
    // (matching/docs/toolchain/alias-classes.md, "An inline method's this").
    Vec4* Vector() const { return (Vec4*)v; }

    ScriptValue();
    ScriptValue(const ScriptValue& src);
    ~ScriptValue();
    ScriptValue& operator=(const ScriptValue& src);
};

typedef char check_ScriptValue[sizeof(ScriptValue) == 8 ? 1 : -1];

// A value in a chain: the 0xC-byte entries of g_valueNodePool, made by NewScriptValueNode (cleared and
// constructed), destroyed by DestroyScriptValueNode (the pool's callback), copied with its chain by
// CopyScriptValueChain, read from a stream by ReadScriptValueChain. A tag 0x1E value points to the first.
struct ScriptValueNode {
    ScriptValue value;              // 0x00: the element
    ScriptValueNode* next;          // 0x08: CopyScriptValueChain, ReadScriptValueChain

    ScriptValueNode() { value.tag = SCRIPT_TAG_UNSET; }
};

typedef char check_ScriptValueNode[sizeof(ScriptValueNode) == 0xC ? 1 : -1];

// A keyed value: the 0x10-byte entries of g_keyedValuePool, made by NewKeyedValue (cleared, the value
// constructed) and destroyed by DestroyKeyedValue (the pool's callback); CopyKeyedValueChain copies a list
// of them, AddKeyedValue pushes one, UpdateKeyedValue and FindKeyedValue find one by key.
struct KeyedScriptValue {
    s32 key;                    // 0x00: AddKeyedValue, UpdateKeyedValue, FindKeyedValue
    ScriptValue value;          // 0x04: AddKeyedValue, UpdateKeyedValue, FindKeyedValue
    KeyedScriptValue* next;     // 0x0C: AddKeyedValue, UpdateKeyedValue, FindKeyedValue

    KeyedScriptValue() { value.tag = SCRIPT_TAG_UNSET; }
};

typedef char check_KeyedScriptValue[sizeof(KeyedScriptValue) == 0x10 ? 1 : -1];

// A list of KeyedScriptValue: four bytes, made by NewKeyedList (AllocateZeroedFrontMemory(4), cleared), copied
// by CopyKeyedList; AddKeyedValue pushes at the head.
struct KeyedScriptValueList {
    KeyedScriptValue* head;           // 0x00: AddKeyedValue, UpdateKeyedValue, FindKeyedValue, CopyKeyedList
};

typedef char check_KeyedScriptValueList[sizeof(KeyedScriptValueList) == 4 ? 1 : -1];

// The tag 0x1F payload, a function value: the 0x14-byte entries of g_functionRecordPool, made by NewScriptFunctionRecord
// (cleared) and filled by EvalScriptLambda, copied by CopyScriptFunctionRecord (its first word given, or kept when 0).
// EvalScriptCall and RunScriptEventHandler run it; CompareScriptValues compares paramCount, takesRest, scope and body.
struct ScriptFunctionRecord {
    s32 scope;                     // 0x00: the scope it was defined in (EvalScriptLambda)
    s32 params;                    // 0x04: the chain of its parameter nodes, symbols (tag 0x1C) whose word is the
                                   //       parameter's key; RunScriptEventHandler binds the first to the object
    s32 paramCount;                // 0x08: how many parameters
    s32 takesRest;                 // 0x0C: 1 when a tag-0x13 marker makes it take the rest of the arguments
    s32 body;                      // 0x10: its body (EvalScriptBody)
};

typedef char check_ScriptFunctionRecord[sizeof(ScriptFunctionRecord) == 0x14 ? 1 : -1];

// value.cpp. A function that gives a value back takes the place to build it first (the
// address GCC passes for a class returned by value) and returns it.
ScriptHostCall* NewScriptHostCall(void);
void CopyScriptValueChain(ScriptValueNode* src, ScriptValueNode* dst, s32 first);
ScriptValueNode* NewScriptValueNode(void);
void DestroyScriptValueNode(ScriptValueNode* self);
void CopyScriptFunctionRecord(ScriptFunctionRecord* src, ScriptFunctionRecord* dst, s32 first);
ScriptFunctionRecord* NewScriptFunctionRecord(void);
s32 AreScriptValuesEqual(const ScriptValue* a, const ScriptValue* b);
void CloneScriptValue(const ScriptValue* src, ScriptValue* dst, s32 first);
void ReleaseScriptValuePayload(ScriptValue* self);
void AddRefScriptValuePayload(const ScriptValue* self);
void SetScriptValueTag(ScriptValue* self, s32 tag);
void SetScriptValueInt(ScriptValue* self, s32 value);
void SetScriptValueFloat(ScriptValue* self, f32 value);
void SetScriptValueBool(ScriptValue* self, s32 flag);
void SetScriptValueSymbol(ScriptValue* self, void* p);
void SetScriptValueBuiltin(ScriptValue* self, s32 value);
void SetScriptValueChain(ScriptValue* self, ScriptValueNode* node);
void SetScriptValueFunction(ScriptValue* self, ScriptFunctionRecord* rec);
void SetScriptValueVector(ScriptValue* self, f32* v);
void SetScriptValueMatrix(ScriptValue* self, f32* v);
void SetScriptValueQuadratic(ScriptValue* self, f32* v);
void SetScriptValuePair(ScriptValue* self, f32* v);
void SetScriptValueTriple(ScriptValue* self, f32* v);
void SetScriptValueObject(ScriptValue* self, void* p);
void SetScriptValueHostFunction(ScriptValue* self, s32 value);
ScriptValue ConvertScriptValueToInt(const ScriptValue* in);
ScriptValue ConvertScriptValueToFloat(const ScriptValue* in);
ScriptValueNode* ReadScriptValueChain(BufferedStream* rd);
ScriptValue AddKeyedValue(KeyedScriptValueList* list, s32 key, const ScriptValue* value);
ScriptValue UpdateKeyedValue(KeyedScriptValueList* list, s32 key, const ScriptValue* value);
s32 FindKeyedValue(KeyedScriptValueList* list, s32 key, ScriptValue* out);
void CopyKeyedList(KeyedScriptValueList* self, KeyedScriptValueList* out);
KeyedScriptValueList* NewKeyedList(void);
void InitScriptValuePools(void);
void ShutDownScriptValuePools(void);

#endif
