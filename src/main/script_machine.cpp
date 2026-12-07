// SPDX-License-Identifier: CC0-1.0
// The script machine's built-in functions (the table g_scriptBuiltins, which EvalScriptCall calls through,
// lists them from AddScriptValues on), their helpers and the collector's mark stacks: one source
// file, 0x112698 to 0x11AE78 (.rodata from 0x248FE0, .data from 0x259938 to 0x25C250, no .bss).
// A built-in has ScriptBuiltinFn's signature (script_builtin.h); the evaluator (EvalScriptExpression) and the
// handlers it dispatches to take an expression (a chain of ScriptValueNode) and the scope, and
// return the value.
#include "common.h"
#include "game_clock.h"
#include "asm_functions.h"
#include "vu0.h"
#include "entry_pool.h"
#include "asm_func.h"
#include "vu0.h"
#include "world.h"
#include "globals.h"
#include "shapes.h"
#include "collider.h"
#include "script_value.h"
#include "script_builtin.h"
#include "queued_call.h"
#include "aim_blend_grid.h"
#include "vu0.h"
#include "object_finder.h"
#include "pad_record.h"
#include "functions/base_object.h"
#include "functions/effect_spawner.h"
#include "functions/heap.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/random.h"
#include "functions/sound_system.h"
#include "functions/switched_collider.h"
#include "functions/text_format.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/collider_span.h"
#include "functions/matrix.h"
#include "functions/object_properties.h"
#include "functions/value_pools.h"

// The mark stacks of the collector (DrainMarkStacks walks them; value.cpp's functions run it through
// CollectScriptPools). Its constructor (ConstructMarkStacks) and destructor (DestructMarkStacks) are defined below at
// their places; the compiler's initializer, constructor and destructor for this file are
// ConstructScriptMachineStatics, ConstructScriptMachineStaticsAtStartup and DestroyScriptMachineStaticsAtExit (config/us/generated.tsv).
// A pooled entry the collector marks: a scope (a count and that many values from 0x04, its
// chain of keyed values at 0x14) or a value node (a tag, a payload, the next node at 0x08).
struct MarkEntry {
    s32 tag;                // 0x00
    MarkEntry* payload;     // 0x04
    MarkEntry* next;        // 0x08
    MarkEntry* nextKeyed;   // 0x0C
    MarkEntry* f10;         // 0x10
    MarkEntry* keyedChain;  // 0x14
};

// A tag 0x1F payload as the collector reads it: the function record EvalScriptLambda makes, with
// its defining scope, its chain of parameter nodes, its parameter count, whether it takes the rest
// of the arguments as a list, and its body.
struct MarkRecord {
    MarkEntry* scope;       // 0x00
    MarkEntry* nodes;       // 0x04
    s32 paramCount;         // 0x08
    s32 takesRest;          // 0x0C
    MarkEntry* body;        // 0x10
};

// g_markStacks: the collector's roots and its three mark stacks. Each is a count followed by its
// items; ResetMarkRoots clears the two root counts, CollectScriptPools the three stack counts.
struct MarkStacks {
    s32 rootCount;              // 0x0000: AddUniqueMarkRoot
    MarkEntry* roots[0x140];    // 0x0004
    s32 listCount;              // 0x0504: AddMarkRootList
    KeyedScriptValueList* lists[0x80]; // 0x0508
    s32 objectCount;            // 0x0708: PushMarkObject, PopMarkObject
    MarkEntry* objects[0x200];  // 0x070C
    s32 chainCount;             // 0x0F0C: PushMarkChain, PopMarkChain
    MarkEntry* chains[0x100];   // 0x0F10
    s32 recordCount;            // 0x1310: PushMarkRecord, PopMarkRecord
    MarkRecord* records[0x400]; // 0x1314
    u8 pad2314[4];              // 0x2314: to the label's end
    MarkStacks();
    ~MarkStacks();
};

// The table of one-float math functions CallScriptMathFunction calls by index (src/libm, and
// WrapAngle).
typedef f32 (*ScriptMathFn)(f32 x);

// The two floats of tag 0x19, copied as one 8-byte value.
struct ScriptFloatPair {
    f32 v[2];
};

// A row of the 0x40-byte block of tag 0x17 (AcquireMatrixPayload), 16-aligned: copied with lq/sq.
struct __attribute__((aligned(16))) MatrixRow {
    f32 f[4];               // 0x00
};

// What RotateMatrixUpright fills in for BuildMatrixFromRotationAndTranslation: 0x30 bytes.
struct UprightBasis {
    u8 bytes[0x30];         // 0x00
};

// A sample's 16-aligned quadword and 0x30-byte rotation, as SampleAnimationFrameChain fills them in the
// untyped back-memory buffers SampleScriptAnimation allocates.
struct __attribute__((aligned(16))) ScriptSampleQuad {
    f32 f[4];
};
struct __attribute__((aligned(16))) ScriptSampleRotation {
    f32 f[12];
};

// The pools (value.cpp).
extern EntryPool g_valueNodePool;
extern EntryPool g_scopePool;
extern EntryPool g_keyedValuePool;
extern EntryPool g_payloadPool;
extern EntryPool g_propertyRefPool;

extern "C" void* FillMemory(void* p, s32 value, s32 size);

// Other files' functions the built-ins call.
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

// The table's records (script_builtin.h): g_scheduleScriptCallArgCount (0x259DE8) is the count word of
// the last record of the first label (ScheduleScriptCall's, 0x259DE4), the one word ScheduleScriptCall
// reads.
extern ScriptBuiltin g_scriptBuiltins[];
extern s32 g_scheduleScriptCallArgCount;
extern const char g_assertFailedMessage[];

// This file's functions. The built-ins (ScriptBuiltinFn) and their helpers:
ScriptValue IgnoreScriptArgument(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue IgnoreScriptArguments(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue DiscardScriptArgument(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue TestScriptWordsEqual(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue CompareScriptNumbers(ScriptValue* args, s32 mode);
ScriptValue TestScriptLess(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue TestScriptLessOrEqual(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue TestScriptGreater(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue TestScriptGreaterOrEqual(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue TestScriptValuesIdentical(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue CompareScriptValues(ScriptValue* a, ScriptValue* b);
ScriptValue TestScriptEqual(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue IsScriptBool(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue IsScriptNumber(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue IsScriptFloat(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue IsScriptInt(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue IsScriptPointer(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue IsScriptVector(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue IsScriptMatrix(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue IsScriptVector4(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue IsScriptFloatPair(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue IsScriptFloatTriple(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue IsScriptList(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue IsScriptEmptyList(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue IsScriptRef(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue IsScriptNullRef(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue IsScriptHostFunction(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue IsScriptFunction(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue TestScriptNearlyEqual(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue IsScriptFalse(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue PrependScriptListItem(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptListHead(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptListTail(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue SetScriptListCell(s32 count, ScriptValue* args, ScriptScope* scope, s32 mode);
ScriptValue SetScriptListHead(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue SetScriptListTail(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptListLength(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptListItem(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue TestScriptListContains(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue ReturnScriptArgument(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue MapScriptList(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue FilterScriptList(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue ForEachScriptListItem(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue EvalScriptArgument(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue MakeScriptVector(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue MakeScriptMatrix(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue SetScriptVoiceParam(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue MakeScriptVector4FromThree(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue MakeScriptFloatPair(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue MakeScriptFloatTriple(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptVectorElement(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue SetScriptRandomSeed(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptRandomFloat(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue CallScriptMathFunction(ScriptValue* arg, s32 index);
ScriptValue GetScriptSquareRoot(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptSine(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptCosine(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptTangent(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptArcSine(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptArcCosine(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptArcTangent(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue WrapScriptAngle(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptAtan2(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptBallisticVelocity(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptAngleAndAxis(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue TransposeScriptMatrix(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue InvertScriptMatrix(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue TransformScriptMatrixByObject(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptMatrixTranslation(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptMatrixRotation(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptMatrixEuler(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptMatrixAxisAngle(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue MakeScriptUprightObjectMatrix(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue EvalScriptQuadratic(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue EvalScriptClampedQuadratic(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue MakeScriptVector4FromFour(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue ClampScriptToRange(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue TestScriptInsideRange(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue ConvertScriptFloatToInt(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue RoundScriptFloatUp(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue RoundScriptFloat(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue TruncateScriptFloat(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptAbsolute(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptMaximum(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptMinimum(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptRemainder(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptClock(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue ScheduleScriptCall(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue SetScriptObjectEventTimer(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue DispatchScriptObjectProperty(s32 count, ScriptValue* args, ScriptScope* scope, s32 kind);
ScriptValue AddScriptObjectProperty(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue SetScriptExtraObjectProperty(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue UpdateScriptObjectProperty(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptObjectProperty(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue FindScriptObject(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue FindScriptObjectList(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue FindScriptObjectById(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue FindScriptObjectListById(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptControlledObject(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptWorld(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptCamera(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GatherScriptObjectsById(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue FindScriptObjectsInSphere(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue CollectScriptObjectHits(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue FindScriptObjectHit(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue TransformScriptPointBetweenFrames(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue TransformScriptDirectionBetweenFrames(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue TransformScriptRotationBetweenFrames(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue StartScriptEffect(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue StopScriptEffect(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue StartScriptPadRecordPattern(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue SendScriptPointEventToWorldListener(s32 count, ScriptValue* args, ScriptScope* scope);

u128* CopyQuadword(u128* out, void* src);
u128* StoreQuadword(u128* out, u128 v);
u128* StoreFloatAsQuadword(u128* out, f32 f);
u128 ScaleQuadword(u128 a, u128 b);
Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);

// The evaluator (EvalScriptExpression) and the handlers it dispatches to by the expression's kind.
ScriptValue EvalScriptVariable(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptAssign(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptDefine(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptAssert(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptIf(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptOr(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptCond(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptCase(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptLet(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptWhile(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptLambda(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptBody(ScriptValueNode* list, ScriptScope* scope);
ScriptValue EvalScriptSequence(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptCall(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptImportScope(ScriptValueNode* expr, ScriptScope* scope);
ScriptValue EvalScriptExpression(ScriptValueNode* expr, ScriptScope* scope);

// The scopes.
void SetScriptScopeParent(ScriptScope* scope, ScriptScope* parent);
void AddScriptScopeParent(ScriptScope* scope, ScriptScope* parent);
ScriptValue DefineScriptVariable(ScriptScope* scope, s32 key, ScriptValue* value);
ScriptValue AssignScriptVariable(ScriptScope* scope, s32 key, ScriptValue* value);
s32 LookupScriptVariable(ScriptScope* scope, s32 key, s32 flag, ScriptValue* out);
ScriptValue* FindScriptVariable(ScriptScope* scope, s32 key, s32 flag);
void CopyScriptScope(ScriptScope* src, ScriptScope* dst);
ScriptScope* NewScriptScope(void);
void ReleaseScriptScope(void);

// The collector.
void ResetMarkRoots(MarkStacks* self);
void ShutDownMarkRoots(MarkStacks* stacks);
void AddUniqueMarkRoot(MarkStacks* self, MarkEntry* value);
void AddMarkRootList(MarkStacks* self, KeyedScriptValueList* list);
void PushMarkObject(MarkStacks* self, MarkEntry* value);
MarkEntry* PopMarkObject(MarkStacks* self);
void PushMarkChain(MarkStacks* self, MarkEntry* value);
MarkEntry* PopMarkChain(MarkStacks* self);
void PushMarkRecord(MarkStacks* self, MarkRecord* value);
MarkRecord* PopMarkRecord(MarkStacks* self);
void MarkPoolLiveEnds(MarkStacks* stacks);
void DrainMarkStacks(MarkStacks* self);
void CollectScriptPools(MarkStacks* self);

// Tables of functions this file's code reads: the math functions of CallScriptMathFunction.
extern "C" f32 Arctangent(f32 x);
extern "C" f32 Cosine(f32 x);
extern "C" f32 Sine(f32 x);
extern "C" f32 Tangent(f32 x);
extern "C" f32 Arccosine(f32 x);
extern "C" f32 Arcsine(f32 x);
extern "C" f32 SquareRoot(f32 x);

// The rest of the built-ins the table lists.
ScriptValue AddScriptValues(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue SubtractScriptValues(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue MultiplyScriptValues(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue DivideScriptValues(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue AppendScriptLists(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptDotProduct(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptCrossProduct(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptVectorLength(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptDistance(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptDistanceSquared(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue NormalizeScriptVector(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue ProjectScriptVector(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue RemoveScriptVectorComponent(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue InterpolateScriptRotation(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue MakeScriptDirectionMatrix(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue FindScriptObjectsInBox(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue GetScriptPointAheadOfCamera(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue SampleScriptAnimation(s32 count, ScriptValue* args, ScriptScope* scope);

ScriptMathFn g_scriptMathFunctions[8] = { SquareRoot, Sine, Cosine, Tangent, Arcsine, Arccosine, Arctangent, WrapAngle };
ScriptBuiltin g_scriptBuiltins[125] = {
    { AddScriptValues, 1, 1 },
    { SubtractScriptValues, 1, 1 },
    { MultiplyScriptValues, 1, 1 },
    { DivideScriptValues, 1, 1 },
    { IgnoreScriptArgument, 1, 0 },
    { IgnoreScriptArguments, 0, 1 },
    { DiscardScriptArgument, 1, 0 },
    { TestScriptWordsEqual, 2, 0 },
    { TestScriptLess, 2, 0 },
    { TestScriptLessOrEqual, 2, 0 },
    { TestScriptGreater, 2, 0 },
    { TestScriptGreaterOrEqual, 2, 0 },
    { TestScriptValuesIdentical, 2, 0 },
    { TestScriptEqual, 2, 0 },
    { IsScriptBool, 1, 0 },
    { IsScriptNumber, 1, 0 },
    { IsScriptInt, 1, 0 },
    { IsScriptFloat, 1, 0 },
    { IsScriptPointer, 1, 0 },
    { IsScriptVector, 1, 0 },
    { IsScriptMatrix, 1, 0 },
    { IsScriptVector4, 1, 0 },
    { IsScriptFloatPair, 1, 0 },
    { IsScriptFloatTriple, 1, 0 },
    { IsScriptList, 1, 0 },
    { IsScriptEmptyList, 1, 0 },
    { IsScriptRef, 1, 0 },
    { IsScriptNullRef, 1, 0 },
    { IsScriptHostFunction, 1, 0 },
    { IsScriptFunction, 1, 0 },
    { TestScriptNearlyEqual, 3, 0 },
    { IsScriptFalse, 1, 0 },
    { PrependScriptListItem, 2, 0 },
    { GetScriptListHead, 1, 0 },
    { GetScriptListTail, 1, 0 },
    { SetScriptListHead, 2, 0 },
    { SetScriptListTail, 2, 0 },
    { GetScriptListLength, 1, 0 },
    { GetScriptListItem, 2, 0 },
    { TestScriptListContains, 2, 0 },
    { ReturnScriptArgument, 0, 1 },
    { AppendScriptLists, 0, 1 },
    { MapScriptList, 2, 0 },
    { FilterScriptList, 2, 0 },
    { ForEachScriptListItem, 2, 0 },
    { EvalScriptArgument, 1, 0 },
    { MakeScriptVector, 3, 0 },
    { MakeScriptMatrix, 0, 1 },
    { MakeScriptVector4FromThree, 3, 0 },
    { MakeScriptFloatPair, 2, 0 },
    { MakeScriptFloatTriple, 3, 0 },
    { GetScriptVectorElement, 1, 1 },
    { SetScriptRandomSeed, 1, 0 },
    { GetScriptRandomFloat, 2, 0 },
    { GetScriptSquareRoot, 1, 0 },
    { GetScriptSine, 1, 0 },
    { GetScriptCosine, 1, 0 },
    { GetScriptTangent, 1, 0 },
    { GetScriptArcSine, 1, 0 },
    { GetScriptArcCosine, 1, 0 },
    { GetScriptArcTangent, 1, 0 },
    { WrapScriptAngle, 1, 0 },
    { GetScriptAtan2, 2, 0 },
    { GetScriptDotProduct, 2, 0 },
    { GetScriptCrossProduct, 2, 0 },
    { GetScriptVectorLength, 1, 0 },
    { GetScriptDistance, 1, 1 },
    { GetScriptDistanceSquared, 1, 1 },
    { NormalizeScriptVector, 1, 1 },
    { ProjectScriptVector, 2, 0 },
    { RemoveScriptVectorComponent, 2, 0 },
    { GetScriptBallisticVelocity, 3, 1 },
    { GetScriptAngleAndAxis, 2, 0 },
    { TransposeScriptMatrix, 1, 0 },
    { InvertScriptMatrix, 1, 0 },
    { TransformScriptMatrixByObject, 2, 0 },
    { InterpolateScriptRotation, 3, 0 },
    { GetScriptMatrixTranslation, 1, 0 },
    { GetScriptMatrixRotation, 1, 0 },
    { GetScriptMatrixEuler, 1, 0 },
    { GetScriptMatrixAxisAngle, 1, 0 },
    { MakeScriptDirectionMatrix, 2, 1 },
    { MakeScriptUprightObjectMatrix, 1, 0 },
    { EvalScriptQuadratic, 2, 0 },
    { EvalScriptClampedQuadratic, 3, 0 },
    { MakeScriptVector4FromFour, 4, 0 },
    { ClampScriptToRange, 2, 0 },
    { TestScriptInsideRange, 2, 0 },
    { ConvertScriptFloatToInt, 1, 0 },
    { RoundScriptFloatUp, 1, 0 },
    { RoundScriptFloat, 1, 0 },
    { TruncateScriptFloat, 1, 0 },
    { GetScriptAbsolute, 1, 0 },
    { GetScriptMaximum, 1, 1 },
    { GetScriptMinimum, 1, 1 },
    { GetScriptRemainder, 2, 0 },
    { GetScriptClock, 0, 0 },
    { ScheduleScriptCall, 2, 1 },
    { SetScriptObjectEventTimer, 2, 0 },
    { AddScriptObjectProperty, 3, 0 },
    { SetScriptExtraObjectProperty, 3, 0 },
    { UpdateScriptObjectProperty, 3, 0 },
    { GetScriptObjectProperty, 2, 0 },
    { FindScriptObject, 2, 0 },
    { FindScriptObjectList, 2, 0 },
    { FindScriptObjectById, 2, 0 },
    { FindScriptObjectListById, 2, 0 },
    { GetScriptControlledObject, 0, 0 },
    { GetScriptWorld, 0, 0 },
    { GetScriptCamera, 0, 0 },
    { GatherScriptObjectsById, 2, 0 },
    { FindScriptObjectsInBox, 2, 0 },
    { FindScriptObjectsInSphere, 2, 0 },
    { CollectScriptObjectHits, 3, 0 },
    { FindScriptObjectHit, 3, 0 },
    { TransformScriptPointBetweenFrames, 3, 0 },
    { TransformScriptDirectionBetweenFrames, 3, 0 },
    { TransformScriptRotationBetweenFrames, 3, 0 },
    { GetScriptPointAheadOfCamera, 0, 0 },
    { StartScriptEffect, 2, 0 },
    { StopScriptEffect, 1, 0 },
    { StartScriptPadRecordPattern, 2, 0 },
    { SendScriptPointEventToWorldListener, 2, 0 },
    { SampleScriptAnimation, 7, 0 },
    { SetScriptVoiceParam, 2, 0 }
};
MarkStacks g_markStacks;

// matrix += operand and matrix -= operand, element by element over the 16 floats.
static inline void AddMatrixElements(f32* matrix, const f32* operand)
{
    matrix[0] = matrix[0] + operand[0];
    matrix[1] = matrix[1] + operand[1];
    matrix[2] = matrix[2] + operand[2];
    matrix[3] = matrix[3] + operand[3];
    matrix[4] = matrix[4] + operand[4];
    matrix[5] = matrix[5] + operand[5];
    matrix[6] = matrix[6] + operand[6];
    matrix[7] = matrix[7] + operand[7];
    matrix[8] = matrix[8] + operand[8];
    matrix[9] = matrix[9] + operand[9];
    matrix[10] = matrix[10] + operand[10];
    matrix[11] = matrix[11] + operand[11];
    matrix[12] = matrix[12] + operand[12];
    matrix[13] = matrix[13] + operand[13];
    matrix[14] = matrix[14] + operand[14];
    matrix[15] = matrix[15] + operand[15];
}
static inline void SubtractMatrixElements(f32* matrix, const f32* operand)
{
    matrix[0] = matrix[0] - operand[0];
    matrix[1] = matrix[1] - operand[1];
    matrix[2] = matrix[2] - operand[2];
    matrix[3] = matrix[3] - operand[3];
    matrix[4] = matrix[4] - operand[4];
    matrix[5] = matrix[5] - operand[5];
    matrix[6] = matrix[6] - operand[6];
    matrix[7] = matrix[7] - operand[7];
    matrix[8] = matrix[8] - operand[8];
    matrix[9] = matrix[9] - operand[9];
    matrix[10] = matrix[10] - operand[10];
    matrix[11] = matrix[11] - operand[11];
    matrix[12] = matrix[12] - operand[12];
    matrix[13] = matrix[13] - operand[13];
    matrix[14] = matrix[14] - operand[14];
    matrix[15] = matrix[15] - operand[15];
}

// The script's + built-in (table slot 0): the first argument plus every further argument (the rest
// list in args[1]). Numbers add as floats and the result stays an int only if every operand was
// one; a vector adds component by component on the VU0 and a matrix element by element. Any other
// first operand gives an empty result.
ScriptValue AddScriptValues(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 tag = args[0].tag;
    // The further operands: the chain of the rest list args[1], none when it is empty
    ScriptValueNode* operand;
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        operand = 0;
    } else {
        ScriptValue* rest = &args[1];
        operand = rest->node;
    }
    switch (tag) {
    case SCRIPT_TAG_INT:
    case SCRIPT_TAG_FLOAT: {
        s32 allInts;
        f32 sum;
        if (tag == SCRIPT_TAG_INT) {
            sum = (f32)args[0].i;
            allInts = 1;
        } else {
            sum = args[0].f;
            allInts = 0;
        }
        for (; operand != 0; operand = operand->next) {
            if (operand->value.tag == SCRIPT_TAG_INT) {
                sum = sum + (f32)operand->value.i;
            } else {
                allInts = 0;
                sum = sum + operand->value.f;
            }
        }
        if (allInts != 0) {
            SetScriptValueInt(&result, (s32)sum);
        } else {
            SetScriptValueFloat(&result, sum);
        }
        break;
    }
    case SCRIPT_TAG_VECTOR: {
        Vec4* sum = (Vec4*)AcquireVectorAPayload();
        *sum = *(Vec4*)args[0].v;
        for (; operand != 0; operand = operand->next) {
            Vu0::Q(*sum) = Vu0::Add(Vu0::Q(*sum), Vu0::Q(*(Vec4*)operand->value.v));
        }
        SetScriptValueVectorA(&result, (f32*)sum);
        break;
    }
    case SCRIPT_TAG_MATRIX: {
        Mat4A* sum = (Mat4A*)AcquireMatrixPayload();
        *sum = *(Mat4A*)args[0].v;
        for (; operand != 0; operand = operand->next) {
            AddMatrixElements((f32*)sum, operand->value.v);
        }
        SetScriptValueMatrix(&result, (f32*)sum);
        break;
    }
    }
    return result;
}

// The script's - built-in (slot 1), AddScriptValues with subtraction: the first argument minus each
// further argument in turn, for numbers (int result only if all are ints), vectors and matrices.
ScriptValue SubtractScriptValues(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 tag = args[0].tag;
    // The further operands: the chain of the rest list args[1], none when it is empty
    ScriptValueNode* operand;
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        operand = 0;
    } else {
        ScriptValue* rest = &args[1];
        operand = rest->node;
    }
    switch (tag) {
    case SCRIPT_TAG_INT:
    case SCRIPT_TAG_FLOAT: {
        s32 allInts;
        f32 difference;
        if (tag == SCRIPT_TAG_INT) {
            difference = (f32)args[0].i;
            allInts = 1;
        } else {
            difference = args[0].f;
            allInts = 0;
        }
        for (; operand != 0; operand = operand->next) {
            if (operand->value.tag == SCRIPT_TAG_INT) {
                difference = difference - (f32)operand->value.i;
            } else {
                allInts = 0;
                difference = difference - operand->value.f;
            }
        }
        if (allInts != 0) {
            SetScriptValueInt(&result, (s32)difference);
        } else {
            SetScriptValueFloat(&result, difference);
        }
        break;
    }
    case SCRIPT_TAG_VECTOR: {
        Vec4* difference = (Vec4*)AcquireVectorAPayload();
        *difference = *(Vec4*)args[0].v;
        for (; operand != 0; operand = operand->next) {
            Vu0::Q(*difference) = Vu0::Sub(Vu0::Q(*difference), Vu0::Q(*(Vec4*)operand->value.v));
        }
        SetScriptValueVectorA(&result, (f32*)difference);
        break;
    }
    case SCRIPT_TAG_MATRIX: {
        Mat4A* difference = (Mat4A*)AcquireMatrixPayload();
        *difference = *(Mat4A*)args[0].v;
        for (; operand != 0; operand = operand->next) {
            SubtractMatrixElements((f32*)difference, operand->value.v);
        }
        SetScriptValueMatrix(&result, (f32*)difference);
        break;
    }
    }
    return result;
}

// The payloads of the vector and matrix tags (GetScriptVectorElement reads them too): a 16-byte vector
// (tags 0x16, 0x18) and the four rows of the 0x40-byte block (tag 0x17), 16-aligned. A matrix is
// copy-constructed with CopyBytes and assigned member by member.
struct __attribute__((aligned(16))) ScriptVectorRow {
    f32 v[4];               // 0x00
};

extern "C" void CopyBytes(void* dst, void* src, s32 n);
struct ScriptMatrixPayload {
    ScriptVectorRow row[4];      // 0x00
    ScriptMatrixPayload() {}
    ScriptMatrixPayload(const ScriptMatrixPayload& o) { CopyBytes(this, (void*)&o, sizeof(*this)); }
};

// A matrix scaled by a weight in a GPR (Vu0::ScalarInGpr), returned by value: ScaleMatrix into
// the inline's own matrix, which the return copies into the caller's.
static inline ScriptMatrixPayload ScaledMatrix(const ScriptMatrixPayload* matrix, u128 scale)
{
    ScriptMatrixPayload result;
    ScaleMatrix((Mat4A*)&result, (const Mat4A*)matrix, scale);
    return result;
}

// vector4 = source scaled by `scale` (tag 0x18's scaling goes through these quadword helpers).
static inline void ScaleVector4(ScriptVectorRow* vector4, f32 scale, void* source)
{
    u128 scaleQuad;
    StoreFloatAsQuadword(&scaleQuad, scale);
    u128 scale4 = scaleQuad;
    u128 sourceQuad;
    CopyQuadword(&sourceQuad, source);
    StoreQuadword((u128*)vector4, ScaleQuadword(scale4, sourceQuad));
}

// The script's * built-in (slot 2): multiplies the first argument by each further one. Number times
// number is a number (an int only if all are ints); a scalar scales a vector (either vector kind), a
// matrix or a float pair, in either order; a matrix times a vector transforms it as a point (w = 1),
// and a matrix times a matrix multiplies them.
ScriptValue MultiplyScriptValues(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32 number = 0.0f;
    s32 tag;
    s32 isInt = 0;
    ScriptVectorRow* vector = 0;
    ScriptVectorRow* vector4 = 0;
    ScriptFloatPair* pair = 0;
    ScriptMatrixPayload* matrix = 0;
    // Copy the first operand into a fresh payload of its kind (a number becomes a float)
    switch (args[0].tag) {
    case SCRIPT_TAG_FLOAT:
        tag = SCRIPT_TAG_FLOAT;
        number = args[0].f;
        isInt = 0;
        break;
    case SCRIPT_TAG_INT:
        tag = SCRIPT_TAG_FLOAT;
        number = (f32)args[0].i;
        isInt = 1;
        break;
    case SCRIPT_TAG_VECTOR:
        vector = (ScriptVectorRow*)AcquireVectorAPayload();
        tag = SCRIPT_TAG_VECTOR;
        *vector = *(ScriptVectorRow*)args[0].v;
        break;
    case SCRIPT_TAG_MATRIX:
        matrix = (ScriptMatrixPayload*)AcquireMatrixPayload();
        tag = SCRIPT_TAG_MATRIX;
        *matrix = *(ScriptMatrixPayload*)args[0].v;
        break;
    case SCRIPT_TAG_VECTOR4:
        vector4 = (ScriptVectorRow*)AcquireVectorBPayload();
        tag = SCRIPT_TAG_VECTOR4;
        *vector4 = *(ScriptVectorRow*)args[0].v;
        break;
    case SCRIPT_TAG_FLOAT_PAIR:
        pair = (ScriptFloatPair*)AcquirePairPayload();
        tag = SCRIPT_TAG_FLOAT_PAIR;
        *pair = *(ScriptFloatPair*)args[0].v;
        break;
    }
    // Fold in each further operand; the kind of the running product can change
    ScriptValueNode* operand = 0;
    if (args[1].tag != SCRIPT_TAG_EMPTY_LIST) {
        operand = args[1].node;
    }
    for (; operand != 0; operand = operand->next) {
        switch (tag) {
        // A number so far: times a number, or scaling the vector, matrix or pair
        case SCRIPT_TAG_FLOAT:
            switch (operand->value.tag) {
            case SCRIPT_TAG_FLOAT:
                isInt = 0;
                number *= operand->value.f;
                break;
            case SCRIPT_TAG_INT:
                number *= (f32)operand->value.i;
                break;
            case SCRIPT_TAG_VECTOR: {
                vector = (ScriptVectorRow*)AcquireVectorAPayload();
                tag = SCRIPT_TAG_VECTOR;
                u128 scale = Vu0::Scalar(number);
                Vu0::Q(*vector) = Vu0::MulX(Vu0::Q(*(ScriptVectorRow*)operand->value.v), scale);
                break;
            }
            case SCRIPT_TAG_MATRIX: {
                matrix = (ScriptMatrixPayload*)AcquireMatrixPayload();
                tag = SCRIPT_TAG_MATRIX;
                *matrix = ScaledMatrix((ScriptMatrixPayload*)operand->value.v, Vu0::ScalarInGpr(number));
                break;
            }
            case SCRIPT_TAG_VECTOR4: {
                vector4 = (ScriptVectorRow*)AcquireVectorBPayload();
                tag = SCRIPT_TAG_VECTOR4;
                ScaleVector4(vector4, number, operand->value.v);
                break;
            }
            case SCRIPT_TAG_FLOAT_PAIR: {
                pair = (ScriptFloatPair*)AcquirePairPayload();
                tag = SCRIPT_TAG_FLOAT_PAIR;
                f32* source = operand->value.v;
                pair->v[0] = source[0] * number;
                pair->v[1] = source[1] * number;
                break;
            }
            }
            break;
        // A vector, scaled by a number
        case SCRIPT_TAG_VECTOR:
            switch (operand->value.tag) {
            case SCRIPT_TAG_INT:
                Vu0::Q(*vector) = Vu0::MulX(Vu0::Q(*vector), Vu0::Scalar((f32)operand->value.i));
                break;
            case SCRIPT_TAG_FLOAT:
                Vu0::Q(*vector) = Vu0::MulX(Vu0::Q(*vector), Vu0::ScalarAt(operand->value.f));
                break;
            }
            break;
        // A matrix: scaled by a number, transforming a vector, or times a matrix
        case SCRIPT_TAG_MATRIX:
            switch (operand->value.tag) {
            case SCRIPT_TAG_INT: {
                *matrix = ScaledMatrix(matrix, Vu0::ScalarInGpr((f32)operand->value.i));
                break;
            }
            case SCRIPT_TAG_FLOAT: {
                *matrix = ScaledMatrix(matrix, Vu0::ScalarInGprAt(operand->value.f));
                break;
            }
            case SCRIPT_TAG_VECTOR:
                vector = (ScriptVectorRow*)AcquireVectorAPayload();
                tag = SCRIPT_TAG_VECTOR;
                TransformByMatrixWithW((const Quad16*)matrix, (const Vec4*)operand->value.v, 1.0f, (Vec4*)vector);
                break;
            case SCRIPT_TAG_MATRIX: {
                ScriptMatrixPayload product;
                *(Mat4A*)&product = MultiplyMatrices(*(Mat4A*)matrix, *(Mat4A*)operand->value.v);
                *matrix = product;
                break;
            }
            }
            break;
        // A vector of the second kind, scaled by a number
        case SCRIPT_TAG_VECTOR4:
            switch (operand->value.tag) {
            case SCRIPT_TAG_INT:
                ScaleVector4(vector4, (f32)operand->value.i, vector4);
                break;
            case SCRIPT_TAG_FLOAT:
                ScaleVector4(vector4, operand->value.f, vector4);
                break;
            }
            break;
        // A float pair, scaled by a number
        case SCRIPT_TAG_FLOAT_PAIR:
            switch (operand->value.tag) {
            case SCRIPT_TAG_INT: {
                f32 scale = (f32)operand->value.i;
                pair->v[0] *= scale;
                pair->v[1] *= scale;
                break;
            }
            case SCRIPT_TAG_FLOAT: {
                f32 scale = operand->value.f;
                pair->v[0] *= scale;
                pair->v[1] *= scale;
                break;
            }
            }
            break;
        }
    }
    // The result, of the kind the product ended as (a matrix turned vector frees its payload)
    switch (tag) {
    case SCRIPT_TAG_FLOAT:
        if (isInt) {
            SetScriptValueInt(&result, (s32)number);
        } else {
            SetScriptValueFloat(&result, number);
        }
        break;
    case SCRIPT_TAG_VECTOR:
        SetScriptValueVectorA(&result, (f32*)vector);
        if (matrix != 0) {
            FreeMatrixPayload(matrix);
        }
        break;
    case SCRIPT_TAG_MATRIX:
        SetScriptValueMatrix(&result, (f32*)matrix);
        break;
    case SCRIPT_TAG_VECTOR4:
        SetScriptValueVectorB(&result, (f32*)vector4);
        break;
    case SCRIPT_TAG_FLOAT_PAIR:
        SetScriptValuePair(&result, (f32*)pair);
        break;
    }
    return result;
}

// The script's / built-in (slot 3): divides the first argument by each further number in turn. A
// number is divided as a float (int result only if all are ints); a vector (either kind), matrix or
// float pair is scaled by the reciprocal, so the divisor must be a number.
ScriptValue DivideScriptValues(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32 number = 0.0f;
    s32 tag = args[0].tag;
    ScriptVectorRow* vector = 0;
    ScriptVectorRow* vector4 = 0;
    s32 isInt = 0;
    ScriptFloatPair* pair = 0;
    ScriptMatrixPayload* matrix = 0;
    // Copy the first operand into a fresh payload of its kind (a number becomes a float)
    switch (tag) {
    case SCRIPT_TAG_FLOAT:
        number = args[0].f;
        isInt = 0;
        break;
    case SCRIPT_TAG_INT:
        tag = SCRIPT_TAG_FLOAT;
        number = (f32)args[0].i;
        isInt = 1;
        break;
    case SCRIPT_TAG_VECTOR:
        vector = (ScriptVectorRow*)AcquireVectorAPayload();
        *vector = *(ScriptVectorRow*)args[0].v;
        break;
    case SCRIPT_TAG_MATRIX:
        matrix = (ScriptMatrixPayload*)AcquireMatrixPayload();
        *matrix = *(ScriptMatrixPayload*)args[0].v;
        break;
    case SCRIPT_TAG_VECTOR4:
        vector4 = (ScriptVectorRow*)AcquireVectorBPayload();
        *vector4 = *(ScriptVectorRow*)args[0].v;
        break;
    case SCRIPT_TAG_FLOAT_PAIR:
        pair = (ScriptFloatPair*)AcquirePairPayload();
        *pair = *(ScriptFloatPair*)args[0].v;
        break;
    }
    // Divide by each further number: a number directly, anything else by the reciprocal
    ScriptValueNode* operand = 0;
    if (args[1].tag != SCRIPT_TAG_EMPTY_LIST) {
        operand = args[1].node;
    }
    for (; operand != 0; operand = operand->next) {
        switch (tag) {
        case SCRIPT_TAG_FLOAT:
            switch (operand->value.tag) {
            case SCRIPT_TAG_FLOAT:
                isInt = 0;
                number /= operand->value.f;
                break;
            case SCRIPT_TAG_INT:
                number /= (f32)operand->value.i;
                break;
            }
            break;
        case SCRIPT_TAG_VECTOR:
            switch (operand->value.tag) {
            case SCRIPT_TAG_INT:
                Vu0::Q(*vector) = Vu0::MulX(Vu0::Q(*vector), Vu0::Scalar(1.0f / (f32)operand->value.i));
                break;
            case SCRIPT_TAG_FLOAT:
                Vu0::Q(*vector) = Vu0::MulX(Vu0::Q(*vector), Vu0::Scalar(1.0f / operand->value.f));
                break;
            }
            break;
        case SCRIPT_TAG_MATRIX:
            switch (operand->value.tag) {
            case SCRIPT_TAG_INT: {
                *matrix = ScaledMatrix(matrix, Vu0::ScalarInGpr(1.0f / (f32)operand->value.i));
                break;
            }
            case SCRIPT_TAG_FLOAT: {
                *matrix = ScaledMatrix(matrix, Vu0::ScalarInGpr(1.0f / operand->value.f));
                break;
            }
            }
            break;
        case SCRIPT_TAG_VECTOR4:
            switch (operand->value.tag) {
            case SCRIPT_TAG_INT:
                ScaleVector4(vector4, 1.0f / (f32)operand->value.i, vector4);
                break;
            case SCRIPT_TAG_FLOAT:
                ScaleVector4(vector4, 1.0f / operand->value.f, vector4);
                break;
            }
            break;
        case SCRIPT_TAG_FLOAT_PAIR:
            switch (operand->value.tag) {
            case SCRIPT_TAG_INT: {
                f32 reciprocal = 1.0f / (f32)operand->value.i;
                pair->v[0] *= reciprocal;
                pair->v[1] *= reciprocal;
                break;
            }
            case SCRIPT_TAG_FLOAT: {
                f32 reciprocal = 1.0f / operand->value.f;
                pair->v[0] *= reciprocal;
                pair->v[1] *= reciprocal;
                break;
            }
            }
            break;
        }
    }
    // The result, of the first operand's kind
    switch (tag) {
    case SCRIPT_TAG_FLOAT:
        if (isInt) {
            SetScriptValueInt(&result, (s32)number);
        } else {
            SetScriptValueFloat(&result, number);
        }
        break;
    case SCRIPT_TAG_VECTOR:
        SetScriptValueVectorA(&result, (f32*)vector);
        break;
    case SCRIPT_TAG_MATRIX:
        SetScriptValueMatrix(&result, (f32*)matrix);
        break;
    case SCRIPT_TAG_VECTOR4:
        SetScriptValueVectorB(&result, (f32*)vector4);
        break;
    case SCRIPT_TAG_FLOAT_PAIR:
        SetScriptValuePair(&result, (f32*)pair);
        break;
    }
    return result;
}

// The ending of the built-ins that give back the empty value.
static inline ScriptValue ReturnScriptNothing()
{
    ScriptValue result;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Built-in (slot 4) that does nothing with its one argument and gives back the empty value; the
// two functions after it are the same for other argument counts.
ScriptValue IgnoreScriptArgument(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return ReturnScriptNothing();
}

// The same for any number of arguments (slot 5).
ScriptValue IgnoreScriptArguments(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return ReturnScriptNothing();
}

// The same again for one argument (slot 6).
ScriptValue DiscardScriptArgument(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return ReturnScriptNothing();
}

// Script built-in: whether the 32-bit words of two values are equal, whatever their tags.
ScriptValue TestScriptWordsEqual(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].i == args[1].i);
    return result;
}

// The modes of CompareScriptNumbers.
enum ScriptNumberComparison {
    SCRIPT_COMPARE_LESS = 0,
    SCRIPT_COMPARE_LESS_OR_EQUAL = 1,
    SCRIPT_COMPARE_GREATER = 2,
    SCRIPT_COMPARE_GREATER_OR_EQUAL = 3
};

// The shared body of the four ordering built-ins: converts the first two arguments to floats (an
// int is converted) and gives back the bool of the comparison `mode` (ScriptNumberComparison).
ScriptValue CompareScriptNumbers(ScriptValue* args, s32 mode)
{
    f32 operands[2];
    ScriptValue result;
    f32* out = operands;
    for (s32 left = 1; left >= 0; left--, args++) {
        if (args->tag == SCRIPT_TAG_FLOAT) {
            *out = args->f;
        } else {
            *out = (f32)args->i;
        }
        out++;
    }
    switch (mode) {
    case SCRIPT_COMPARE_LESS:
        SetScriptValueBool(&result, operands[0] < operands[1]);
        break;
    case SCRIPT_COMPARE_LESS_OR_EQUAL:
        SetScriptValueBool(&result, operands[0] <= operands[1]);
        break;
    case SCRIPT_COMPARE_GREATER:
        SetScriptValueBool(&result, operands[0] > operands[1]);
        break;
    case SCRIPT_COMPARE_GREATER_OR_EQUAL:
        SetScriptValueBool(&result, operands[0] >= operands[1]);
        break;
    }
    return result;
}

// Script built-in <: the first number is less than the second.
ScriptValue TestScriptLess(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CompareScriptNumbers(args, SCRIPT_COMPARE_LESS);
}

// Script built-in <=: the first number is at most the second.
ScriptValue TestScriptLessOrEqual(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CompareScriptNumbers(args, SCRIPT_COMPARE_LESS_OR_EQUAL);
}

// Script built-in >: the first number is greater than the second.
ScriptValue TestScriptGreater(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CompareScriptNumbers(args, SCRIPT_COMPARE_GREATER);
}

// Script built-in >=: the first number is at least the second.
ScriptValue TestScriptGreaterOrEqual(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CompareScriptNumbers(args, SCRIPT_COMPARE_GREATER_OR_EQUAL);
}

// Script built-in: whether two values are identical (the same object, not just equal): the tags
// must match, and then the word (for ints and the pointer-like kinds) or just the tag (for operator
// nodes and empty values) decides. Vectors, matrices and the other payload kinds are left undecided.
ScriptValue TestScriptValuesIdentical(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 identical;
    ScriptValue* first = args;
    ScriptValue* second = first + 1;
    if (first->tag != second->tag) {
        identical = 0;
    } else {
        switch (first->tag) {
        case SCRIPT_TAG_INT:
        case SCRIPT_TAG_BOOL ... SCRIPT_TAG_HOST_FUNCTION:
            identical = (first->i == second->i);
            break;
        case 0 ... SCRIPT_TAG_INT - 1: // operator nodes and the empty list
        case SCRIPT_TAG_NOTHING:
            identical = 1;
            break;
        }
    }
    SetScriptValueBool(&result, identical);
    return result;
}

// Structural equality of two script values, the body of the = built-in: values of different tags
// are never equal; ints, pointers and refs compare by their word; lists and function records
// compare element by element, recursively; a host function by its object and function pointers.
// Gives back a bool value.
ScriptValue CompareScriptValues(ScriptValue* a, ScriptValue* b)
{
    ScriptValue result;
    s32 equal;

    if (a->tag != b->tag) {
        equal = 0;
    } else {
        switch (a->tag) {
        // Lists: the heads, then the rest
        case SCRIPT_TAG_LIST: {
            ScriptValueNode* cellA = a->node;
            ScriptValueNode* cellB = b->node;
            if (cellA == cellB) {
                equal = 1;
            } else if ((cellA->next == 0) != (cellB->next == 0)) {
                equal = 0;
            } else {
                ScriptValue partEqual;
                partEqual = CompareScriptValues(&cellA->value, &cellB->value);
                if (partEqual.i == 0) {
                    equal = 0;
                } else if (cellA->next == 0) {
                    equal = 1;
                } else {
                    ScriptValue rest;
                    ScriptValue otherRest;
                    SetScriptValueChain(&rest, cellA->next);
                    SetScriptValueChain(&otherRest, cellB->next);
                    partEqual = CompareScriptValues(&rest, &otherRest);
                    equal = partEqual.i;
                }
            }
            break;
        }
        // Functions: the same parameters and scope, then the same body
        case SCRIPT_TAG_FUNCTION: {
            ScriptValueRecord* functionA = a->rec;
            ScriptValueRecord* functionB = b->rec;
            if (functionA == functionB) {
                equal = 1;
            } else if (functionA->paramCount != functionB->paramCount || functionA->takesRest != functionB->takesRest
                       || functionA->scope != functionB->scope) {
                equal = 0;
            } else {
                ScriptValue body;
                ScriptValue otherBody;
                ScriptValue bodiesEqual;
                SetScriptValueChain(&body, (ScriptValueNode*)functionA->body);
                SetScriptValueChain(&otherBody, (ScriptValueNode*)functionB->body);
                bodiesEqual = CompareScriptValues(&body, &otherBody);
                equal = bodiesEqual.i;
            }
            break;
        }
        // Ints, bools, pointers, built-ins and references: the word
        case SCRIPT_TAG_INT: case SCRIPT_TAG_BOOL: case SCRIPT_TAG_POINTER: case SCRIPT_TAG_BUILTIN: case SCRIPT_TAG_REF:
            equal = a->i == b->i;
            break;
        // Host functions: the same object and function
        case SCRIPT_TAG_HOST_FUNCTION: {
            ScriptHostCall* callA = (ScriptHostCall*)a->p;
            ScriptHostCall* callB = (ScriptHostCall*)b->p;
            if (callA == callB) {
                equal = 1;
            } else {
                equal = callA->self == callB->self && callA->fn == callB->fn;
            }
            break;
        }
        // Floats and the vector kinds are left undecided
        case SCRIPT_TAG_FLOAT ... SCRIPT_TAG_FLOAT_TRIPLE:
            break;
        case 0 ... SCRIPT_TAG_INT - 1: // operator nodes and the empty list
        case SCRIPT_TAG_NOTHING:
            equal = 1;
            break;
        }
    }
    SetScriptValueBool(&result, equal);
    return result;
}

// Script built-in =: whether two values are equal in structure (CompareScriptValues).
ScriptValue TestScriptEqual(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CompareScriptValues(args, args + 1);
}

// The type tests: script built-ins giving whether their argument has a given tag.
ScriptValue IsScriptBool(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_BOOL);
    return result;
}

// An int or a float.
ScriptValue IsScriptNumber(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag >= SCRIPT_TAG_INT && args[0].tag <= SCRIPT_TAG_FLOAT);
    return result;
}

ScriptValue IsScriptFloat(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_FLOAT);
    return result;
}

ScriptValue IsScriptInt(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_INT);
    return result;
}

ScriptValue IsScriptPointer(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_POINTER);
    return result;
}

ScriptValue IsScriptVector(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_VECTOR);
    return result;
}

ScriptValue IsScriptMatrix(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_MATRIX);
    return result;
}

ScriptValue IsScriptVector4(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_VECTOR4);
    return result;
}

ScriptValue IsScriptFloatPair(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_FLOAT_PAIR);
    return result;
}

ScriptValue IsScriptFloatTriple(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_FLOAT_TRIPLE);
    return result;
}

// A list: a chain of cells, or the empty list.
ScriptValue IsScriptList(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 tag = args[0].tag;
    SetScriptValueBool(&result, tag == SCRIPT_TAG_LIST || tag == SCRIPT_TAG_EMPTY_LIST);
    return result;
}

ScriptValue IsScriptEmptyList(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_EMPTY_LIST);
    return result;
}

ScriptValue IsScriptRef(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_REF);
    return result;
}

// A reference that is null.
ScriptValue IsScriptNullRef(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 isNull = 0;
    if (args[0].tag == SCRIPT_TAG_REF) {
        isNull = args[0].p == 0;
    }
    SetScriptValueBool(&result, isNull);
    return result;
}

ScriptValue IsScriptHostFunction(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_HOST_FUNCTION);
    return result;
}

// A function the script defined or a built-in.
ScriptValue IsScriptFunction(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 tag = args[0].tag;
    SetScriptValueBool(&result, tag == SCRIPT_TAG_FUNCTION || tag == SCRIPT_TAG_BUILTIN);
    return result;
}

// Script built-in: whether two numbers (ints or floats) are within the third one of each other.
ScriptValue TestScriptNearlyEqual(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32 numbers[3]; // a, b, tolerance
    for (s32 i = 0; i < 3; i++) {
        if (args[i].tag == SCRIPT_TAG_INT) {
            numbers[i] = (f32)args[i].i;
        } else {
            numbers[i] = args[i].f;
        }
    }
    SetScriptValueBool(&result, AreFloatsNearlyEqual(numbers[0], numbers[1], numbers[2]));
    return result;
}

// Script built-in: whether the value is the bool false.
ScriptValue IsScriptFalse(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 isFalse = 0;
    if (args[0].tag == SCRIPT_TAG_BOOL) {
        isFalse = args[0].i == 0;
    }
    SetScriptValueBool(&result, isFalse);
    return result;
}

// Script built-in (cons): a new list cell holding args[0] in front of the list args[1] (the empty
// list gives a one-item list).
ScriptValue PrependScriptListItem(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode* cell = NewScriptValueNode();
    cell->value = args[0];
    ScriptValue* list = &args[1];
    s32 listTag = list->tag;
    if (listTag == SCRIPT_TAG_EMPTY_LIST) {
        cell->next = 0;
    } else if (listTag == SCRIPT_TAG_LIST) {
        cell->next = list->node;
    }
    SetScriptValueChain(&result, cell);
    return result;
}

// Script built-in: the first item of a list.
ScriptValue GetScriptListHead(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    result = args[0].node->value;
    return result;
}

// Script built-in: the list without its first cell (the empty list when there is none).
ScriptValue GetScriptListTail(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode* tail = args[0].node->next;
    if (tail != 0) {
        SetScriptValueChain(&result, tail);
    } else {
        SetScriptValueTag(&result, SCRIPT_TAG_EMPTY_LIST);
    }
    return result;
}

// Which part of a list cell SetScriptListCell replaces.
enum ScriptListCellPart {
    SCRIPT_LIST_CELL_HEAD = 0x23,
    SCRIPT_LIST_CELL_TAIL = 0x24
};

// The body of SetScriptListHead and SetScriptListTail: replaces the item of the list cell args[0]
// with args[1] (SCRIPT_LIST_CELL_HEAD), or the cell's tail with the list args[1], ending the list
// when args[1] is not a chain (SCRIPT_LIST_CELL_TAIL). Gives back the empty value.
ScriptValue SetScriptListCell(s32 count, ScriptValue* args, ScriptScope* scope, s32 part)
{
    ScriptValue result;
    ScriptValueNode* cell = args[0].node;
    if (part == SCRIPT_LIST_CELL_HEAD) {
        cell->value = args[1];
    } else {
        if (args[1].tag == SCRIPT_TAG_LIST) {
            cell->next = args[1].node;
        } else {
            cell->next = 0;
        }
    }
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script built-in: replaces a list cell's item (SetScriptListCell's head mode).
ScriptValue SetScriptListHead(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return SetScriptListCell(count, args, scope, SCRIPT_LIST_CELL_HEAD);
}

// Script built-in: replaces a list cell's tail (SetScriptListCell's tail mode).
ScriptValue SetScriptListTail(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return SetScriptListCell(count, args, scope, SCRIPT_LIST_CELL_TAIL);
}

// Script built-in: the number of cells in a list (0 for an empty list or anything else).
ScriptValue GetScriptListLength(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 length = 0;
    if (args->tag == SCRIPT_TAG_LIST && args->node) {
        ScriptValueNode* node = args->node;
        do {
            node = node->next;
            length++;
        } while (node);
    }
    SetScriptValueInt(&result, length);
    return result;
}

// Script built-in: the item at index args[1] of the list args[0], or the empty value when the
// list is shorter or the argument is not a list.
ScriptValue GetScriptListItem(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueTag(&result, SCRIPT_TAG_EMPTY_LIST);
    if (args->tag == SCRIPT_TAG_LIST) {
        ScriptValueNode* node = args->node;
        ScriptValue* wanted = &args[1];
        s32 index = 0;
        while (node != 0) {
            if (index == wanted->i) {
                result = node->value;
                break;
            }
            node = node->next;
            index++;
        }
    }
    return result;
}

// The script's list-membership built-in: gives true if the list in args[1] has an element equal
// (TestScriptEqual, so the structural comparison) to args[0], false otherwise or when args[1] is
// not a list.
ScriptValue TestScriptListContains(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue found;
    ScriptValue equal;
    ScriptValue pair[2]; // TestScriptEqual's two arguments: the wanted value and the element

    SetScriptValueBool(&found, 0);
    if (args[1].tag == SCRIPT_TAG_LIST) {
        pair[0] = args[0];
        ScriptValueNode* cell = args[1].node;
        while (cell != 0) {
            pair[1] = cell->value;
            equal = TestScriptEqual(2, pair, scope);
            if (equal.tag == SCRIPT_TAG_BOOL) {
                if (equal.i != 0) {
                    SetScriptValueBool(&found, 1);
                    break;
                }
            }
            cell = cell->next;
        }
    }
    return found;
}

// Script built-in: gives back its argument unchanged.
ScriptValue ReturnScriptArgument(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return *args;
}

// The script's append built-in: concatenates the lists in the rest argument into one list. Every
// list but the last is copied, the last is shared, not copied. Non-list arguments are skipped, and
// no list at all gives the empty list.
ScriptValue AppendScriptLists(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    if (args->tag == SCRIPT_TAG_EMPTY_LIST) {
        return *args;
    }
    // Chain the lists one after another: copies of all but the last, which is shared
    ScriptValueNode* argument = args->node;
    ScriptValueNode* head = 0;
    ScriptValueNode* last;
    while (argument != 0) {
        if (argument->value.tag == SCRIPT_TAG_LIST) {
            ScriptValueNode* cells;
            if (argument->next != 0) {
                cells = NewScriptValueNode();
                CopyScriptValueChain(argument->value.node, cells, 0);
            } else {
                cells = argument->value.node;
            }
            if (head == 0) {
                head = NewScriptValueNode();
                SetScriptValueChain(&head->value, cells);
            } else {
                last->next = cells;
            }
            last = cells;
            while (last->next != 0) {
                last = last->next;
            }
        }
        argument = argument->next;
    }
    if (head != 0) {
        SetScriptValueChain(&result, head->value.node);
    } else {
        result.tag = SCRIPT_TAG_EMPTY_LIST;
    }
    return result;
}

// The map, filter and for-each built-ins evaluate the expression ((quote function) (quote element))
// once per list element, built in five nodes on the stack: call[0] is the expression, call[1] and
// call[2] its two cells, call[3] and call[4] the quote forms in front of the two slots (written
// out in each function).

// The script's map built-in: calls the function args[0] on each element of the list args[1] and
// gives back the list of the results. It builds a small call expression (the function applied to
// one argument slot) and evaluates it with EvalScriptExpression once per element; an empty list
// comes back empty.
ScriptValue MapScriptList(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode call[5];
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        result = args[1];
    } else {
        // A call expression whose two slots hold the function and the current element
        ScriptValueNode* results = NewScriptValueNode();
        ScriptValueNode* slots[2];
        ScriptValueNode* last;
        results->value.tag = SCRIPT_TAG_LIST;
        for (u32 i = 0; i < 2; i++) {
            slots[i] = NewScriptValueNode();
        }
        SetScriptValueChain(&call[0].value, &call[1]);
        call[0].next = 0;
        SetScriptValueChain(&call[1].value, &call[3]);
        call[1].next = &call[2];
        SetScriptValueChain(&call[2].value, &call[4]);
        call[2].next = 0;
        call[3].value.tag = SCRIPT_FORM_QUOTE;
        call[3].next = slots[0];
        slots[0]->value = args[0];
        call[4].value.tag = SCRIPT_FORM_QUOTE;
        call[4].next = slots[1];
        // Evaluate it for each element, collecting the results in order
        ScriptValue* list = &args[1];
        for (ScriptValueNode* element = list->node; element != 0; element = element->next) {
            ScriptValueNode* cell = NewScriptValueNode();
            slots[1]->value = element->value;
            cell->value = EvalScriptExpression(&call[0], scope);
            if (results->value.node == 0) {
                SetScriptValueChain(&results->value, cell);
            } else {
                last->next = cell;
            }
            last = cell;
        }
        SetScriptValueChain(&result, results->value.node);
    }
    return result;
}

// The script's filter built-in: calls the function args[0] on each element of the list args[1] and
// keeps the elements for which it gave true (a bool value that is non-zero). The result is the new
// list, or the empty list when none passed.
ScriptValue FilterScriptList(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode call[5];
    ScriptValueNode* slots[2];
    ScriptValue answer;
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        result = args[1];
    } else {
        ScriptValueNode* kept = 0;
        ScriptValueNode* last;
        // A call expression whose two slots hold the function and the current element
        for (u32 i = 0; i < 2; i++) {
            slots[i] = NewScriptValueNode();
        }
        SetScriptValueChain(&call[0].value, &call[1]);
        call[0].next = 0;
        SetScriptValueChain(&call[1].value, &call[3]);
        call[1].next = &call[2];
        SetScriptValueChain(&call[2].value, &call[4]);
        call[2].next = 0;
        call[3].value.tag = SCRIPT_FORM_QUOTE;
        call[3].next = slots[0];
        slots[0]->value = args[0];
        call[4].value.tag = SCRIPT_FORM_QUOTE;
        call[4].next = slots[1];
        // Evaluate it for each element, keeping those it answers true for
        ScriptValue* list = &args[1];
        for (ScriptValueNode* element = list->node; element != 0; element = element->next) {
            slots[1]->value = element->value;
            answer = EvalScriptExpression(&call[0], scope);
            if (answer.tag == SCRIPT_TAG_BOOL && answer.i != 0) {
                ScriptValueNode* cell = NewScriptValueNode();
                cell->value = element->value;
                if (kept == 0) {
                    kept = NewScriptValueNode();
                    SetScriptValueChain(&kept->value, cell);
                } else {
                    last->next = cell;
                }
                last = cell;
            }
        }
        if (kept != 0) {
            SetScriptValueChain(&result, kept->value.node);
        } else {
            result.tag = SCRIPT_TAG_EMPTY_LIST;
        }
    }
    return result;
}

// The script's for-each built-in: calls the function args[0] on each element of the list args[1]
// for its side effects, then gives back nothing. Like MapScriptList it evaluates a small call
// expression once per element.
ScriptValue ForEachScriptListItem(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode call[5];
    if (args[1].tag == SCRIPT_TAG_LIST) {
        ScriptValueNode* slots[2];
        // A call expression whose two slots hold the function and the current element
        for (u32 i = 0; i < 2; i++) {
            slots[i] = NewScriptValueNode();
        }
        SetScriptValueChain(&call[0].value, &call[1]);
        call[0].next = 0;
        SetScriptValueChain(&call[1].value, &call[3]);
        call[1].next = &call[2];
        SetScriptValueChain(&call[2].value, &call[4]);
        call[2].next = 0;
        call[3].value.tag = SCRIPT_FORM_QUOTE;
        call[3].next = slots[0];
        slots[0]->value = args[0];
        call[4].value.tag = SCRIPT_FORM_QUOTE;
        call[4].next = slots[1];
        // Evaluate it for each element
        ScriptValue* list = &args[1];
        for (ScriptValueNode* element = list->node; element != 0; element = element->next) {
            slots[1]->value = element->value;
            result = EvalScriptExpression(&call[0], scope);
        }
    }
    result.tag = SCRIPT_TAG_NOTHING;
    return result;
}

// Script built-in: evaluates its argument value as an expression in the calling scope and gives
// back the result.
ScriptValue EvalScriptArgument(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode* expression = NewScriptValueNode();
    expression->value = args[0];
    result = EvalScriptExpression(expression, scope);
    return result;
}

// Script built-in: builds a vector value from the first three arguments, each converted to a
// float.
ScriptValue MakeScriptVector(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue* argument = args;
    f32* vector = AcquireVectorAPayload();
    f32* out = vector;
    for (s32 left = 2; left >= 0; left--) {
        result = ConvertScriptValueToFloat(argument++);
        *out++ = result.f;
    }
    SetScriptValueVectorA(&result, vector);
    return result;
}

// The script's matrix constructor: with 3 or 4 arguments they are row vectors copied in (the rest
// is the identity); with 9 or 16 numbers they fill a 3x3 or 4x4 block row by row, a 3x3 over the
// identity. The result is a new matrix value.
ScriptValue MakeScriptMatrix(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    MatrixRow* rows = (MatrixRow*)AcquireMatrixPayload();
    ScriptValueNode* argument = args->node;
    switch (count) {
    // Three or four row vectors over the identity
    case 3:
    case 4: {
        ResetMatrixHomogeneous((HomogeneousMatrix*)rows);
        for (s32 row = 0; row < count; row++) {
            rows[row] = *(MatrixRow*)argument->value.v;
            argument = argument->next;
        }
        break;
    }
    // Nine numbers fill the 3x3 block over the identity, sixteen the whole matrix
    case 9:
        ResetMatrixHomogeneous((HomogeneousMatrix*)rows);
    case 16: {
        s32 size = count == 9 ? 3 : 4;
        for (s32 row = 0; row < size; row++) {
            for (s32 column = 0; column < size; column++) {
                result = ConvertScriptValueToFloat(&argument->value);
                rows[row].f[column] = result.f;
                argument = argument->next;
            }
        }
        break;
    }
    }
    SetScriptValueMatrix(&result, (f32*)rows);
    return result;
}

// Script built-in: sets the cached voice parameter args[0] to args[1] (SetCachedVoiceParam).
ScriptValue SetScriptVoiceParam(s32 count, ScriptValue* args, ScriptScope* scope)
{
    SetCachedVoiceParam(args[0].i, args[1].i);
    ScriptValue result;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Script built-in: builds a four-float vector value from three float arguments.
ScriptValue MakeScriptVector4FromThree(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 left = 2;
    ScriptValue* argument = args;
    f32* vector = AcquireVectorBPayload();
    f32* out = vector;
    do {
        result = ConvertScriptValueToFloat(argument);
        argument++;
        left--;
        *out++ = result.f;
    } while (left >= 0);
    SetScriptValueVectorB(&result, vector);
    return result;
}

// Script built-in: builds a float pair value from its two arguments, each converted to a float.
ScriptValue MakeScriptFloatPair(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32* pair = AcquirePairPayload();
    result = ConvertScriptValueToFloat(args);
    pair[0] = result.f;
    result = ConvertScriptValueToFloat(args + 1);
    pair[1] = result.f;
    SetScriptValuePair(&result, pair);
    return result;
}

// The script's constructor for a float triple value: converts the three arguments to floats and
// stores them in a new pooled payload.
ScriptValue MakeScriptFloatTriple(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32* triple = AcquireTriplePayload();
    result = ConvertScriptValueToFloat(args);
    triple[0] = result.f;
    result = ConvertScriptValueToFloat(args + 1);
    triple[1] = result.f;
    result = ConvertScriptValueToFloat(args + 2);
    triple[2] = result.f;
    SetScriptValueTriple(&result, triple);
    return result;
}

// The script's element accessor: takes a component of a vector, a four-float vector, a float pair
// or a float triple by index, or, for a matrix, gives the row as a vector (two arguments) or one
// element of the row (three arguments).
ScriptValue GetScriptVectorElement(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode* indexNode = args[1].node;
    switch (args[0].tag) {
    case SCRIPT_TAG_VECTOR:
        SetScriptValueFloat(&result, ((ScriptVectorRow*)args[0].v)->v[indexNode->value.i]);
        break;
    case SCRIPT_TAG_MATRIX: {
        s32 row = indexNode->value.i;
        ScriptVectorRow* vector;
        if (count == 2) {
            vector = (ScriptVectorRow*)AcquireVectorAPayload();
            *vector = ((ScriptVectorRow*)args[0].v)[row];
            SetScriptValueVectorA(&result, (f32*)vector);
        } else {
            indexNode = indexNode->next;
            vector = &((ScriptMatrixPayload*)args[0].v)->row[row];
            SetScriptValueFloat(&result, vector->v[indexNode->value.i]);
        }
        break;
    }
    case SCRIPT_TAG_VECTOR4:
        SetScriptValueFloat(&result, ((ScriptVectorRow*)args[0].v)->v[indexNode->value.i]);
        break;
    case SCRIPT_TAG_FLOAT_PAIR:
        SetScriptValueFloat(&result, indexNode->value.i == 0 ? args[0].v[0] : args[0].v[1]);
        break;
    case SCRIPT_TAG_FLOAT_TRIPLE:
        switch (indexNode->value.i) {
        case 0:
            SetScriptValueFloat(&result, args[0].v[0]);
            break;
        case 1:
            SetScriptValueFloat(&result, args[0].v[1]);
            break;
        case 2:
            SetScriptValueFloat(&result, args[0].v[2]);
            break;
        }
        break;
    }
    return result;
}

// Script built-in: seeds the random number generator with an int or a float argument.
ScriptValue SetScriptRandomSeed(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    if (args->tag == SCRIPT_TAG_INT) {
        SeedRandom(args->i);
    } else {
        SeedRandom((s32)args->f);
    }
    result.tag = SCRIPT_TAG_NOTHING;
    return result;
}

// Script built-in: a random float between its two arguments (ints or floats).
ScriptValue GetScriptRandomFloat(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32 low;
    f32 high;
    if (args[0].tag == SCRIPT_TAG_INT) {
        low = (f32)args[0].i;
    } else {
        low = args[0].f;
    }
    if (args[1].tag == SCRIPT_TAG_INT) {
        high = (f32)args[1].i;
    } else {
        high = args[1].f;
    }
    SetScriptValueFloat(&result, RandomFloatInRange(low, high));
    return result;
}

// The entries of g_scriptMathFunctions, the float functions the one-number math built-ins call.
enum ScriptMathFunction {
    SCRIPT_MATH_SQUARE_ROOT,
    SCRIPT_MATH_SINE,
    SCRIPT_MATH_COSINE,
    SCRIPT_MATH_TANGENT,
    SCRIPT_MATH_ARCSINE,
    SCRIPT_MATH_ARCCOSINE,
    SCRIPT_MATH_ARCTANGENT,
    SCRIPT_MATH_WRAP_ANGLE
};

// Calls the entry `function` of the table of float functions (g_scriptMathFunctions) on a number
// (int or float) and gives back the float result; the math built-ins below use it.
ScriptValue CallScriptMathFunction(ScriptValue* arg, s32 function)
{
    ScriptValue result;
    f32 number;
    if (arg->tag == SCRIPT_TAG_FLOAT) {
        number = arg->f;
    } else {
        number = (f32)arg->i;
    }
    SetScriptValueFloat(&result, g_scriptMathFunctions[function](number));
    return result;
}

// Script built-in: the square root of a number.
ScriptValue GetScriptSquareRoot(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CallScriptMathFunction(args, SCRIPT_MATH_SQUARE_ROOT);
}

// Script built-in: the sine of a number.
ScriptValue GetScriptSine(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CallScriptMathFunction(args, SCRIPT_MATH_SINE);
}

// Script built-in: the cosine of a number.
ScriptValue GetScriptCosine(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CallScriptMathFunction(args, SCRIPT_MATH_COSINE);
}

// Script built-in: the tangent of a number.
ScriptValue GetScriptTangent(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CallScriptMathFunction(args, SCRIPT_MATH_TANGENT);
}

// Script built-in: the arcsine of a number.
ScriptValue GetScriptArcSine(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CallScriptMathFunction(args, SCRIPT_MATH_ARCSINE);
}

// Script built-in: the arccosine of a number.
ScriptValue GetScriptArcCosine(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CallScriptMathFunction(args, SCRIPT_MATH_ARCCOSINE);
}

// Script built-in: the arctangent of a number.
ScriptValue GetScriptArcTangent(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CallScriptMathFunction(args, SCRIPT_MATH_ARCTANGENT);
}

// Script built-in: wraps an angle into range.
ScriptValue WrapScriptAngle(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CallScriptMathFunction(args, SCRIPT_MATH_WRAP_ANGLE);
}

// Script built-in: the arctangent of the ratio of its two arguments (ints or floats), using both
// signs as atan2 does.
ScriptValue GetScriptAtan2(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32 xy[2];
    f32* out = xy;
    for (s32 left = 1; left >= 0; left--, args++) {
        if (args->tag == SCRIPT_TAG_FLOAT) {
            *out = args->f;
        } else {
            *out = (f32)args->i;
        }
        out++;
    }
    SetScriptValueFloat(&result, ArctangentOfRatio(xy[0], xy[1]));
    return result;
}

// Script built-in: the dot product of two vectors.
ScriptValue GetScriptDotProduct(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueFloat(&result, Vu0::ToFloat(Vu0::Dot(Vu0::Q(*(Vec4*)args[0].v), Vu0::Q(*(Vec4*)args[1].v))));
    return result;
}

// Script built-in: the cross product of two vectors.
ScriptValue GetScriptCrossProduct(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32* product = AcquireVectorAPayload();
    Vu0::Q(*product) = Vu0::Cross(Vu0::Q(*args[0].v), Vu0::Q(*args[1].v));
    SetScriptValueVectorA(&result, product);
    return result;
}

// Script built-in: the length of a vector.
ScriptValue GetScriptVectorLength(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueFloat(&result, Vu0::ToFloat(Vu0::Length(Vu0::Q(*args->v))));
    return result;
}

// The script's distance built-in: the length of args[0] minus the optional second vector in
// args[1], which defaults to the zero vector (g_zeroVector), so with one argument it is the vector's
// distance from the origin.
ScriptValue GetScriptDistance(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        SetScriptValueFloat(&result, Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(*(Vec4*)args[0].v), Vu0::Q(g_zeroVector)))));
    } else {
        SetScriptValueFloat(&result, Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(*(Vec4*)args[0].v), Vu0::Q(*(Vec4*)args[1].node->value.v)))));
    }
    return result;
}

// Like GetScriptDistance but gives the squared distance (a dot product of the difference with
// itself), which avoids the square root; the second vector is optional and defaults to the zero
// vector.
ScriptValue GetScriptDistanceSquared(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        u128 difference = Vu0::Sub(Vu0::Q(*(Vec4*)args[0].v), Vu0::Q(g_zeroVector));
        SetScriptValueFloat(&result, Vu0::ToFloat(Vu0::Dot(difference, difference)));
    } else {
        u128 difference = Vu0::Sub(Vu0::Q(*(Vec4*)args[0].v), Vu0::Q(*(Vec4*)args[1].node->value.v));
        SetScriptValueFloat(&result, Vu0::ToFloat(Vu0::Dot(difference, difference)));
    }
    return result;
}

// Shorter vectors than this have no usable direction for NormalizeScriptVector.
#define SCRIPT_NORMALIZE_MIN_LENGTH 0.0001f

// The script's normalize built-in: args[0] divided by its length. When the length is under
// SCRIPT_NORMALIZE_MIN_LENGTH it gives back the fallback instead: the optional second argument,
// or the zero vector (g_zeroVector) when there is none.
ScriptValue NormalizeScriptVector(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec4* out = (Vec4*)AcquireVectorAPayload();
    u128 vector = Vu0::Q(*(Vec4*)args[0].v);
    Vu0::Q(*out) = vector;
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        const Vec4* fallback = &g_zeroVector;
        u128 length = Vu0::Length(vector);
        if (Vu0::ToFloatMoved(length) < SCRIPT_NORMALIZE_MIN_LENGTH) {
            *out = *fallback;
        } else {
            Vu0::Q(*out) = Vu0::DivX(vector, length);
        }
    } else {
        Vec4* fallback = (Vec4*)args[1].node->value.v;
        u128 length = Vu0::Length(vector);
        if (Vu0::ToFloatMoved(length) < SCRIPT_NORMALIZE_MIN_LENGTH) {
            *out = *fallback;
        } else {
            Vu0::Q(*out) = Vu0::DivX(vector, length);
        }
    }
    SetScriptValueVectorA(&result, (f32*)out);
    return result;
}

// Script built-in: the projection of args[0] onto args[1] (the dot product times args[1]).
ScriptValue ProjectScriptVector(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32* projection = AcquireVectorAPayload();
    u128 vector = Vu0::Q(*(Vec4*)args[0].v);
    u128 onto = Vu0::Q(*(Vec4*)args[1].v);
    Vu0::Q(*(Vec4*)projection) = Vu0::MulX(onto, Vu0::Dot(vector, onto));
    SetScriptValueVectorA(&result, projection);
    return result;
}

// Script built-in: args[0] minus its projection onto args[1], that is the part of the first
// vector perpendicular to the second.
ScriptValue RemoveScriptVectorComponent(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32* rest = AcquireVectorAPayload();
    u128 vector = Vu0::Q(*(Vec4*)args[0].v);
    u128 axis = Vu0::Q(*(Vec4*)args[1].v);
    Vu0::Q(*(Vec4*)rest) = Vu0::Sub(vector, Vu0::MulX(axis, Vu0::Dot(vector, axis)));
    SetScriptValueVectorA(&result, rest);
    return result;
}

// The script's launch-velocity built-in: gives the velocity vector that carries a projectile from
// the point args[0] to the point args[1] at the launch angle args[2], through
// ComputeBallisticLaunchVelocity. The optional fourth argument is a pointer passed through as that
// function's object (null when absent).
ScriptValue GetScriptBallisticVelocity(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32* velocity = AcquireVectorAPayload();
    void* object;
    if (args[3].tag == SCRIPT_TAG_EMPTY_LIST) {
        object = 0;
    } else {
        object = args[3].node->value.p;
    }
    void* start = args[0].p;
    void* target = args[1].p;
    ComputeBallisticLaunchVelocity(ConvertScriptValueToFloat(&args[2]).f, (Vec4*)start, (Vec4*)target, (Vec4*)velocity, (Collider*)object);
    SetScriptValueVectorA(&result, velocity);
    return result;
}

// Script built-in: the angle between two vectors and the axis they turn about, as a two-node
// list (angle first, axis second).
ScriptValue GetScriptAngleAndAxis(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode* angleCell = NewScriptValueNode();
    ScriptValueNode* axisCell = NewScriptValueNode();
    angleCell->next = axisCell;
    f32* axis = AcquireVectorAPayload();
    SetScriptValueVectorA(&axisCell->value, axis);
    f32 angle = ComputeAngleBetweenVectors((Vec4*)args[0].p, (Vec4*)args[1].p, (Vec4*)axis);
    SetScriptValueFloat(&angleCell->value, angle);
    SetScriptValueChain(&result, angleCell);
    return result;
}

// Script built-in: the transpose of a matrix.
ScriptValue TransposeScriptMatrix(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32* matrix = AcquireMatrixPayload();
    CopyTransposedMatrix((Quad16*)args[0].p, (Quad16*)matrix);
    SetScriptValueMatrix(&result, matrix);
    return result;
}

// Script built-in: the inverse of a 4x4 matrix.
ScriptValue InvertScriptMatrix(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32* matrix = AcquireMatrixPayload();
    InvertMatrix4x4(args[0].p, matrix);
    SetScriptValueMatrix(&result, matrix);
    return result;
}

// Script built-in: the matrix args[0] transformed by an object (args[1]), as a new matrix.
ScriptValue TransformScriptMatrixByObject(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32* matrix = AcquireMatrixPayload();
    TransformMatrixByObject((Mat4A*)args[0].p, (Mat4A*)args[1].p, (Quad16*)matrix);
    SetScriptValueMatrix(&result, matrix);
    return result;
}

// The script's rotation-blend built-in: takes the rotation between the matrices args[0] and args[1]
// as an axis and an angle, scales the angle by the weight args[2] and applies that partial rotation
// to args[0]'s three rows. The result is a matrix with the translation cleared.
ScriptValue InterpolateScriptRotation(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Mat3 delta;
    Vec4 axis;
    Mat3 rotated;
    Mat3 rotatedCopy; // a second copy of the rotated rows, never read
    f32 angle;
    f32* matrix = AcquireMatrixPayload();
    MultiplyMatrices3x3((Mat3*)args[0].p, (Mat3*)args[1].p, &delta);
    MatrixToAxisAngle(&delta, &angle, &axis);
    BuildAxisAngleMatrix(&axis, angle * args[2].f, &delta);
    const Mat3* from = (const Mat3*)args[0].p;
    u128 row0 = Vu0::Q(from->r[0]);
    Vu0::Q(rotatedCopy.r[0]) = Vu0::Q(rotated.r[0]) = Vu0::RotateUntied(delta, row0);
    Vu0::Q(rotatedCopy.r[1]) = Vu0::Q(rotated.r[1]) = Vu0::RotateUntied(delta, Vu0::Q(from->r[1]));
    Vu0::Q(rotatedCopy.r[2]) = Vu0::Q(rotated.r[2]) = Vu0::RotateUntied(delta, Vu0::Q(from->r[2]));
    *(Mat3*)matrix = rotated;
    ResetMatrixHomogeneous((HomogeneousMatrix*)matrix);
    SetScriptValueMatrix(&result, matrix);
    return result;
}

// Script built-in: the translation (the fourth row) of a matrix, as a vector.
ScriptValue GetScriptMatrixTranslation(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32* translation = AcquireVectorAPayload();
    *(Quad16*)translation = *(Quad16*)((Mat4A*)args[0].p)->m[3];
    SetScriptValueVectorA(&result, translation);
    return result;
}

// Script built-in: a copy of the matrix in args[0] with its homogeneous column reset.
ScriptValue GetScriptMatrixRotation(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32* matrix;
    matrix = AcquireMatrixPayload();
    *(Mat4A*)matrix = *(Mat4A*)args[0].v;
    ResetMatrixHomogeneous((HomogeneousMatrix*)matrix);
    SetScriptValueMatrix(&result, matrix);
    return result;
}

// Script built-in: the Euler angles of a matrix's rotation, as a vector.
ScriptValue GetScriptMatrixEuler(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32* angles = AcquireVectorAPayload();
    MatrixToEulerAngles((Mat4*)args[0].p, (Vec3*)angles);
    SetScriptValueVectorA(&result, angles);
    return result;
}

// Script built-in: the rotation of a matrix as a two-node list, the angle first and the axis
// second.
ScriptValue GetScriptMatrixAxisAngle(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec4U angle; // only x is used
    ScriptValueNode* angleCell = NewScriptValueNode();
    ScriptValueNode* axisCell = NewScriptValueNode();
    f32* axis = AcquireVectorAPayload();
    SetScriptValueVectorA(&axisCell->value, axis);
    angleCell->next = axisCell;
    MatrixToAxisAngle((Mat3*)args[0].p, &angle.x, (Vec4*)axis);
    SetScriptValueFloat(&angleCell->value, angle.x);
    SetScriptValueChain(&result, angleCell);
    return result;
}

// Script built-in: a matrix whose X axis points from args[0] to args[1], with Z as close to the
// up vector args[2] as possible (the world Z axis when args[2] is empty).
ScriptValue MakeScriptDirectionMatrix(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    u128 direction;
    const Vec4* up;
    if (args[2].tag == SCRIPT_TAG_EMPTY_LIST) {
        up = &g_unitZVector;
    } else {
        up = (const Vec4*)args[2].node->value.v;
    }
    direction = Vu0::Sub(Vu0::Q(*(Vec4*)args[1].v), Vu0::Q(*(Vec4*)args[0].v));
    f32* matrix = AcquireMatrixPayload();
    BuildBasisFromXAndZHint((const Vec4*)&direction, (const Vec4*)up, (Mat3*)matrix);
    ResetMatrixHomogeneous((HomogeneousMatrix*)matrix);
    SetScriptValueMatrix(&result, matrix);
    return result;
}

// Script built-in: a matrix with the object's rotation made upright and the object's position
// (the matrix's fourth row) as its translation.
ScriptValue MakeScriptUprightObjectMatrix(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    UprightBasis upright;
    f32* matrix = AcquireMatrixPayload();
    RotateMatrixUpright((Mat3*)args[0].p, 0, (Mat3*)&upright);
    BuildMatrixFromRotationAndTranslation((const Vec4*)((Mat4A*)args[0].p)->m[3], (const Mat3*)&upright, (Mat4A*)matrix);
    SetScriptValueMatrix(&result, matrix);
    return result;
}

// Script built-in: evaluates the polynomial c0 + x * (c1 + x * c2), with the coefficients taken
// from the float triple in args[0] and x from args[1].
ScriptValue EvalScriptQuadratic(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec3* coefficients = (Vec3*)args[0].v;
    {
        ScriptValue number = ConvertScriptValueToFloat(args + 1);
        f32 x = number.f;
        SetScriptValueFloat(&result, coefficients->x + x * (coefficients->y + x * coefficients->z));
    }
    return result;
}

// The script's clamped polynomial built-in: evaluates c0 + x*(c1 + x*c2) for the coefficient triple
// args[0] at x = args[2], then clamps the value into the float pair args[1] (low, high).
ScriptValue EvalScriptClampedQuadratic(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32* coefficients = args[0].v;
    f32* range = args[1].v;
    {
        ScriptValue number = ConvertScriptValueToFloat(args + 2);
        f32 x = number.f;
        f32 value = coefficients[0] + x * (coefficients[1] + x * coefficients[2]);
        f32 low = range[0];
        f32 high = range[1];
        if (value < low) {
            value = low;
        } else if (high < value) {
            value = high;
        }
        SetScriptValueFloat(&result, value);
    }
    return result;
}

// The script's built-in that fits a quadratic through three points of a curve: the four numbers are
// the values at t = 0 and t = 1, the t of the third point, and the value there; the three
// coefficients come back as a four-float vector (FitQuadraticCurve), the fourth float is not
// written here.
ScriptValue MakeScriptVector4FromFour(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32* coefficients = AcquireVectorBPayload();
    {
        ScriptValue startNumber = ConvertScriptValueToFloat(args);
        f32 start = startNumber.f;
        ScriptValue endNumber = ConvertScriptValueToFloat(args + 1);
        f32 end = endNumber.f;
        ScriptValue middleTNumber = ConvertScriptValueToFloat(args + 2);
        f32 middleT = middleTNumber.f;
        ScriptValue middleNumber = ConvertScriptValueToFloat(args + 3);
        FitQuadraticCurve(coefficients, start, end, middleT, middleNumber.f);
    }
    SetScriptValueVectorB(&result, coefficients);
    return result;
}

// Script built-in: args[1] clamped to the range in args[0].
ScriptValue ClampScriptToRange(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    void* range = args[0].p;
    {
        ScriptValue number = ConvertScriptValueToFloat(args + 1);
        SetScriptValueFloat(&result, ClampToRange((ValueRange*)range, number.f));
    }
    return result;
}

// Script built-in: whether args[1] lies inside the range in args[0].
ScriptValue TestScriptInsideRange(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    void* range = args[0].p;
    {
        ScriptValue number = ConvertScriptValueToFloat(&args[1]);
        SetScriptValueBool(&result, IsInsideRange((ValueRange*)range, number.f));
    }
    return result;
}

// Script built-in: the float argument truncated to an int.
ScriptValue ConvertScriptFloatToInt(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueInt(&result, (s32)args->f);
    return result;
}

// Script built-in: the float plus 1, truncated to an int (so exact integers go up too).
ScriptValue RoundScriptFloatUp(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 rounded = (s32)(args->f + 1.0f);
    SetScriptValueInt(&result, rounded);
    return result;
}

// Script built-in: the float plus 0.5, truncated to an int.
ScriptValue RoundScriptFloat(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 rounded = (s32)(args->f + 0.5f);
    SetScriptValueInt(&result, rounded);
    return result;
}

// Script built-in: the float truncated toward zero, as an int.
ScriptValue TruncateScriptFloat(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 truncated = (s32)args->f;
    SetScriptValueInt(&result, truncated);
    return result;
}

// Script built-in: the absolute value of an int or float.
ScriptValue GetScriptAbsolute(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    if (args->tag == SCRIPT_TAG_INT) {
        s32 value = args->i;
        value = value < 0 ? -value : value;
        SetScriptValueInt(&result, value);
    } else {
        f32 value = args->f;
        if (value < 0.0f) {
            value = -value;
        }
        SetScriptValueFloat(&result, value);
    }
    return result;
}

// The script's max built-in: the largest of args[0] and every element of the rest list in args[1].
// Ints and floats compare across types, and the winning value is kept as it was (an int stays an
// int).
ScriptValue GetScriptMaximum(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue best;
    best = *args;
    // args now walks the rest list
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        args = 0;
    } else {
        args = &args[1].node->value;
    }
    ScriptValueNode* other = (ScriptValueNode*)args;
    if (other != 0) {
        do {
            if (best.tag == SCRIPT_TAG_INT) {
                if (other->value.tag == SCRIPT_TAG_INT) {
                    if (best.i < other->value.i) {
                        best = other->value;
                    }
                } else {
                    if ((f32)best.i < other->value.f) {
                        best = other->value;
                    }
                }
            } else {
                if (other->value.tag == SCRIPT_TAG_INT) {
                    if (best.f < (f32)other->value.i) {
                        best = other->value;
                    }
                } else {
                    f32 otherFloat = other->value.f;
                    if (best.f < otherFloat) {
                        best = other->value;
                    }
                }
            }
            other = other->next;
        } while (other != 0);
    }
    return best;
}

// The script's min built-in, GetScriptMaximum with the comparison reversed: the smallest of args[0]
// and every element of the rest list, keeping the winner's own type.
ScriptValue GetScriptMinimum(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue best;
    best = *args;
    // args now walks the rest list
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        args = 0;
    } else {
        args = &args[1].node->value;
    }
    ScriptValueNode* other = (ScriptValueNode*)args;
    if (other != 0) {
        do {
            if (best.tag == SCRIPT_TAG_INT) {
                if (other->value.tag == SCRIPT_TAG_INT) {
                    if (other->value.i < best.i) {
                        best = other->value;
                    }
                } else {
                    if (other->value.f < (f32)best.i) {
                        best = other->value;
                    }
                }
            } else {
                if (other->value.tag == SCRIPT_TAG_INT) {
                    if ((f32)other->value.i < best.f) {
                        best = other->value;
                    }
                } else {
                    if (other->value.f < best.f) {
                        best = other->value;
                    }
                }
            }
            other = other->next;
        } while (other != 0);
    }
    return best;
}

// Script built-in: the integer remainder of args[0] divided by args[1].
ScriptValue GetScriptRemainder(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 remainder = args[0].i % args[1].i;
    SetScriptValueInt(&result, remainder);
    return result;
}

// Script built-in: the game time, as a float.
ScriptValue GetScriptClock(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueFloat(&result, g_gameTime);
    return result;
}

// The script's delayed-call built-in: makes an entry from the delay in args[0], the function in
// args[1] and the remaining arguments (each as a quoted constant) and pushes it on the list the
// current world keeps in its script scope under scopeVariableId (world.cpp reads that list back).
// Gives back the empty value.
ScriptValue ScheduleScriptCall(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue scheduled;
    // The entry: (delay (quote function)), then each further argument quoted
    ScriptValueNode* entry = NewScriptValueNode();
    ScriptValueNode* delay = NewScriptValueNode();
    ScriptValueNode* callCell = NewScriptValueNode();
    ScriptValueNode* quoted = NewScriptValueNode();
    ScriptValueNode* quote;
    ScriptValueNode* function;
    quote = NewScriptValueNode();
    function = NewScriptValueNode();
    SetScriptValueChain(&entry->value, delay);
    SetScriptValueFloat(&delay->value, ConvertScriptValueToFloat(args).f);
    delay->next = callCell;
    SetScriptValueChain(&callCell->value, quoted);
    SetScriptValueChain(&quoted->value, quote);
    SetScriptValueTag(&quote->value, SCRIPT_FORM_QUOTE);
    quote->next = function;
    SetScriptValueRecord(&function->value, args[1].rec);
    // The rest argument: append each of its cells to the call as (quote argument)
    s32 restIndex = g_scheduleScriptCallArgCount;
    if (restIndex < count) {
        ScriptValueNode* argument = args[restIndex].node;
        if (argument) {
            ScriptValueNode* previous = quoted;
            do {
                quoted = NewScriptValueNode();
                quote = NewScriptValueNode();
                SetScriptValueChain(&quoted->value, quote);
                SetScriptValueTag(&quote->value, SCRIPT_FORM_QUOTE);
                quote->next = argument;
                previous->next = quoted;
                ScriptValueNode* following = argument->next;
                argument->next = 0;
                argument = following;
                previous = quoted;
            } while (argument);
        }
    }
    // Push it on the world's list of scheduled calls
    LookupScriptVariable(g_currentWorld->scriptScope, g_currentWorld->scopeVariableId, 0, &scheduled);
    if (scheduled.tag == SCRIPT_TAG_LIST) {
        entry->next = scheduled.node;
    }
    SetScriptValueChain(&scheduled, entry);
    AssignScriptVariable(g_currentWorld->scriptScope, g_currentWorld->scopeVariableId, &scheduled);
    return result;
}

// Script built-in: sets the event timer of the placed object args[0] to args[1].
ScriptValue SetScriptObjectEventTimer(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    PlacedObject* object = (PlacedObject*)args[0].p;
    f32 timer = ConvertScriptValueToFloat(args + 1).f;
    object->eventTimer = timer;
    return result;
}

// What DispatchScriptObjectProperty does with the property.
enum ScriptObjectPropertyOp {
    SCRIPT_PROPERTY_ADD = 0x63,       // AddObjectProperty
    SCRIPT_PROPERTY_SET_EXTRA = 0x64, // SetExtraObjectProperty
    SCRIPT_PROPERTY_UPDATE = 0x65,    // UpdateObjectProperty
    SCRIPT_PROPERTY_GET = 0x66        // GetObjectProperty
};

// The shared body of the four object-property built-ins: reads the object (args[0]) and the
// property key (args[1]) and calls AddObjectProperty, SetExtraObjectProperty, UpdateObjectProperty
// or GetObjectProperty, with args[2] as the value for the first three. The call's result is the
// built-in's result.
ScriptValue DispatchScriptObjectProperty(s32 count, ScriptValue* args, ScriptScope* scope, s32 op)
{
    ScriptValue result;
    BaseObject* object = (BaseObject*)args[0].p;
    s32 key = args[1].i;
    switch (op) {
    case SCRIPT_PROPERTY_ADD:
        result = AddObjectProperty(object, key, &args[2]);
        break;
    case SCRIPT_PROPERTY_SET_EXTRA:
        result = SetExtraObjectProperty(object, key, &args[2]);
        break;
    case SCRIPT_PROPERTY_UPDATE:
        result = UpdateObjectProperty(object, key, &args[2]);
        break;
    case SCRIPT_PROPERTY_GET:
        result = GetObjectProperty(object, key);
        break;
    }
    return result;
}

// Script built-in: adds a property to an object.
ScriptValue AddScriptObjectProperty(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return DispatchScriptObjectProperty(count, args, scope, SCRIPT_PROPERTY_ADD);
}

// Script built-in: sets an extra property of an object.
ScriptValue SetScriptExtraObjectProperty(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return DispatchScriptObjectProperty(count, args, scope, SCRIPT_PROPERTY_SET_EXTRA);
}

// Script built-in: updates a property of an object.
ScriptValue UpdateScriptObjectProperty(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return DispatchScriptObjectProperty(count, args, scope, SCRIPT_PROPERTY_UPDATE);
}

// Script built-in: reads a property of an object.
ScriptValue GetScriptObjectProperty(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return DispatchScriptObjectProperty(count, args, scope, SCRIPT_PROPERTY_GET);
}

// Turns count object pointers into a script list of reference values, in order; a count of 0
// gives the empty list. The built-ins that search for objects use it to hand their results to the
// script.
ScriptValue MakeScriptRefList(s32 count, void** values)
{
    ScriptValue list;
    if (count != 0) {
        ScriptValueNode* last = 0;
        if (count > 0) {
            void** value = values;
            s32 left = count;
            do {
                ScriptValueNode* cell = NewScriptValueNode();
                if (last) {
                    last->next = cell;
                } else {
                    SetScriptValueChain(&list, cell);
                }
                SetScriptValuePointerB(&cell->value, *value);
                last = cell;
                value++;
            } while (--left != 0);
        }
    } else {
        SetScriptValueTag(&list, SCRIPT_TAG_EMPTY_LIST);
    }
    return list;
}

// How many objects the list built-ins gather at most (the stack buffer's size in pointers).
#define SCRIPT_OBJECT_LIST_MAX 0x40
#define SCRIPT_GATHER_LIST_MAX 0x100

// Script built-in (find-object id asker): the first object with the object id args[0], searched in
// the asker's group (args[1]) or the whole world when there is no asker; null when none.
ScriptValue FindScriptObject(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    void* found;
    found = FindFirstObjectById(g_currentWorld, args[1].i ? OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_GROUP : OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD,
                                args[0].i, args[1].p);
    SetScriptValuePointerB(&result, found);
    return result;
}

// Script built-in (find-object-list id asker): like FindScriptObject, but a list of up to 0x40
// objects.
ScriptValue FindScriptObjectList(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    void* found[SCRIPT_OBJECT_LIST_MAX];
    s32 n = GatherObjectsByMode(g_currentWorld, args[1].i ? OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_GROUP : OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD,
                                args[0].i, args[1].p, SCRIPT_OBJECT_LIST_MAX, found);
    result = MakeScriptRefList(n, found);
    return result;
}

// Script built-in: the first object with the object id args[0] at the group level nearest the
// asker (args[1]); null when none.
ScriptValue FindScriptObjectById(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    void* found;
    found = FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, args[0].i, args[1].p);
    SetScriptValuePointerB(&result, found);
    return result;
}

// Script built-in: like FindScriptObjectById, but a list of up to 0x40 objects.
ScriptValue FindScriptObjectListById(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    void* found[SCRIPT_OBJECT_LIST_MAX];
    s32 n = GatherObjectsByMode(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, args[0].i, args[1].p, SCRIPT_OBJECT_LIST_MAX, found);
    result = MakeScriptRefList(n, found);
    return result;
}

// Script built-in: the switched collider that is active now (the one the player controls).
ScriptValue GetScriptControlledObject(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValuePointerB(&result, GetActiveSwitchedCollider());
    return result;
}

// Script built-in: the current world.
ScriptValue GetScriptWorld(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValuePointerB(&result, g_currentWorld);
    return result;
}

// Script built-in: the camera.
ScriptValue GetScriptCamera(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValuePointerB(&result, g_camera);
    return result;
}

// Script built-in: like FindScriptObjectList but gathers up to 0x100 objects through
// GatherObjectsById.
ScriptValue GatherScriptObjectsById(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    void* found[SCRIPT_GATHER_LIST_MAX];
    s32 n = GatherObjectsById(g_currentWorld, args[1].i ? OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_GROUP : OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD,
                              args[0].i, args[1].p, SCRIPT_GATHER_LIST_MAX, found);
    result = MakeScriptRefList(n, found);
    return result;
}

// Script built-in: the colliders of the current world inside the box between its two corner
// vectors (taken component by component, so either corner order works), as a list of references.
// Both corners are read through ScriptValue::Vector().
ScriptValue FindScriptObjectsInBox(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec4 lo;
    Vec4 hi;
    s32 n;
    Collider** found;
    Vu0::Set(lo, Vu0::Min(Vu0::Q(*args[0].Vector()), Vu0::Q(*args[1].Vector())));
    Vu0::Set(hi, Vu0::Max(Vu0::Q(*args[0].Vector()), Vu0::Q(*args[1].Vector())));
    // The found list lives in back memory until the reference list is built
    PushBackMemoryMark();
    GatherCollidersInBox(g_currentWorld, 0, &lo, &hi, 0, 0, &n, &found);
    result = MakeScriptRefList(n, (void**)found);
    PopBackMemoryMark();
    return result;
}

// Script built-in: the colliders of the current world within a radius (args[1], an int or a float)
// of a point (args[0]), as a list of references.
ScriptValue FindScriptObjectsInSphere(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 n;
    Collider** found;
    f32 radius;
    if (args[1].tag == SCRIPT_TAG_INT) radius = (f32)args[1].i; else radius = args[1].f;
    PushBackMemoryMark();
    GatherCollidersInSphere(g_currentWorld, 0, radius, (Vec4*)args[0].v, 0, 0, &n, &found);
    result = MakeScriptRefList(n, (void**)found);
    PopBackMemoryMark();
    return result;
}

// The two modes of SearchScriptObjectHits.
enum ScriptHitSearch {
    SCRIPT_HITS_ALL = 0x71,     // every hit, as a list of (object entry exit)
    SCRIPT_HIT_FIRST = 0x72     // the first hit, as (object exit)
};

// A 16-byte vector payload (AcquireVectorAPayload) holding a copy of point.
static inline f32* NewScriptPointPayload(const Vec4& point)
{
    Vec4* payload = (Vec4*)AcquireVectorAPayload();
    *payload = point;
    return (f32*)payload;
}

// The shared search of the two ray-test built-ins: tests each object of the list args[0] against
// the segment from args[1] to args[2] (FindNearestSpanObject). SCRIPT_HITS_ALL collects every hit
// as a list of (object entry-point exit-point); SCRIPT_HIT_FIRST stops at the first hit and gives
// (object exit-point). No hit gives the empty list.
ScriptValue SearchScriptObjectHits(s32 mode, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ColliderSpan span;
    void* tested;
    if (args[0].tag == SCRIPT_TAG_EMPTY_LIST) {
        result = *args;
    } else {
        s32 collectAll = SCRIPT_HITS_ALL;
        ScriptValueNode* head = 0;
        ScriptValueNode* tail;
        ScriptValueNode* it;
        for (it = args[0].node; it != 0; it = it->next) {
            ScriptValue* from = &args[1];
            ScriptValue* to = &args[2];
            ScriptValueNode* objectNode;
            ScriptValueNode* pointNode;         // the first vector of the hit
            ScriptValueNode* secondPointNode;   // the second, when there are two
            void* object = it->value.p;
            if (object == 0)
                continue;
            tested = object;
            if (FindNearestSpanObject(0, (Vec4*)from->p, (Vec4*)to->p, 1, (Collider**)&tested, &span) == 0)
                continue;
            if (mode == collectAll) {
                // Append the hit (object entry exit) to the result list
                objectNode = NewScriptValueNode();
                pointNode = NewScriptValueNode();
                secondPointNode = NewScriptValueNode();
                SetScriptValuePointerB(&objectNode->value, object);
                objectNode->next = pointNode;
                SetScriptValueVectorA(&pointNode->value, NewScriptPointPayload(span.q[0]));
                pointNode->next = secondPointNode;
                SetScriptValueVectorA(&secondPointNode->value, NewScriptPointPayload(span.q[1]));
                ScriptValueNode* hitNode = NewScriptValueNode();
                SetScriptValueChain(&hitNode->value, objectNode);
                if (head != 0)
                    tail->next = hitNode;
                else
                    head = hitNode;
                tail = hitNode;
            } else {
                // The first hit ends the search: (object exit)
                objectNode = NewScriptValueNode();
                pointNode = NewScriptValueNode();
                SetScriptValuePointerB(&objectNode->value, object);
                objectNode->next = pointNode;
                SetScriptValueVectorA(&pointNode->value, NewScriptPointPayload(span.q[1]));
                SetScriptValueChain(&result, objectNode);
                return result;
            }
        }
        if (head != 0)
            SetScriptValueChain(&result, head);
        else
            result.tag = SCRIPT_TAG_EMPTY_LIST;
    }
    return result;
}

// Script built-in: every hit of the objects args[0] on the segment args[1] to args[2], as a list of
// (object entry exit).
ScriptValue CollectScriptObjectHits(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    result = SearchScriptObjectHits(SCRIPT_HITS_ALL, count, args, scope);
    return result;
}

// Script built-in: the first object of args[0] hit by the segment args[1] to args[2], as
// (object exit), or the empty list.
ScriptValue FindScriptObjectHit(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    result = SearchScriptObjectHits(SCRIPT_HIT_FIRST, count, args, scope);
    return result;
}

// Script built-in: the point args[2], given in the frame of object args[0], expressed in the frame
// of object args[1].
ScriptValue TransformScriptPointBetweenFrames(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32* point = AcquireVectorAPayload();
    TransformPointBetweenFrames((PlacedObject*)args[0].p, (PlacedObject*)args[1].p, (Vec4*)args[2].p, (Vec4*)point);
    SetScriptValueVectorA(&result, point);
    return result;
}

// Script built-in: the direction args[2] moved from one object's frame to the other's (rotation
// only).
ScriptValue TransformScriptDirectionBetweenFrames(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32* direction = AcquireVectorAPayload();
    TransformDirectionBetweenFrames((PlacedObject*)args[0].p, (PlacedObject*)args[1].p, (Vec4*)args[2].p, (Vec4*)direction);
    SetScriptValueVectorA(&result, direction);
    return result;
}

// Script built-in: the rotation args[2] expressed in one object's frame, converted to the other
// object's frame, as a matrix (no translation).
ScriptValue TransformScriptRotationBetweenFrames(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32* matrix;
    matrix = AcquireMatrixPayload();
    TransformRotationBetweenFrames((PlacedObject*)args[0].p, (PlacedObject*)args[1].p, (Mat3*)args[2].v, (Mat3*)matrix);
    ResetMatrixHomogeneous((HomogeneousMatrix*)matrix);
    SetScriptValueMatrix(&result, matrix);
    return result;
}

// Script built-in: the point in front of the camera, at the camera's near distance along its
// forward axis (the rotation's first row).
ScriptValue GetScriptPointAheadOfCamera(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec4 offset;
    Vec4 distance;
    f32* point = AcquireVectorAPayload();
    Camera* camera = g_camera;
    Vu0::Q(distance) = Vu0::FromFloatAt(camera->nearDistance);
    Vu0::Q(offset) = Vu0::MulX(Vu0::Q(camera->rotation), Vu0::Q(distance));
    Vu0::Q(*(Vec4*)point) = Vu0::Add(Vu0::Q(camera->position), Vu0::Q(offset));
    SetScriptValueVectorA(&result, point);
    return result;
}

// Script built-in: plays the sound effect numbered args[0], attached to the object args[1] if
// there is one (asking for its handle only then), and gives back the handle (0 when none), then
// lets go of the handle so the sound runs on by itself.
ScriptValue StartScriptEffect(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 handle;
    handle = 0;
    StartSoundEffect(args[0].i, (PlayingSound**)(args[1].i ? &handle : 0), (BaseObject*)args[1].i, 0,
                     3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    SetScriptValueInt(&result, handle);
    if (handle != 0) ClearSoundRecordHandle((PlayingSound**)&handle);
    return result;
}

// Script built-in: stops the sound whose handle is args[0]; gives back the empty value.
ScriptValue StopScriptEffect(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    StopSoundRecord((PlayingSound*)args[0].p, 0);
    result.tag = SCRIPT_TAG_NOTHING;
    return result;
}

// Script built-in: starts the pad record's pattern args[0] at the rate given by args[1] (an int or
// a float). Gives back the unset value.
ScriptValue StartScriptPadRecordPattern(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    PadRecord* record = &g_padRecord;
    s32 pattern = args[0].i;
    StartPadRecordPattern(record, pattern, ConvertScriptValueToFloat(args + 1).f);
    return result;
}

// Script built-in: sends a point event (a position, args[0], and a value, args[1]) to the world's
// listener; gives back the empty value.
ScriptValue SendScriptPointEventToWorldListener(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    void* point = args[0].p;
    SendPointEventToWorldListener((Quad16*)point, ConvertScriptValueToFloat(args + 1).f);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// What SampleScriptAnimation's mask (args[6]) asks for: one list per bit set.
enum ScriptSampleMask {
    SCRIPT_SAMPLE_POSITIONS = 1,    // a vector per sample
    SCRIPT_SAMPLE_ROTATIONS = 2,    // a rotation matrix per sample
    SCRIPT_SAMPLE_EXTRA_A = 4,      // SampleAnimationFrameChain's third output, a vector per sample
    SCRIPT_SAMPLE_EXTRA_B = 8,      // and its fourth
    SCRIPT_SAMPLE_LAST = 8
};

// The script's animation-sampling built-in: samples the animation args[0] between the times
// args[1] and args[2] (ints or floats), relative to the objects args[3] and args[4], at args[5]
// points (SampleAnimationFrameChain), and gives back a list holding, for each bit set in the mask
// args[6] (ScriptSampleMask, in bit order), a list of the samples of that kind. The buffers come
// from back memory, released on return.
ScriptValue SampleScriptAnimation(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 sampleCount;
    s32 mask;
    void* from;
    void* to;
    u8* positions = 0;
    u8* rotations = 0;
    u8* extraA = 0;
    u8* extraB = 0;
    void* anim = args[0].p;
    f32 start = ConvertScriptValueToFloat(args + 1).f;
    f32 end = ConvertScriptValueToFloat(args + 2).f;
    from = args[3].p;
    to = args[4].p;
    sampleCount = args[5].i;
    mask = args[6].i;
    // Sample into back-memory buffers for the kinds asked for
    PushBackMemoryMark();
    if (mask & SCRIPT_SAMPLE_POSITIONS) {
        positions = (u8*)AllocateBackMemory(sampleCount * sizeof(ScriptSampleQuad));
    }
    if (mask & SCRIPT_SAMPLE_ROTATIONS) {
        rotations = (u8*)AllocateBackMemory(sampleCount * sizeof(ScriptSampleRotation));
    }
    if (mask & SCRIPT_SAMPLE_EXTRA_A) {
        extraA = (u8*)AllocateBackMemory(sampleCount * sizeof(ScriptSampleQuad));
    }
    if (mask & SCRIPT_SAMPLE_EXTRA_B) {
        extraB = (u8*)AllocateBackMemory(sampleCount * sizeof(ScriptSampleQuad));
    }
    SampleAnimationFrameChain((Animation*)anim, start, end, (PlacedObject*)from, (PlacedObject*)to, sampleCount,
                              (Vec4*)positions, (Mat3*)rotations, (Vec4*)extraA, (Vec4*)extraB);
    // One list of script values per kind asked for
    ScriptValueNode* head = 0;
    ScriptValueNode* tail = 0;
    for (s32 bit = 1; bit <= SCRIPT_SAMPLE_LAST; bit <<= 1) {
        if (!(mask & bit)) {
            continue;
        }
        ScriptValueNode* node = NewScriptValueNode();
        if (tail != 0) {
            tail->next = node;
        } else {
            head = node;
        }
        tail = node;
        SetScriptValueTag(&node->value, SCRIPT_TAG_EMPTY_LIST);
        ScriptValueNode* last = 0;
        for (s32 i = 0; i < sampleCount; i++) {
            // The sample's byte offsets into the back-memory buffers, computed before the switch:
            // loop.c then finds every index of i in its first pass and counts the loop down.
            s32 quad = i * sizeof(ScriptSampleQuad);
            s32 rot = i * sizeof(ScriptSampleRotation);
            node = NewScriptValueNode();
            switch (bit) {
            case SCRIPT_SAMPLE_POSITIONS: {
                ScriptSampleQuad* p = (ScriptSampleQuad*)AcquireVectorAPayload();
                *p = *(ScriptSampleQuad*)(positions + quad);
                SetScriptValueVectorA(&node->value, (f32*)p);
                break;
            }
            case SCRIPT_SAMPLE_ROTATIONS: {
                f32* m = AcquireMatrixPayload();
                CopyRotationMatrix((Quad16*)m, (const Quad16*)(rotations + rot));
                SetScriptValueMatrix(&node->value, m);
                break;
            }
            case SCRIPT_SAMPLE_EXTRA_A: {
                ScriptSampleQuad* p = (ScriptSampleQuad*)AcquireVectorAPayload();
                *p = *(ScriptSampleQuad*)(extraA + quad);
                SetScriptValueVectorA(&node->value, (f32*)p);
                break;
            }
            case SCRIPT_SAMPLE_EXTRA_B: {
                ScriptSampleQuad* p = (ScriptSampleQuad*)AcquireVectorAPayload();
                *p = *(ScriptSampleQuad*)(extraB + quad);
                SetScriptValueVectorA(&node->value, (f32*)p);
                break;
            }
            }
            if (last != 0) {
                last->next = node;
            } else {
                SetScriptValueChain(&tail->value, node);
            }
            last = node;
        }
    }
    PopBackMemoryMark();
    if (head != 0) {
        SetScriptValueChain(&result, head);
    } else {
        SetScriptValueTag(&result, SCRIPT_TAG_EMPTY_LIST);
    }
    return result;
}

// Writes a float into out as a 128-bit value (the float in the low word).
u128* StoreFloatAsQuadword(u128* out, f32 f)
{
    *out = (u128)Vu0::ScalarInGpr(f);
    return out;
}

// Copies the 128-bit value at src into out.
u128* CopyQuadword(u128* out, void* src)
{
    *out = *(u128*)src;
    return out;
}

// Stores a 128-bit value into out.
u128* StoreQuadword(u128* out, u128 v)
{
    *out = v;
    return out;
}

// b scaled by a's x.
u128 ScaleQuadword(u128 a, u128 b)
{
    return Vu0::MulX(b, a);
}

// Evaluator for a variable node (its int is the variable's key): looks the key up through the
// scope chain and gives back its value.
ScriptValue EvalScriptVariable(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue value;
    LookupScriptVariable(scope, expr->value.i, 1, &value);
    return value;
}

// Evaluator for an assignment (set! name value): evaluates the value, stores it into the existing
// variable of that key in the scope chain (AssignScriptVariable) and gives back what that gives.
ScriptValue EvalScriptAssign(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode* op = expr->value.node;
    ScriptValueNode* name = op->next;
    result = EvalScriptExpression(name->next, scope);
    result = AssignScriptVariable(scope, name->value.i, &result);
    return result;
}

// Evaluator for a definition (define name value): evaluates the value and defines a new variable
// of that key in the innermost scope (DefineScriptVariable), giving back what that gives.
ScriptValue EvalScriptDefine(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode* op = expr->value.node;
    ScriptValueNode* name = op->next;
    result = EvalScriptExpression(name->next, scope);
    result = DefineScriptVariable(scope, name->value.i, &result);
    return result;
}

// The message EvalScriptAssert prints, a 16-byte aligned string.
INCLUDE_RODATA(D_00249200);

// The script's assert form (assert condition (message...)): evaluates the condition and, when its
// value is zero, prints the failure message (PrintFormatted) and evaluates the message list's
// arguments for nothing (IgnoreScriptArgument). Either way it gives back the empty result.
ScriptValue EvalScriptAssert(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode* op = expr->value.node;
    ScriptValueNode* condition = op->next;
    ScriptValueNode* message = condition->next;
    result = EvalScriptExpression(condition, scope);
    if (result.i == 0) {
        ScriptValueNode* messageHead = message->value.node;
        ScriptValueNode* messageArgs = messageHead->next;
        PrintFormatted(g_assertFailedMessage);
        IgnoreScriptArgument(1, &messageArgs->value, scope);
    }
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// The script's if form (if condition then [else]): evaluates the condition; if it is true (a bool
// value of 1) it evaluates and gives back the then-branch, otherwise the else-branch, or the empty
// result when there is no else.
ScriptValue EvalScriptIf(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode* condition;
    ScriptValueNode* thenBranch;
    ScriptValueNode* elseBranch;
    condition = expr->value.node->next;
    thenBranch = condition->next;
    elseBranch = thenBranch->next;
    result = EvalScriptExpression(condition, scope);
    if (result.i == 1) {
        result = EvalScriptExpression(thenBranch, scope);
    } else if (elseBranch != 0) {
        result = EvalScriptExpression(elseBranch, scope);
    } else {
        SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    }
    return result;
}

// The script's or form: evaluates the operands in order and gives back the first one that is not
// boolean false, without evaluating the rest; false when none is.
ScriptValue EvalScriptOr(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode* operand = expr->value.node->next;
    if (operand != 0) {
        do {
            result = EvalScriptExpression(operand, scope);
            if (result.tag != SCRIPT_TAG_BOOL || result.i != 0)
                return result;
            operand = operand->next;
        } while (operand != 0);
    }
    SetScriptValueBool(&result, 0);
    return result;
}

// The script's and form: starts from true and evaluates the operands in order, stopping at the
// first boolean false (which it gives back); otherwise it gives back the last operand's value.
ScriptValue EvalScriptAnd(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, 1);
    for (ScriptValueNode* operand = expr->value.node->next; operand != 0; operand = operand->next) {
        result = EvalScriptExpression(operand, scope);
        if (result.tag == SCRIPT_TAG_BOOL && result.i == 0)
            return result;
    }
    return result;
}

// The script's cond form: each clause is a test followed by a body. It runs the body of the first
// clause whose test is not boolean false (an else clause always matches) and gives back the body's
// last value, or the test's own value when the body is empty; no matching clause gives the empty
// result.
ScriptValue EvalScriptCond(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result, test;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    ScriptValueNode* clause = expr->value.node->next;
    while (clause) {
        ScriptValueNode* e = clause->value.node;
        s32 matched;
        if (e->value.tag == SCRIPT_FORM_ELSE) {
            matched = 1;
        } else {
            test = EvalScriptExpression(e, scope);
            matched = 0;
            if (test.tag != SCRIPT_TAG_BOOL || test.i != 0)
                matched = 1;
            if (matched && e->next == 0)
                result = test;
        }
        if (matched) {
            // Run the body; the loop then ends
            for (e = e->next; e; e = e->next) {
                result = EvalScriptExpression(e, scope);
            }
            clause = 0;
        } else {
            clause = clause->next;
        }
    }
    return result;
}

// The script's case form: evaluates the key, then walks the clauses, each a list of constants and a
// body. The first clause that has a constant identical to the key (TestScriptValuesIdentical), or
// the else clause, has its body evaluated and the last value is the result; no match gives the
// empty result.
ScriptValue EvalScriptCase(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue compared[2];    // the key and the constant, as TestScriptValuesIdentical's arguments
    ScriptValue same;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    // The key
    ScriptValueNode* key = expr->value.node->next;
    compared[0] = EvalScriptExpression(key, scope);
    // The first clause holding an identical constant (or the else clause) runs its body
    expr = key->next;
    if (expr) do {
        ScriptValueNode* e = expr->value.node;
        s32 found;
        if (e->value.tag == SCRIPT_FORM_ELSE) {
            found = 1;
        } else {
            found = 0;
            ScriptValueNode* constant = e->value.node;
            if (constant) {
                do {
                    compared[1] = constant->value;
                    same = TestScriptValuesIdentical(2, compared, scope);
                    if (same.tag == SCRIPT_TAG_BOOL && same.i != 0) {
                        found = 1;
                        constant = 0;
                    } else {
                        constant = constant->next;
                    }
                } while (constant);
            }
        }
        if (found) {
            e = e->next;
            if (e) {
                do {
                    result = EvalScriptExpression(e, scope);
                    e = e->next;
                } while (e);
            }
            expr = 0;
        } else {
            expr = expr->next;
        }
    } while (expr);
    return result;
}

// The script's let form: when the first operand is a list of (name value) bindings, evaluates each
// value in the outer scope and defines it in a new scope whose parent is the current one; otherwise
// the body runs in the current scope. The remaining operands are evaluated in order and the last
// value is the result.
ScriptValue EvalScriptLet(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result, value, defined;
    ScriptValueNode* bindings = expr->value.node->next;
    ScriptScope* bodyScope;
    ScriptValueNode* body;
    // The bindings: each value evaluated in the outer scope and defined in the new one
    if (bindings->value.tag == SCRIPT_TAG_LIST) {
        bodyScope = NewScriptScope();
        ScriptValueNode* binding = bindings->value.node;
        if (binding) {
            do {
                ScriptValueNode* name = binding->value.node;
                value = EvalScriptExpression(name->next, scope);
                defined = DefineScriptVariable(bodyScope, name->value.i, &value);
                binding = binding->next;
            } while (binding);
        }
        SetScriptScopeParent(bodyScope, scope);
    } else {
        bodyScope = scope;
    }
    // The body
    body = bindings->next;
    while (body) {
        result = EvalScriptExpression(body, bodyScope);
        body = body->next;
    }
    return result;
}

// The script's while form: evaluates the test and, for as long as it is not boolean false,
// evaluates the body; gives back the empty result.
ScriptValue EvalScriptWhile(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue value;
    ScriptValueNode* test = expr->value.node->next;
    ScriptValueNode* body = test->next;
    for (;;) {
        value = EvalScriptExpression(test, scope);
        if (value.tag == SCRIPT_TAG_BOOL && value.i == 0)
            break;
        value = EvalScriptExpression(body, scope);
    }
    SetScriptValueTag(&value, SCRIPT_TAG_NOTHING);
    return value;
}

// The script's lambda form (lambda (params...) body...): makes a function record holding the
// defining scope, the parameter list, the body and the parameter count; a rest marker ends the
// fixed parameters and says the function takes the rest of the arguments as a list.
ScriptValue EvalScriptLambda(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode* params = expr->value.node->next;
    ScriptValueNode* body = params->next;
    ScriptValueRecord* function = NewScriptValueRecord();
    function->scope = (s32)scope;
    if (params->value.tag == SCRIPT_TAG_EMPTY_LIST)
        function->params = 0;
    else
        function->params = (s32)params->value.node;
    function->body = (s32)body;
    // Count the fixed parameters, up to a rest marker
    s32 takesRest = 0;
    s32 fixedCount = 0;
    ScriptValueNode* param = (ScriptValueNode*)function->params;
    while (param != 0) {
        if (param->value.tag == SCRIPT_FORM_REST) {
            takesRest = 1;
            param = 0;
        } else {
            param = param->next;
            fixedCount++;
        }
    }
    function->paramCount = fixedCount;
    function->takesRest = takesRest;
    SetScriptValueRecord(&result, function);
    return result;
}

// Evaluates a chain of expressions (at least one) in order and gives back the last result: a
// script function's body.
ScriptValue EvalScriptBody(ScriptValueNode* list, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode* e = list;
    do {
        result = EvalScriptExpression(e, scope);
        e = e->next;
    } while (e);
    return result;
}

// Evaluator for a sequence (begin e...): evaluates each expression in order and gives back the last
// result (the empty value when there are none).
ScriptValue EvalScriptSequence(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    for (ScriptValueNode* e = expr->value.node->next; e != 0; e = e->next) {
        result = EvalScriptExpression(e, scope);
    }
    return result;
}

// The most arguments a call evaluates (EvalScriptCall's argument array).
#define SCRIPT_CALL_MAX_ARGS 32

// Evaluates a call: the operator is a built-in (an index into g_scriptBuiltins), a host function or
// a script function. The fixed arguments are evaluated into an array and, when the operator takes
// the rest, the extra ones are collected into a list after them. A built-in or host function is
// called directly; a script function's body runs in a new scope under its defining scope.
ScriptValue EvalScriptCall(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValueNode* arg;
    ScriptValue op;
    ScriptValue value;
    ScriptValue args[SCRIPT_CALL_MAX_ARGS];
    s32 paramTotal;
    ScriptBuiltin* builtin;
    ScriptHostCall* host;
    ScriptValueRecord* function;
    s32 fixedCount;
    s32 takesRest;
    s32 argCount;
    s32 i;

    // The operator: how many fixed arguments it takes and whether it takes the rest
    ScriptValueNode* head = expr->value.node;
    op = EvalScriptExpression(head, scope);
    if (op.tag == SCRIPT_TAG_BUILTIN) {
        builtin = &g_scriptBuiltins[op.i];
        fixedCount = builtin->count;
        takesRest = builtin->rest;
    } else if (op.tag == SCRIPT_TAG_HOST_FUNCTION) {
        host = (ScriptHostCall*)op.p;
        takesRest = 0;
        fixedCount = host->count;
    } else {
        function = op.rec;
        fixedCount = function->paramCount;
        takesRest = function->takesRest;
    }
    // Evaluate the fixed arguments, then gather the others into the rest list
    arg = head->next;
    paramTotal = fixedCount + (takesRest != 0);
    argCount = fixedCount;
    for (i = 0; i < fixedCount; i++) {
        value = EvalScriptExpression(arg, scope);
        args[i] = value;
        arg = arg->next;
    }
    if (takesRest) {
        ScriptValueNode* tail = 0;
        ScriptValueNode* restHead = 0;
        ScriptValueNode* m;
        for (m = arg; m; m = m->next) {
            ScriptValueNode* e = NewScriptValueNode();
            e->value = EvalScriptExpression(m, scope);
            if (tail) {
                tail->next = e;
                tail = e;
            } else {
                tail = e;
                restHead = e;
            }
            argCount++;
        }
        if (restHead) {
            SetScriptValueChain(&args[i], restHead);
        } else {
            SetScriptValueTag(&args[i], SCRIPT_TAG_EMPTY_LIST);
        }
    }
    switch (op.tag) {
    // A built-in
    case SCRIPT_TAG_BUILTIN:
        value = builtin->fn(argCount, args, scope);
        break;
    // A script function: bind each argument to its parameter (skipping the rest marker) in a new
    // scope under its defining one, then run the body there
    case SCRIPT_TAG_FUNCTION: {
        function = op.rec;
        ScriptScope* callScope = NewScriptScope();
        SetScriptScopeParent(callScope, (ScriptScope*)function->scope);
        ScriptValueNode* param = (ScriptValueNode*)function->params;
        for (i = 0; i < paramTotal; i++) {
            ScriptValue bound;
            if (SCRIPT_FORM_REST == param->value.tag) {
                param = param->next;
            }
            bound = DefineScriptVariable(callScope, param->value.i, &args[i]);
            param = param->next;
        }
        value = EvalScriptBody((ScriptValueNode*)function->body, callScope);
        break;
    }
    // A host function
    case SCRIPT_TAG_HOST_FUNCTION:
        value = host->fn(host->self, argCount, args);
        break;
    }
    return value;
}

// The script's import form: takes the entry number written after the operator, finds that script
// entry's scope in the current world (evaluating the entry first if it has not run yet) and adds it
// as another parent of the current scope. Gives back the empty result.
ScriptValue EvalScriptImportScope(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptScope* imported;
    s32 entry;

    entry = expr->value.node->next->value.i;
    imported = GetScriptEntryScope(entry, g_currentWorld);
    if (imported == 0) {
        result = EvalScriptEntry(entry, g_currentWorld);
        imported = GetScriptEntryScope(entry, g_currentWorld);
    }
    AddScriptScopeParent(scope, imported);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// The script evaluator: a constant (int, float, vector, matrix, bool, built-in, function, empty
// list...) evaluates to itself, a variable node is looked up in the scope, and a list is dispatched
// on its head's node kind to the form handlers; quote gives its operand unevaluated. Any other list
// is a call.
ScriptValue EvalScriptExpression(ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    switch (expr->value.tag) {
    case SCRIPT_TAG_EMPTY_LIST:
    case SCRIPT_TAG_INT: case SCRIPT_TAG_FLOAT: case SCRIPT_TAG_VECTOR: case SCRIPT_TAG_MATRIX:
    case SCRIPT_TAG_VECTOR4: case SCRIPT_TAG_FLOAT_PAIR: case SCRIPT_TAG_FLOAT_TRIPLE: case SCRIPT_TAG_BOOL:
    case SCRIPT_TAG_BUILTIN:
    case SCRIPT_TAG_REF: case SCRIPT_TAG_HOST_FUNCTION:
        result = expr->value;
        break;
    // A variable: the reader stores a name as a tag 0x1C node holding its key
    case SCRIPT_TAG_POINTER:
        result = EvalScriptVariable(expr, scope);
        break;
    case SCRIPT_TAG_LIST: {
        ScriptValueNode* head = expr->value.node;
        switch (head->value.tag) {
        case SCRIPT_FORM_ASSIGN: result = EvalScriptAssign(expr, scope); break;
        case SCRIPT_FORM_DEFINE: result = EvalScriptDefine(expr, scope); break;
        case SCRIPT_FORM_ASSERT: result = EvalScriptAssert(expr, scope); break;
        case SCRIPT_FORM_IF: result = EvalScriptIf(expr, scope); break;
        case SCRIPT_FORM_OR: result = EvalScriptOr(expr, scope); break;
        case SCRIPT_FORM_AND: result = EvalScriptAnd(expr, scope); break;
        case SCRIPT_FORM_COND: result = EvalScriptCond(expr, scope); break;
        case SCRIPT_FORM_CASE: result = EvalScriptCase(expr, scope); break;
        case SCRIPT_FORM_LET: result = EvalScriptLet(expr, scope); break;
        case SCRIPT_FORM_WHILE: result = EvalScriptWhile(expr, scope); break;
        case SCRIPT_FORM_SEQUENCE: result = EvalScriptSequence(expr, scope); break;
        case SCRIPT_FORM_LAMBDA: result = EvalScriptLambda(expr, scope); break;
        case SCRIPT_FORM_QUOTE: result = head->next->value; break;
        case SCRIPT_FORM_IMPORT: result = EvalScriptImportScope(expr, scope); break;
        default: result = EvalScriptCall(expr, scope); break;
        }
        break;
    }
    }
    return result;
}

// Makes parent the scope's only enclosing scope.
void SetScriptScopeParent(ScriptScope* scope, ScriptScope* parent)
{
    scope->parents[0] = parent;
    scope->count = 1;
}

// Appends parent to the scope's list of enclosing scopes.
void AddScriptScopeParent(ScriptScope* scope, ScriptScope* parent)
{
    scope->parents[scope->count++] = parent;
}

// Adds a new variable (key, a copy of value) to the front of the scope's chain and gives back the
// empty value.
ScriptValue DefineScriptVariable(ScriptScope* scope, s32 key, ScriptValue* value)
{
    ScriptValue result;
    KeyedScriptValue* variable;

    variable = NewKeyedValue();
    variable->key = key;
    variable->value = *value;
    variable->next = scope->head;
    scope->head = variable;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Stores value into the variable of that key found in the scope chain (nothing if there is none)
// and gives back the empty value.
ScriptValue AssignScriptVariable(ScriptScope* scope, s32 key, ScriptValue* value)
{
    ScriptValue result;
    ScriptValue* variable;

    variable = FindScriptVariable(scope, key, 1);
    if (variable != 0) {
        *variable = *value;
    }
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// Finds the variable of that key (in the parent scopes too when searchParents is set); copies its
// value into out (when out is not null) and gives back 1, or gives back 0 when there is none.
s32 LookupScriptVariable(ScriptScope* scope, s32 key, s32 searchParents, ScriptValue* out)
{
    ScriptValue* variable = FindScriptVariable(scope, key, searchParents);
    if (variable != 0) {
        if (out)
            *out = *variable;
        return 1;
    }
    return 0;
}

// The value stored under key in scope's own variables, or 0. With searchParents set it also
// searches the parent scopes (depth first), the scope's busy flag keeping a cycle of scopes from
// being searched twice.
ScriptValue* FindScriptVariable(ScriptScope* scope, s32 key, s32 searchParents)
{
    ScriptValue* found = 0;
    KeyedScriptValue* variable;
    s32 i;

    scope->busy = 1;
    for (variable = scope->head; variable != 0; variable = variable->next) {
        if (variable->key == key) {
            found = &variable->value;
            goto done;
        }
    }
    if (searchParents != 0) {
        for (i = 0; i < scope->count; i++) {
            ScriptScope* parent = scope->parents[i];
            if (parent->busy == 0) {
                found = FindScriptVariable(parent, key, searchParents);
                if (found != 0)
                    goto done;
            }
        }
    }
done:
    scope->busy = 0;
    return found;
}

// Copies a scope into dst: its parent list and a copy of its variables.
void CopyScriptScope(ScriptScope* src, ScriptScope* dst)
{
    dst->count = src->count;
    CopyMemory(dst->parents, src->parents, src->count * sizeof(ScriptScope*));
    if (src->head != 0) {
        KeyedScriptValue* copy = NewKeyedValue();
        CopyKeyedValueChain(src->head, copy, (s32)dst);
        dst->head = copy;
    }
}

// Takes a scope from the pool and clears it.
ScriptScope* NewScriptScope(void)
{
    ScriptScope* scope = (ScriptScope*)TakePoolEntry(&g_scopePool);
    FillMemory(scope, 0, sizeof(ScriptScope));
    return scope;
}

// The scope pool's remove callback (installed by value.cpp); it does nothing.
void ReleaseScriptScope(void)
{
}

// The collector's stacks (the global g_markStacks) need no setup: an empty constructor.
MarkStacks::MarkStacks()
{
}

// And an empty destructor.
MarkStacks::~MarkStacks()
{
}

// Empties the collector's root array and root-list array.
void ResetMarkRoots(MarkStacks* self)
{
    self->rootCount = 0;
    self->listCount = 0;
}

// Called when the script machine shuts down; does nothing.
void ShutDownMarkRoots(MarkStacks* self) {}

// Adds value to the collector's root array unless it is already there.
void AddUniqueMarkRoot(MarkStacks* self, MarkEntry* value)
{
    for (int i = 0; i < self->rootCount; i++)
        if (self->roots[i] == value)
            return;
    self->roots[self->rootCount++] = value;
}

// Adds a keyed-value list to the collector's root lists.
void AddMarkRootList(MarkStacks* self, KeyedScriptValueList* list) { self->lists[self->listCount++] = list; }

// Pushes an entry on the collector's object (scope) stack.
void PushMarkObject(MarkStacks* self, MarkEntry* value) { self->objects[self->objectCount++] = value; }

// Pops the top of the collector's object stack, or gives back null when it is empty.
MarkEntry* PopMarkObject(MarkStacks* self)
{
    if (self->objectCount > 0)
        return self->objects[--self->objectCount];
    return 0;
}

// Pushes an entry on the collector's value-chain stack.
void PushMarkChain(MarkStacks* self, MarkEntry* value) { self->chains[self->chainCount++] = value; }

// Pops the top of the collector's chain stack, or gives back null when it is empty.
MarkEntry* PopMarkChain(MarkStacks* self)
{
    if (self->chainCount > 0)
        return self->chains[--self->chainCount];
    return 0;
}

// Pushes a function record on the collector's record stack.
void PushMarkRecord(MarkStacks* self, MarkRecord* value) { self->records[self->recordCount++] = value; }

// Pops the top of the collector's record stack, or gives back null when it is empty.
MarkRecord* PopMarkRecord(MarkStacks* self)
{
    if (self->recordCount > 0)
        return self->records[--self->recordCount];
    return 0;
}

// Records the current live end of each of the five script pools (value nodes, scopes, keyed
// values, payloads, property references); a scope copy (base_object.cpp) calls it before it
// allocates.
void MarkPoolLiveEnds(MarkStacks* self)
{
    MarkPoolLiveEnd(&g_valueNodePool);
    MarkPoolLiveEnd(&g_scopePool);
    MarkPoolLiveEnd(&g_keyedValuePool);
    MarkPoolLiveEnd(&g_payloadPool);
    MarkPoolLiveEnd(&g_propertyRefPool);
}

// The mark phase of the script pool collector: pops entries off the object, record and chain mark
// stacks until all are empty and marks (MarkPoolEntryUsed) everything they reach, pushing each
// newly marked scope, value chain or function record on the matching stack so it is walked in turn.
// The three tag switches are written out in full.
void DrainMarkStacks(MarkStacks* self)
{
    MarkEntry* entry;
    MarkEntry* held;
    MarkEntry* scope;
    for (;;) {
        // A scope: its variables and what they hold, then its parent scopes
        scope = PopMarkObject(self);
        if (scope) {
            MarkEntry* variable = scope->keyedChain;
            if (variable) {
                do {
                    MarkPoolEntryUsed(variable);
                    MarkEntry* value = (MarkEntry*)&variable->payload;
                    switch (value->tag) {
                    case SCRIPT_TAG_LIST:
                        entry = value->payload;
                        if (IsPoolEntryUnmarked(entry)) {
                            MarkPoolEntryUsed(entry);
                            PushMarkChain(self, entry);
                        }
                        break;
                    case SCRIPT_TAG_FUNCTION:
                        held = value->payload;
                        if (IsPoolEntryUnmarked(held)) {
                            MarkPoolEntryUsed(held);
                            PushMarkRecord(self, (MarkRecord*)held);
                        }
                        break;
                    case SCRIPT_TAG_HOST_FUNCTION:
                        MarkPoolEntryUsed(value->payload);
                        break;
                    }
                    variable = variable->nextKeyed;
                } while (variable);
            }
            // A scope's tag word is its parent count, and its parents start at the payload word
            if (scope->tag > 0) {
                s32 i = 0;
                MarkEntry** parent = &scope->payload;
                do {
                    entry = *parent;
                    if (IsPoolEntryUnmarked(entry)) {
                        MarkPoolEntryUsed(entry);
                        PushMarkObject(self, entry);
                    }
                    i++;
                    parent++;
                } while (i < scope->tag);
            }
            continue;
        }
        // A function record: its parameter nodes, its body and its defining scope
        MarkRecord* record = PopMarkRecord(self);
        if (record) {
            entry = record->nodes;
            if (entry) {
                do {
                    MarkPoolEntryUsed(entry);
                    entry = entry->next;
                } while (entry);
            }
            entry = record->body;
            if (IsPoolEntryUnmarked(entry)) {
                MarkPoolEntryUsed(entry);
                PushMarkChain(self, entry);
            }
            scope = record->scope;
            if (IsPoolEntryUnmarked(scope)) {
                MarkPoolEntryUsed(scope);
                PushMarkObject(self, scope);
            }
            continue;
        }
        // A value chain: what the head holds, then the rest of the chain
        entry = PopMarkChain(self);
        if (!entry)
            return;
        switch (entry->tag) {
        case SCRIPT_TAG_LIST:
            held = entry->payload;
            if (IsPoolEntryUnmarked(held)) {
                MarkPoolEntryUsed(held);
                PushMarkChain(self, held);
            }
            break;
        case SCRIPT_TAG_FUNCTION:
            held = entry->payload;
            if (IsPoolEntryUnmarked(held)) {
                MarkPoolEntryUsed(held);
                PushMarkRecord(self, (MarkRecord*)held);
            }
            break;
        case SCRIPT_TAG_HOST_FUNCTION:
            MarkPoolEntryUsed(entry->payload);
            break;
        }
        entry = entry->next;
        if (entry) {
            if (IsPoolEntryUnmarked(entry)) {
                MarkPoolEntryUsed(entry);
                PushMarkChain(self, entry);
            }
        }
    }
}

// The garbage collector of the script machine's pools: clears the live marks of the five pools,
// marks and walks everything reachable from the registered roots, the root lists, and the queued
// script event handlers of the current world (DrainMarkStacks), then releases every pool entry left
// unmarked.
void CollectScriptPools(MarkStacks* self)
{
    // Clear every mark, then mark the roots, the values of the root lists and the event handlers
    // queued in the current world
    ClearPoolLiveStates(&g_valueNodePool);
    ClearPoolLiveStates(&g_scopePool);
    ClearPoolLiveStates(&g_keyedValuePool);
    ClearPoolLiveStates(&g_payloadPool);
    ClearPoolLiveStates(&g_propertyRefPool);
    s32 i = self->rootCount;
    self->objectCount = 0;
    self->chainCount = 0;
    self->recordCount = 0;
    for (i--; i >= 0; i--) {
        MarkEntry* root = self->roots[i];
        if (IsPoolEntryUnmarked(root)) {
            MarkPoolEntryUsed(root);
            PushMarkObject(self, root);
        }
    }
    s32 j = self->listCount;
    for (j--; j >= 0; j--) {
        for (KeyedScriptValue* variable = self->lists[j]->head; variable; variable = variable->next) {
            MarkPoolEntryUsed((MarkEntry*)variable);
            ScriptValue* value = &variable->value;
            switch (value->tag) {
            case SCRIPT_TAG_LIST: {
                MarkEntry* chain = (MarkEntry*)value->p;
                if (IsPoolEntryUnmarked(chain)) {
                    MarkPoolEntryUsed(chain);
                    PushMarkChain(self, chain);
                }
                break;
            }
            case SCRIPT_TAG_FUNCTION: {
                MarkEntry* record = (MarkEntry*)value->p;
                if (IsPoolEntryUnmarked(record)) {
                    MarkPoolEntryUsed(record);
                    PushMarkRecord(self, (MarkRecord*)record);
                }
                break;
            }
            case SCRIPT_TAG_HOST_FUNCTION:
                MarkPoolEntryUsed((MarkEntry*)value->p);
                break;
            }
        }
    }
    for (QueuedCall* call = (QueuedCall*)g_currentWorld->queuedCallHead; call; call = call->next) {
        if ((void*)call->fn == (void*)RunScriptEventHandler) {
            MarkEntry* handlerArgs = (MarkEntry*)call->eventArg;
            if (handlerArgs && IsPoolEntryUnmarked(handlerArgs)) {
                MarkPoolEntryUsed(handlerArgs);
                PushMarkChain(self, handlerArgs);
            }
        }
    }
    // Walk everything they reach, then free what was not marked
    DrainMarkStacks(self);
    ReleaseDeadPoolEntries(&g_valueNodePool);
    ReleaseDeadPoolEntries(&g_scopePool);
    ReleaseDeadPoolEntries(&g_keyedValuePool);
    ReleaseDeadPoolEntries(&g_payloadPool);
    ReleaseDeadPoolEntries(&g_propertyRefPool);
}
