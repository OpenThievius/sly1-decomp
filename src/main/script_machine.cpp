// SPDX-License-Identifier: CC0-1.0
// The script machine's built-in functions (the table g_scriptBuiltins, which EvalScriptCall calls through,
// lists them from AddScriptValues on), their helpers and the collector's mark stacks: one source
// file, 0x112698 to 0x11AE78 (.rodata from 0x248FE0, .data from 0x259938 to 0x25C250, no .bss).
// A built-in has ScriptBuiltinFn's signature (script_builtin.h); the evaluator (EvalScriptExpression) and the
// handlers it dispatches to take the result's place, an expression (a chain of ScriptValueNode) and
// the scope.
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
// their places; the compiler's initialiser, constructor and destructor for this file are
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

// The result of a built-in that returns its value (RetValue, defined with AppendScriptLists).
struct RetValue;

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
ScriptValue* IgnoreScriptArgument(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* IgnoreScriptArguments(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* DiscardScriptArgument(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* TestScriptWordsEqual(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* CompareScriptNumbers(ScriptValue* ret, ScriptValue* args, s32 mode);
ScriptValue* TestScriptLess(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* TestScriptLessOrEqual(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* TestScriptGreater(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* TestScriptGreaterOrEqual(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* TestScriptValuesIdentical(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* CompareScriptValues(ScriptValue* ret, ScriptValue* a, ScriptValue* b);
ScriptValue* TestScriptEqual(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* IsScriptBool(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* IsScriptNumber(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* IsScriptFloat(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* IsScriptInt(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* IsScriptPointer(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* IsScriptVector(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* IsScriptMatrix(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* IsScriptVector4(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* IsScriptFloatPair(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* IsScriptFloatTriple(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* IsScriptList(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* IsScriptEmptyList(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* IsScriptRef(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* IsScriptNullRef(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* IsScriptHostFunction(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* IsScriptFunction(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* TestScriptNearlyEqual(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* IsScriptFalse(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* PrependScriptListItem(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptListHead(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptListTail(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* SetScriptListCell(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope, s32 mode);
ScriptValue* SetScriptListHead(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* SetScriptListTail(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptListLength(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptListItem(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* TestScriptListContains(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* ReturnScriptArgument(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* MapScriptList(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* FilterScriptList(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* ForEachScriptListItem(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* EvalScriptArgument(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* MakeScriptVector(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* MakeScriptMatrix(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* SetScriptVoiceParam(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* MakeScriptVector4FromThree(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* MakeScriptFloatPair(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* MakeScriptFloatTriple(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptVectorElement(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* SetScriptRandomSeed(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptRandomFloat(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* CallScriptMathFunction(ScriptValue* ret, ScriptValue* arg, s32 index);
ScriptValue* GetScriptSquareRoot(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptSine(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptCosine(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptTangent(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptArcSine(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptArcCosine(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptArcTangent(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* WrapScriptAngle(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptAtan2(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptBallisticVelocity(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptAngleAndAxis(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* TransposeScriptMatrix(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* InvertScriptMatrix(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* TransformScriptMatrixByObject(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptMatrixTranslation(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptMatrixRotation(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptMatrixEuler(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptMatrixAxisAngle(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* MakeScriptUprightObjectMatrix(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* EvalScriptQuadratic(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* EvalScriptClampedQuadratic(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* MakeScriptVector4FromFour(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* ClampScriptToRange(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* TestScriptInsideRange(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* ConvertScriptFloatToInt(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* RoundScriptFloatUp(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* RoundScriptFloat(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* TruncateScriptFloat(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptAbsolute(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptMaximum(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptMinimum(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptRemainder(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptClock(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* ScheduleScriptCall(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* SetScriptObjectEventTimer(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* DispatchScriptObjectProperty(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope, s32 kind);
ScriptValue* AddScriptObjectProperty(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* SetScriptExtraObjectProperty(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* UpdateScriptObjectProperty(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptObjectProperty(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* FindScriptObject(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* FindScriptObjectList(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* FindScriptObjectById(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* FindScriptObjectListById(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptControlledObject(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptWorld(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptCamera(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GatherScriptObjectsById(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* FindScriptObjectsInSphere(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* CollectScriptObjectHits(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* FindScriptObjectHit(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* TransformScriptPointBetweenFrames(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* TransformScriptDirectionBetweenFrames(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* TransformScriptRotationBetweenFrames(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* StartScriptEffect(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* StopScriptEffect(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* StartScriptPadRecordPattern(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* SendScriptPointEventToWorldListener(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);

u128* CopyQuadword(u128* out, void* src);
u128* StoreQuadword(u128* out, u128 v);
u128* StoreFloatAsQuadword(u128* out, f32 f);
Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);

// The evaluator (EvalScriptExpression) and the handlers it dispatches to by the expression's kind.
ScriptValue* EvalScriptVariable(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope);
ScriptValue* EvalScriptAssign(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope);
ScriptValue* EvalScriptDefine(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope);
ScriptValue* EvalScriptAssert(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope);
ScriptValue* EvalScriptIf(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope);
ScriptValue* EvalScriptOr(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope);
ScriptValue* EvalScriptCond(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope);
ScriptValue* EvalScriptCase(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope);
ScriptValue* EvalScriptLet(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope);
ScriptValue* EvalScriptWhile(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope);
ScriptValue* EvalScriptLambda(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope);
ScriptValue* EvalScriptBody(ScriptValue* ret, ScriptValueNode* list, ScriptScope* scope);
ScriptValue* EvalScriptSequence(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope);
ScriptValue* EvalScriptCall(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope);
ScriptValue* EvalScriptImportScope(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope);
ScriptValue* EvalScriptExpression(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope);

// The scopes.
void SetScriptScopeParent(ScriptScope* scope, ScriptScope* parent);
void AddScriptScopeParent(ScriptScope* scope, ScriptScope* parent);
ScriptValue* DefineScriptVariable(ScriptValue* ret, ScriptScope* scope, s32 key, ScriptValue* value);
ScriptValue* AssignScriptVariable(ScriptValue* ret, ScriptScope* scope, s32 key, ScriptValue* value);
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
ScriptValue* AddScriptValues(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* SubtractScriptValues(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* MultiplyScriptValues(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* DivideScriptValues(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
RetValue AppendScriptLists(s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptDotProduct(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptCrossProduct(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptVectorLength(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptDistance(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptDistanceSquared(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* NormalizeScriptVector(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* ProjectScriptVector(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* RemoveScriptVectorComponent(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* InterpolateScriptRotation(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* MakeScriptDirectionMatrix(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* FindScriptObjectsInBox(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* GetScriptPointAheadOfCamera(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);
ScriptValue* SampleScriptAnimation(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope);

ScriptMathFn g_scriptMathFunctions[8] = { SquareRoot, Sine, Cosine, Tangent, Arcsine, Arccosine, Arctangent, WrapAngle };
ScriptBuiltin g_scriptBuiltins[125] = {
    { (ScriptBuiltinFn)AddScriptValues, 1, 1 },
    { (ScriptBuiltinFn)SubtractScriptValues, 1, 1 },
    { (ScriptBuiltinFn)MultiplyScriptValues, 1, 1 },
    { (ScriptBuiltinFn)DivideScriptValues, 1, 1 },
    { (ScriptBuiltinFn)IgnoreScriptArgument, 1, 0 },
    { (ScriptBuiltinFn)IgnoreScriptArguments, 0, 1 },
    { (ScriptBuiltinFn)DiscardScriptArgument, 1, 0 },
    { (ScriptBuiltinFn)TestScriptWordsEqual, 2, 0 },
    { (ScriptBuiltinFn)TestScriptLess, 2, 0 },
    { (ScriptBuiltinFn)TestScriptLessOrEqual, 2, 0 },
    { (ScriptBuiltinFn)TestScriptGreater, 2, 0 },
    { (ScriptBuiltinFn)TestScriptGreaterOrEqual, 2, 0 },
    { (ScriptBuiltinFn)TestScriptValuesIdentical, 2, 0 },
    { (ScriptBuiltinFn)TestScriptEqual, 2, 0 },
    { (ScriptBuiltinFn)IsScriptBool, 1, 0 },
    { (ScriptBuiltinFn)IsScriptNumber, 1, 0 },
    { (ScriptBuiltinFn)IsScriptInt, 1, 0 },
    { (ScriptBuiltinFn)IsScriptFloat, 1, 0 },
    { (ScriptBuiltinFn)IsScriptPointer, 1, 0 },
    { (ScriptBuiltinFn)IsScriptVector, 1, 0 },
    { (ScriptBuiltinFn)IsScriptMatrix, 1, 0 },
    { (ScriptBuiltinFn)IsScriptVector4, 1, 0 },
    { (ScriptBuiltinFn)IsScriptFloatPair, 1, 0 },
    { (ScriptBuiltinFn)IsScriptFloatTriple, 1, 0 },
    { (ScriptBuiltinFn)IsScriptList, 1, 0 },
    { (ScriptBuiltinFn)IsScriptEmptyList, 1, 0 },
    { (ScriptBuiltinFn)IsScriptRef, 1, 0 },
    { (ScriptBuiltinFn)IsScriptNullRef, 1, 0 },
    { (ScriptBuiltinFn)IsScriptHostFunction, 1, 0 },
    { (ScriptBuiltinFn)IsScriptFunction, 1, 0 },
    { (ScriptBuiltinFn)TestScriptNearlyEqual, 3, 0 },
    { (ScriptBuiltinFn)IsScriptFalse, 1, 0 },
    { (ScriptBuiltinFn)PrependScriptListItem, 2, 0 },
    { (ScriptBuiltinFn)GetScriptListHead, 1, 0 },
    { (ScriptBuiltinFn)GetScriptListTail, 1, 0 },
    { (ScriptBuiltinFn)SetScriptListHead, 2, 0 },
    { (ScriptBuiltinFn)SetScriptListTail, 2, 0 },
    { (ScriptBuiltinFn)GetScriptListLength, 1, 0 },
    { (ScriptBuiltinFn)GetScriptListItem, 2, 0 },
    { (ScriptBuiltinFn)TestScriptListContains, 2, 0 },
    { (ScriptBuiltinFn)ReturnScriptArgument, 0, 1 },
    { (ScriptBuiltinFn)AppendScriptLists, 0, 1 },
    { (ScriptBuiltinFn)MapScriptList, 2, 0 },
    { (ScriptBuiltinFn)FilterScriptList, 2, 0 },
    { (ScriptBuiltinFn)ForEachScriptListItem, 2, 0 },
    { (ScriptBuiltinFn)EvalScriptArgument, 1, 0 },
    { (ScriptBuiltinFn)MakeScriptVector, 3, 0 },
    { (ScriptBuiltinFn)MakeScriptMatrix, 0, 1 },
    { (ScriptBuiltinFn)MakeScriptVector4FromThree, 3, 0 },
    { (ScriptBuiltinFn)MakeScriptFloatPair, 2, 0 },
    { (ScriptBuiltinFn)MakeScriptFloatTriple, 3, 0 },
    { (ScriptBuiltinFn)GetScriptVectorElement, 1, 1 },
    { (ScriptBuiltinFn)SetScriptRandomSeed, 1, 0 },
    { (ScriptBuiltinFn)GetScriptRandomFloat, 2, 0 },
    { (ScriptBuiltinFn)GetScriptSquareRoot, 1, 0 },
    { (ScriptBuiltinFn)GetScriptSine, 1, 0 },
    { (ScriptBuiltinFn)GetScriptCosine, 1, 0 },
    { (ScriptBuiltinFn)GetScriptTangent, 1, 0 },
    { (ScriptBuiltinFn)GetScriptArcSine, 1, 0 },
    { (ScriptBuiltinFn)GetScriptArcCosine, 1, 0 },
    { (ScriptBuiltinFn)GetScriptArcTangent, 1, 0 },
    { (ScriptBuiltinFn)WrapScriptAngle, 1, 0 },
    { (ScriptBuiltinFn)GetScriptAtan2, 2, 0 },
    { (ScriptBuiltinFn)GetScriptDotProduct, 2, 0 },
    { (ScriptBuiltinFn)GetScriptCrossProduct, 2, 0 },
    { (ScriptBuiltinFn)GetScriptVectorLength, 1, 0 },
    { (ScriptBuiltinFn)GetScriptDistance, 1, 1 },
    { (ScriptBuiltinFn)GetScriptDistanceSquared, 1, 1 },
    { (ScriptBuiltinFn)NormalizeScriptVector, 1, 1 },
    { (ScriptBuiltinFn)ProjectScriptVector, 2, 0 },
    { (ScriptBuiltinFn)RemoveScriptVectorComponent, 2, 0 },
    { (ScriptBuiltinFn)GetScriptBallisticVelocity, 3, 1 },
    { (ScriptBuiltinFn)GetScriptAngleAndAxis, 2, 0 },
    { (ScriptBuiltinFn)TransposeScriptMatrix, 1, 0 },
    { (ScriptBuiltinFn)InvertScriptMatrix, 1, 0 },
    { (ScriptBuiltinFn)TransformScriptMatrixByObject, 2, 0 },
    { (ScriptBuiltinFn)InterpolateScriptRotation, 3, 0 },
    { (ScriptBuiltinFn)GetScriptMatrixTranslation, 1, 0 },
    { (ScriptBuiltinFn)GetScriptMatrixRotation, 1, 0 },
    { (ScriptBuiltinFn)GetScriptMatrixEuler, 1, 0 },
    { (ScriptBuiltinFn)GetScriptMatrixAxisAngle, 1, 0 },
    { (ScriptBuiltinFn)MakeScriptDirectionMatrix, 2, 1 },
    { (ScriptBuiltinFn)MakeScriptUprightObjectMatrix, 1, 0 },
    { (ScriptBuiltinFn)EvalScriptQuadratic, 2, 0 },
    { (ScriptBuiltinFn)EvalScriptClampedQuadratic, 3, 0 },
    { (ScriptBuiltinFn)MakeScriptVector4FromFour, 4, 0 },
    { (ScriptBuiltinFn)ClampScriptToRange, 2, 0 },
    { (ScriptBuiltinFn)TestScriptInsideRange, 2, 0 },
    { (ScriptBuiltinFn)ConvertScriptFloatToInt, 1, 0 },
    { (ScriptBuiltinFn)RoundScriptFloatUp, 1, 0 },
    { (ScriptBuiltinFn)RoundScriptFloat, 1, 0 },
    { (ScriptBuiltinFn)TruncateScriptFloat, 1, 0 },
    { (ScriptBuiltinFn)GetScriptAbsolute, 1, 0 },
    { (ScriptBuiltinFn)GetScriptMaximum, 1, 1 },
    { (ScriptBuiltinFn)GetScriptMinimum, 1, 1 },
    { (ScriptBuiltinFn)GetScriptRemainder, 2, 0 },
    { (ScriptBuiltinFn)GetScriptClock, 0, 0 },
    { (ScriptBuiltinFn)ScheduleScriptCall, 2, 1 },
    { (ScriptBuiltinFn)SetScriptObjectEventTimer, 2, 0 },
    { (ScriptBuiltinFn)AddScriptObjectProperty, 3, 0 },
    { (ScriptBuiltinFn)SetScriptExtraObjectProperty, 3, 0 },
    { (ScriptBuiltinFn)UpdateScriptObjectProperty, 3, 0 },
    { (ScriptBuiltinFn)GetScriptObjectProperty, 2, 0 },
    { (ScriptBuiltinFn)FindScriptObject, 2, 0 },
    { (ScriptBuiltinFn)FindScriptObjectList, 2, 0 },
    { (ScriptBuiltinFn)FindScriptObjectById, 2, 0 },
    { (ScriptBuiltinFn)FindScriptObjectListById, 2, 0 },
    { (ScriptBuiltinFn)GetScriptControlledObject, 0, 0 },
    { (ScriptBuiltinFn)GetScriptWorld, 0, 0 },
    { (ScriptBuiltinFn)GetScriptCamera, 0, 0 },
    { (ScriptBuiltinFn)GatherScriptObjectsById, 2, 0 },
    { (ScriptBuiltinFn)FindScriptObjectsInBox, 2, 0 },
    { (ScriptBuiltinFn)FindScriptObjectsInSphere, 2, 0 },
    { (ScriptBuiltinFn)CollectScriptObjectHits, 3, 0 },
    { (ScriptBuiltinFn)FindScriptObjectHit, 3, 0 },
    { (ScriptBuiltinFn)TransformScriptPointBetweenFrames, 3, 0 },
    { (ScriptBuiltinFn)TransformScriptDirectionBetweenFrames, 3, 0 },
    { (ScriptBuiltinFn)TransformScriptRotationBetweenFrames, 3, 0 },
    { (ScriptBuiltinFn)GetScriptPointAheadOfCamera, 0, 0 },
    { (ScriptBuiltinFn)StartScriptEffect, 2, 0 },
    { (ScriptBuiltinFn)StopScriptEffect, 1, 0 },
    { (ScriptBuiltinFn)StartScriptPadRecordPattern, 2, 0 },
    { (ScriptBuiltinFn)SendScriptPointEventToWorldListener, 2, 0 },
    { (ScriptBuiltinFn)SampleScriptAnimation, 7, 0 },
    { (ScriptBuiltinFn)SetScriptVoiceParam, 2, 0 }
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
ScriptValue* AddScriptValues(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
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
            if (operand->tag == SCRIPT_TAG_INT) {
                sum = sum + (f32)operand->i;
            } else {
                allInts = 0;
                sum = sum + operand->f;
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
            Vu0::Q(*sum) = Vu0::Add(Vu0::Q(*sum), Vu0::Q(*(Vec4*)operand->v));
        }
        SetScriptValueVectorA(&result, (f32*)sum);
        break;
    }
    case SCRIPT_TAG_MATRIX: {
        Mat4A* sum = (Mat4A*)AcquireMatrixPayload();
        *sum = *(Mat4A*)args[0].v;
        for (; operand != 0; operand = operand->next) {
            AddMatrixElements((f32*)sum, operand->v);
        }
        SetScriptValueMatrix(&result, (f32*)sum);
        break;
    }
    }
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script's - built-in (slot 1), AddScriptValues with subtraction: the first argument minus each
// further argument in turn, for numbers (int result only if all are ints), vectors and matrices.
ScriptValue* SubtractScriptValues(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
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
            if (operand->tag == SCRIPT_TAG_INT) {
                difference = difference - (f32)operand->i;
            } else {
                allInts = 0;
                difference = difference - operand->f;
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
            Vu0::Q(*difference) = Vu0::Sub(Vu0::Q(*difference), Vu0::Q(*(Vec4*)operand->v));
        }
        SetScriptValueVectorA(&result, (f32*)difference);
        break;
    }
    case SCRIPT_TAG_MATRIX: {
        Mat4A* difference = (Mat4A*)AcquireMatrixPayload();
        *difference = *(Mat4A*)args[0].v;
        for (; operand != 0; operand = operand->next) {
            SubtractMatrixElements((f32*)difference, operand->v);
        }
        SetScriptValueMatrix(&result, (f32*)difference);
        break;
    }
    }
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The payloads of the vector and matrix tags (GetScriptVectorElement reads them too): a 16-byte vector
// (tags 0x16, 0x18) and the four rows of the 0x40-byte block (tag 0x17), 16-aligned (a row is
// copied with lq/sq). A matrix is copy-constructed with CopyBytes (the scaled matrix
// ScaledMatrix returns: CopyBytes(&scaled, &result, 0x40) in MultiplyScriptValues and
// DivideScriptValues); it is assigned member by member (lq/sq).
struct __attribute__((aligned(16))) ScriptVectorRow {
    f32 v[4];               // 0x00
};

// Declared void here: retail's calls leave v0 free for the copy that follows (a value the call
// set would end in v0, and the next lq would take v1). Retail's CopyBytes returns a value, but
// DivideScriptValues differs in registers when it is declared so.
extern "C" void CopyBytes(void* dst, void* src, s32 n);
struct ScriptMatrixPayload {
    ScriptVectorRow row[4];      // 0x00
    ScriptMatrixPayload() {}
    ScriptMatrixPayload(const ScriptMatrixPayload& o) { CopyBytes(this, (void*)&o, sizeof(*this)); }
};

// A matrix scaled by a weight in a GPR (Vu0::ScalarInGpr), returned by value: ScaleMatrix into
// the inline's own matrix, which the return copies into the caller's with CopyBytes. Inlined, the
// call's arguments go straight into a0-a2, so retail forms the matrix's address afresh for
// ScaleMatrix and again for CopyBytes (addiu a0, sp, 0x60; addiu a1, sp, 0x60).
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
    u128 scaleValue = scaleQuad;
    u128 sourceQuad;
    CopyQuadword(&sourceQuad, source);
    StoreQuadword((u128*)vector4, ScaleQuadword(scaleValue, *&sourceQuad));
}

// The script's * built-in (slot 2): multiplies the first argument by each further one. Number times
// number is a number (an int only if all are ints); a scalar scales a vector (either vector kind), a
// matrix or a float pair, in either order; a matrix times a vector transforms it as a point (w = 1),
// and a matrix times a matrix multiplies them.
ScriptValue* MultiplyScriptValues(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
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
            switch (operand->tag) {
            case SCRIPT_TAG_FLOAT:
                isInt = 0;
                number *= operand->f;
                break;
            case SCRIPT_TAG_INT:
                number *= (f32)operand->i;
                break;
            case SCRIPT_TAG_VECTOR: {
                vector = (ScriptVectorRow*)AcquireVectorAPayload();
                tag = SCRIPT_TAG_VECTOR;
                u128 scale = Vu0::Scalar(number);
                Vu0::Q(*vector) = Vu0::MulX(Vu0::Q(*(ScriptVectorRow*)operand->v), scale);
                break;
            }
            case SCRIPT_TAG_MATRIX: {
                matrix = (ScriptMatrixPayload*)AcquireMatrixPayload();
                tag = SCRIPT_TAG_MATRIX;
                ScriptMatrixPayload scaled = ScaledMatrix((ScriptMatrixPayload*)operand->v, Vu0::ScalarInGpr(number));
                *matrix = scaled;
                break;
            }
            case SCRIPT_TAG_VECTOR4: {
                vector4 = (ScriptVectorRow*)AcquireVectorBPayload();
                tag = SCRIPT_TAG_VECTOR4;
                ScaleVector4(vector4, number, operand->v);
                break;
            }
            case SCRIPT_TAG_FLOAT_PAIR: {
                pair = (ScriptFloatPair*)AcquirePairPayload();
                tag = SCRIPT_TAG_FLOAT_PAIR;
                f32* source = operand->v;
                pair->v[0] = source[0] * number;
                pair->v[1] = source[1] * number;
                break;
            }
            }
            break;
        // A vector, scaled by a number
        case SCRIPT_TAG_VECTOR:
            switch (operand->tag) {
            case SCRIPT_TAG_INT:
                Vu0::Q(*vector) = Vu0::MulX(Vu0::Q(*vector), Vu0::Scalar((f32)operand->i));
                break;
            case SCRIPT_TAG_FLOAT:
                Vu0::Q(*vector) = Vu0::MulX(Vu0::Q(*vector), Vu0::ScalarAt(operand->f));
                break;
            }
            break;
        // A matrix: scaled by a number, transforming a vector, or times a matrix
        case SCRIPT_TAG_MATRIX:
            switch (operand->tag) {
            case SCRIPT_TAG_INT: {
                ScriptMatrixPayload scaled = ScaledMatrix(matrix, Vu0::ScalarInGpr((f32)operand->i));
                *matrix = scaled;
                break;
            }
            case SCRIPT_TAG_FLOAT: {
                ScriptMatrixPayload scaled = ScaledMatrix(matrix, Vu0::ScalarInGprAt(operand->f));
                *matrix = scaled;
                break;
            }
            case SCRIPT_TAG_VECTOR:
                vector = (ScriptVectorRow*)AcquireVectorAPayload();
                tag = SCRIPT_TAG_VECTOR;
                TransformByMatrixWithW((const Quad16*)matrix, (const Vec4*)operand->v, 1.0f, (Vec4*)vector);
                break;
            case SCRIPT_TAG_MATRIX: {
                ScriptMatrixPayload product;
                *(Mat4A*)&product = MultiplyMatrices(*(Mat4A*)matrix, *(Mat4A*)operand->v);
                *matrix = product;
                break;
            }
            }
            break;
        // A vector of the second kind, scaled by a number
        case SCRIPT_TAG_VECTOR4:
            switch (operand->tag) {
            case SCRIPT_TAG_INT:
                ScaleVector4(vector4, (f32)operand->i, vector4);
                break;
            case SCRIPT_TAG_FLOAT:
                ScaleVector4(vector4, operand->f, vector4);
                break;
            }
            break;
        // A float pair, scaled by a number
        case SCRIPT_TAG_FLOAT_PAIR:
            switch (operand->tag) {
            case SCRIPT_TAG_INT: {
                f32 scale = (f32)operand->i;
                pair->v[0] *= scale;
                pair->v[1] *= scale;
                break;
            }
            case SCRIPT_TAG_FLOAT: {
                f32 scale = operand->f;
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
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script's / built-in (slot 3): divides the first argument by each further number in turn. A
// number is divided as a float (int result only if all are ints); a vector (either kind), matrix or
// float pair is scaled by the reciprocal, so the divisor must be a number.
ScriptValue* DivideScriptValues(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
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
            switch (operand->tag) {
            case SCRIPT_TAG_FLOAT:
                isInt = 0;
                number /= operand->f;
                break;
            case SCRIPT_TAG_INT:
                number /= (f32)operand->i;
                break;
            }
            break;
        case SCRIPT_TAG_VECTOR:
            switch (operand->tag) {
            case SCRIPT_TAG_INT:
                Vu0::Q(*vector) = Vu0::MulX(Vu0::Q(*vector), Vu0::Scalar(1.0f / (f32)operand->i));
                break;
            case SCRIPT_TAG_FLOAT:
                Vu0::Q(*vector) = Vu0::MulX(Vu0::Q(*vector), Vu0::Scalar(1.0f / operand->f));
                break;
            }
            break;
        case SCRIPT_TAG_MATRIX:
            switch (operand->tag) {
            case SCRIPT_TAG_INT: {
                ScriptMatrixPayload scaled = ScaledMatrix(matrix, Vu0::ScalarInGpr(1.0f / (f32)operand->i));
                *matrix = scaled;
                break;
            }
            case SCRIPT_TAG_FLOAT: {
                ScriptMatrixPayload scaled = ScaledMatrix(matrix, Vu0::ScalarInGpr(1.0f / operand->f));
                *matrix = scaled;
                break;
            }
            }
            break;
        case SCRIPT_TAG_VECTOR4:
            switch (operand->tag) {
            case SCRIPT_TAG_INT:
                ScaleVector4(vector4, 1.0f / (f32)operand->i, vector4);
                break;
            case SCRIPT_TAG_FLOAT:
                ScaleVector4(vector4, 1.0f / operand->f, vector4);
                break;
            }
            break;
        case SCRIPT_TAG_FLOAT_PAIR:
            switch (operand->tag) {
            case SCRIPT_TAG_INT: {
                f32 reciprocal = 1.0f / (f32)operand->i;
                pair->v[0] *= reciprocal;
                pair->v[1] *= reciprocal;
                break;
            }
            case SCRIPT_TAG_FLOAT: {
                f32 reciprocal = 1.0f / operand->f;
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
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The ending of the built-ins that give back the empty value.
static inline ScriptValue* ReturnScriptNothing(ScriptValue* ret)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Built-in (slot 4) that does nothing with its one argument and gives back the empty value; the
// two functions after it are the same for other argument counts.
ScriptValue* IgnoreScriptArgument(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    return ReturnScriptNothing(ret);
}

// The same for any number of arguments (slot 5).
ScriptValue* IgnoreScriptArguments(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    return ReturnScriptNothing(ret);
}

// The same again for one argument (slot 6).
ScriptValue* DiscardScriptArgument(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    return ReturnScriptNothing(ret);
}

// Script built-in: whether the 32-bit words of two values are equal, whatever their tags.
ScriptValue* TestScriptWordsEqual(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValueBool(&result, args[0].i == args[1].i);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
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
ScriptValue* CompareScriptNumbers(ScriptValue* ret, ScriptValue* args, s32 mode)
{
    f32 operands[2];
    ScriptValue result;
    InitScriptValue(&result);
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
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in <: the first number is less than the second.
ScriptValue* TestScriptLess(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    CompareScriptNumbers(ret, args, SCRIPT_COMPARE_LESS);
    return ret;
}

// Script built-in <=: the first number is at most the second.
ScriptValue* TestScriptLessOrEqual(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    CompareScriptNumbers(ret, args, SCRIPT_COMPARE_LESS_OR_EQUAL);
    return ret;
}

// Script built-in >: the first number is greater than the second.
ScriptValue* TestScriptGreater(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    CompareScriptNumbers(ret, args, SCRIPT_COMPARE_GREATER);
    return ret;
}

// Script built-in >=: the first number is at least the second.
ScriptValue* TestScriptGreaterOrEqual(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    CompareScriptNumbers(ret, args, SCRIPT_COMPARE_GREATER_OR_EQUAL);
    return ret;
}

// Script built-in: whether two values are identical (the same object, not just equal): the tags
// must match, and then the word (for ints and the pointer-like kinds) or just the tag (for operator
// nodes and empty values) decides. Vectors, matrices and the other payload kinds are left undecided.
ScriptValue* TestScriptValuesIdentical(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 identical;
    InitScriptValue(&result);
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
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Structural equality of two script values, the body of the = built-in: values of different tags
// are never equal; ints, pointers and refs compare by their word; lists and function records
// compare element by element, recursively; a host function by its object and function pointers.
// The result is a bool value in *ret.
ScriptValue* CompareScriptValues(ScriptValue* ret, ScriptValue* a, ScriptValue* b)
{
    ScriptValue result;
    ScriptValue partEqual;
    ScriptValue rest;
    ScriptValue otherRest;
    ScriptValue restEqual;
    ScriptValue bodiesEqual;
    ScriptValue comparison;
    s32 equal;

    InitScriptValue(&result);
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
                InitScriptValue(&partEqual);
                CompareScriptValues(&rest, cellA, cellB);
                AssignScriptValue(&partEqual, &rest);
                DestroyScriptValue(&rest, 2);
                if (partEqual.i == 0) {
                    equal = 0;
                } else if (cellA->next == 0) {
                    equal = 1;
                } else {
                    InitScriptValue(&rest);
                    InitScriptValue(&otherRest);
                    SetScriptValueChain(&rest, cellA->next);
                    SetScriptValueChain(&otherRest, cellB->next);
                    CompareScriptValues(&restEqual, &rest, &otherRest);
                    AssignScriptValue(&partEqual, &restEqual);
                    DestroyScriptValue(&restEqual, 2);
                    equal = partEqual.i;
                    DestroyScriptValue(&otherRest, 2);
                    DestroyScriptValue(&rest, 2);
                }
                DestroyScriptValue(&partEqual, 2);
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
                InitScriptValue(&partEqual);
                InitScriptValue(&rest);
                InitScriptValue(&bodiesEqual);
                SetScriptValueChain(&partEqual, (ScriptValueNode*)functionA->body);
                SetScriptValueChain(&rest, (ScriptValueNode*)functionB->body);
                CompareScriptValues(&comparison, &partEqual, &rest);
                AssignScriptValue(&bodiesEqual, &comparison);
                DestroyScriptValue(&comparison, 2);
                equal = bodiesEqual.i;
                DestroyScriptValue(&bodiesEqual, 2);
                DestroyScriptValue(&rest, 2);
                DestroyScriptValue(&partEqual, 2);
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
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in =: whether two values are equal in structure (CompareScriptValues).
ScriptValue* TestScriptEqual(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    CompareScriptValues(ret, args, args + 1);
    return ret;
}

// The type tests: script built-ins giving whether their argument has a given tag.
ScriptValue* IsScriptBool(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_BOOL);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// An int or a float.
ScriptValue* IsScriptNumber(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValueBool(&result, args[0].tag >= SCRIPT_TAG_INT && args[0].tag <= SCRIPT_TAG_FLOAT);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

ScriptValue* IsScriptFloat(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_FLOAT);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

ScriptValue* IsScriptInt(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_INT);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

ScriptValue* IsScriptPointer(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_POINTER);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

ScriptValue* IsScriptVector(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_VECTOR);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

ScriptValue* IsScriptMatrix(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_MATRIX);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

ScriptValue* IsScriptVector4(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_VECTOR4);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

ScriptValue* IsScriptFloatPair(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_FLOAT_PAIR);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

ScriptValue* IsScriptFloatTriple(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_FLOAT_TRIPLE);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// A list: a chain of cells, or the empty list.
ScriptValue* IsScriptList(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    s32 tag = args[0].tag;
    SetScriptValueBool(&result, tag == SCRIPT_TAG_LIST || tag == SCRIPT_TAG_EMPTY_LIST);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

ScriptValue* IsScriptEmptyList(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_EMPTY_LIST);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

ScriptValue* IsScriptRef(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_REF);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// A reference that is null.
ScriptValue* IsScriptNullRef(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    s32 isNull = 0;
    if (args[0].tag == SCRIPT_TAG_REF) {
        isNull = args[0].p == 0;
    }
    SetScriptValueBool(&result, isNull);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

ScriptValue* IsScriptHostFunction(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_HOST_FUNCTION);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// A function the script defined or a built-in.
ScriptValue* IsScriptFunction(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    s32 tag = args[0].tag;
    SetScriptValueBool(&result, tag == SCRIPT_TAG_FUNCTION || tag == SCRIPT_TAG_BUILTIN);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: whether two numbers (ints or floats) are within the third one of each other.
ScriptValue* TestScriptNearlyEqual(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32 numbers[3]; // a, b, tolerance
    InitScriptValue(&result);
    for (s32 i = 0; i < 3; i++) {
        if (args[i].tag == SCRIPT_TAG_INT) {
            numbers[i] = (f32)args[i].i;
        } else {
            numbers[i] = args[i].f;
        }
    }
    s32 nearlyEqual = AreFloatsNearlyEqual(numbers[0], numbers[1], numbers[2]);
    SetScriptValueBool(&result, nearlyEqual);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: whether the value is the bool false.
ScriptValue* IsScriptFalse(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    s32 isFalse = 0;
    if (args[0].tag == SCRIPT_TAG_BOOL) {
        isFalse = args[0].i == 0;
    }
    SetScriptValueBool(&result, isFalse);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in (cons): a new list cell holding args[0] in front of the list args[1] (the empty
// list gives a one-item list).
ScriptValue* PrependScriptListItem(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    ScriptValueNode* cell = NewScriptValueNode();
    AssignScriptValue(cell, &args[0]);
    ScriptValue* list = &args[1];
    s32 listTag = list->tag;
    if (listTag == SCRIPT_TAG_EMPTY_LIST) {
        cell->next = 0;
    } else if (listTag == SCRIPT_TAG_LIST) {
        cell->next = list->node;
    }
    SetScriptValueChain(&result, cell);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the first item of a list.
ScriptValue* GetScriptListHead(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    AssignScriptValue(&result, args[0].node);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the list without its first cell (the empty list when there is none).
ScriptValue* GetScriptListTail(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    ScriptValueNode* tail = args[0].node->next;
    if (tail != 0) {
        SetScriptValueChain(&result, tail);
    } else {
        SetScriptValueTag(&result, SCRIPT_TAG_EMPTY_LIST);
    }
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Which part of a list cell SetScriptListCell replaces.
enum ScriptListCellPart {
    SCRIPT_LIST_CELL_HEAD = 0x23,
    SCRIPT_LIST_CELL_TAIL = 0x24
};

// The body of SetScriptListHead and SetScriptListTail: replaces the item of the list cell args[0]
// with args[1] (SCRIPT_LIST_CELL_HEAD), or the cell's tail with the list args[1], ending the list
// when args[1] is not a chain (SCRIPT_LIST_CELL_TAIL). Gives back the empty value.
ScriptValue* SetScriptListCell(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope, s32 part)
{
    ScriptValue result;
    ScriptValueNode* cell;
    InitScriptValue(&result);
    cell = args[0].node;
    if (part == SCRIPT_LIST_CELL_HEAD) {
        AssignScriptValue(cell, &args[1]);
    } else {
        if (args[1].tag == SCRIPT_TAG_LIST) {
            cell->next = args[1].node;
        } else {
            cell->next = 0;
        }
    }
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: replaces a list cell's item (SetScriptListCell's head mode).
ScriptValue* SetScriptListHead(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    SetScriptListCell(ret, count, args, scope, SCRIPT_LIST_CELL_HEAD);
    return ret;
}

// Script built-in: replaces a list cell's tail (SetScriptListCell's tail mode).
ScriptValue* SetScriptListTail(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    SetScriptListCell(ret, count, args, scope, SCRIPT_LIST_CELL_TAIL);
    return ret;
}

// Script built-in: the number of cells in a list (0 for an empty list or anything else).
ScriptValue* GetScriptListLength(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    s32 length = 0;
    if (args->tag == SCRIPT_TAG_LIST && args->node) {
        ScriptValueNode* node = args->node;
        do {
            node = node->next;
            length++;
        } while (node);
    }
    SetScriptValueInt(&result, length);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the item at index args[1] of the list args[0], or the empty value when the
// list is shorter or the argument is not a list.
ScriptValue* GetScriptListItem(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValueTag(&result, SCRIPT_TAG_EMPTY_LIST);
    if (args->tag == SCRIPT_TAG_LIST) {
        ScriptValueNode* node = args->node;
        ScriptValue* wanted = &args[1];
        s32 index = 0;
        while (node != 0) {
            if (index == wanted->i) {
                AssignScriptValue(&result, node);
                break;
            }
            node = node->next;
            index++;
        }
    }
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script's list-membership built-in: gives true if the list in args[1] has an element equal
// (TestScriptEqual, so the structural comparison) to args[0], false otherwise or when args[1] is
// not a list.
ScriptValue* TestScriptListContains(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue found;
    ScriptValue equal;
    ScriptValue pair[2]; // TestScriptEqual's two arguments: the wanted value and the element
    ScriptValue equalResult;
    s32 left;
    ScriptValueNode* cell;

    InitScriptValue(&found);
    InitScriptValue(&equal);
    // Construct the array as GCC does (a count-down loop), destroyed in reverse below
    ScriptValue* slot = pair;
    left = 1;
    do {
        InitScriptValue(slot);
        left--;
        slot++;
    } while (left != -1);
    SetScriptValueBool(&found, 0);
    if (args[1].tag == SCRIPT_TAG_LIST) {
        AssignScriptValue(pair, args);
        cell = args[1].node;
        while (cell != 0) {
            AssignScriptValue(&pair[1], cell);
            TestScriptEqual(&equalResult, 2, pair, scope);
            AssignScriptValue(&equal, &equalResult);
            DestroyScriptValue(&equalResult, 2);
            if (equal.tag == SCRIPT_TAG_BOOL) {
                if (equal.i != 0) {
                    SetScriptValueBool(&found, 1);
                    break;
                }
            }
            cell = cell->next;
        }
    }
    CopyConstructScriptValue(ret, &found);
    slot = pair + 2;
    if (pair != slot) {
        do {
            slot--;
            DestroyScriptValue(slot, 0);
        } while (pair != slot);
    }
    DestroyScriptValue(&equal, 2);
    DestroyScriptValue(&found, 2);
    return ret;
}

// Script built-in: gives back its argument unchanged.
ScriptValue* ReturnScriptArgument(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    CopyConstructScriptValue(ret, args);
    return ret;
}

// AppendScriptLists, SearchScriptObjectHits and EvalScriptAnd give their value back as a class
// (the result's place is GCC's hidden first argument), and their early return keeps its own copy
// and destruction only so: written with the plain value and explicit calls, GCC cross-jumps that
// return into the last one. MakeScriptRefList gives its list back the same way. The table
// g_scriptBuiltins holds AppendScriptLists as a built-in, and the evaluator calls EvalScriptAnd
// with its own temporary as the result's place.
// The convention the functions returning RetValue rely on (MIPS, GCC 2.95): a function that gives
// back a class with a constructor and destructor gets the place of the result as a hidden first
// argument (a0), so its declared parameters sit one register later, and it returns that same
// address in v0. Retail's callers and the built-in table g_scriptBuiltins call these functions as
// plain functions of (result, declared parameters...): the evaluator casts EvalScriptAnd to
// ScriptValue* (*)(ScriptValue*, ScriptValueNode*, ScriptScope*) and gives its own temporary as the
// place. The casts are therefore exact for this target and are kept; the place is a 32-bit
// pointer in the same register as any other argument, but the layout would differ on another ABI.
struct RetValue : ScriptValue {
    RetValue() { InitScriptValue(this); }
    RetValue(const RetValue& o) { CopyConstructScriptValue(this, &o); }
    ~RetValue() { DestroyScriptValue(this, 2); }
};

// The script's append built-in: concatenates the lists in the rest argument into one list. Every
// list but the last is copied, the last is shared, not copied. Non-list arguments are skipped, and
// no list at all gives the empty list.
RetValue AppendScriptLists(s32 count, ScriptValue* args, ScriptScope* scope)
{
    RetValue result;
    if (args->tag == SCRIPT_TAG_EMPTY_LIST) {
        return *(RetValue*)args;
    }
    // Chain the lists one after another: copies of all but the last, which is shared
    ScriptValueNode* argument = args->node;
    ScriptValueNode* head = 0;
    ScriptValueNode* last;
    while (argument != 0) {
        if (argument->tag == SCRIPT_TAG_LIST) {
            ScriptValueNode* cells;
            if (argument->next != 0) {
                cells = NewScriptValueNode();
                CopyScriptValueChain(argument->node, cells, 0);
            } else {
                cells = argument->node;
            }
            if (head == 0) {
                head = NewScriptValueNode();
                SetScriptValueChain(head, cells);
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
        SetScriptValueChain(&result, head->node);
    } else {
        result.tag = SCRIPT_TAG_EMPTY_LIST;
    }
    return result;
}

// The node kind of the quote form: EvalScriptExpression gives the node after it back unevaluated.
#define SCRIPT_FORM_QUOTE 0x11

// The map, filter and for-each built-ins evaluate the expression ((quote function) (quote element))
// once per list element, built in five nodes on the stack: call[0] is the expression, call[1] and
// call[2] its two cells, call[3] and call[4] the quote forms in front of the two slots (written
// out in each function: as a shared inline function GCC allocates the registers differently).

// The script's map built-in: calls the function args[0] on each element of the list args[1] and
// gives back the list of the results. It builds a small call expression (the function applied to
// one argument slot) and evaluates it with EvalScriptExpression once per element; an empty list
// comes back empty.
ScriptValue* MapScriptList(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode call[5];
    ScriptValueNode* node;
    InitScriptValue(&result);
    node = call;
    for (s32 left = 4; left != -1; left--) {
        InitScriptValue(node);
        node->tag = SCRIPT_TAG_UNSET;
        node++;
    }
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        AssignScriptValue(&result, &args[1]);
    } else {
        // A call expression whose two slots hold the function and the current element
        ScriptValueNode* results = NewScriptValueNode();
        ScriptValueNode* slots[2];
        ScriptValueNode* last;
        results->tag = SCRIPT_TAG_LIST;
        for (u32 i = 0; i < 2; i++) {
            slots[i] = NewScriptValueNode();
        }
        SetScriptValueChain(&call[0], &call[1]);
        call[0].next = 0;
        SetScriptValueChain(&call[1], &call[3]);
        call[1].next = &call[2];
        SetScriptValueChain(&call[2], &call[4]);
        call[2].next = 0;
        call[3].tag = SCRIPT_FORM_QUOTE;
        call[3].next = slots[0];
        AssignScriptValue(slots[0], args);
        call[4].tag = SCRIPT_FORM_QUOTE;
        call[4].next = slots[1];
        // Evaluate it for each element, collecting the results in order
        ScriptValue* list = &args[1];
        for (ScriptValueNode* element = list->node; element != 0; element = element->next) {
            ScriptValueNode* cell = NewScriptValueNode();
            ScriptValue value;
            AssignScriptValue(slots[1], element);
            EvalScriptExpression(&value, &call[0], scope);
            AssignScriptValue(cell, &value);
            DestroyScriptValue(&value, 2);
            if (results->node == 0) {
                SetScriptValueChain(results, cell);
            } else {
                last->next = cell;
            }
            last = cell;
        }
        SetScriptValueChain(&result, results->node);
    }
    CopyConstructScriptValue(ret, &result);
    ScriptValueNode* end = call + 5;
    while (call != end) {
        end--;
        DestroyScriptValue(end, 2);
    }
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script's filter built-in: calls the function args[0] on each element of the list args[1] and
// keeps the elements for which it gave true (a bool value that is non-zero). The result is the new
// list, or the empty list when none passed.
ScriptValue* FilterScriptList(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode call[5];
    ScriptValueNode* node;
    ScriptValueNode* slots[2];
    ScriptValue answer;
    InitScriptValue(&result);
    node = call;
    for (s32 left = 4; left != -1; left--) {
        InitScriptValue(node);
        node->tag = SCRIPT_TAG_UNSET;
        node++;
    }
    InitScriptValue(&answer);
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        AssignScriptValue(&result, &args[1]);
    } else {
        ScriptValueNode* kept = 0;
        ScriptValueNode* last;
        // A call expression whose two slots hold the function and the current element
        for (u32 i = 0; i < 2; i++) {
            slots[i] = NewScriptValueNode();
        }
        SetScriptValueChain(&call[0], &call[1]);
        call[0].next = 0;
        SetScriptValueChain(&call[1], &call[3]);
        call[1].next = &call[2];
        SetScriptValueChain(&call[2], &call[4]);
        call[2].next = 0;
        call[3].tag = SCRIPT_FORM_QUOTE;
        call[3].next = slots[0];
        AssignScriptValue(slots[0], args);
        call[4].tag = SCRIPT_FORM_QUOTE;
        call[4].next = slots[1];
        // Evaluate it for each element, keeping those it answers true for
        ScriptValue* list = &args[1];
        for (ScriptValueNode* element = list->node; element != 0; element = element->next) {
            ScriptValue value;
            AssignScriptValue(slots[1], element);
            EvalScriptExpression(&value, &call[0], scope);
            AssignScriptValue(&answer, &value);
            DestroyScriptValue(&value, 2);
            if (answer.tag == SCRIPT_TAG_BOOL && answer.i != 0) {
                ScriptValueNode* cell = NewScriptValueNode();
                AssignScriptValue(cell, element);
                if (kept == 0) {
                    kept = NewScriptValueNode();
                    SetScriptValueChain(kept, cell);
                } else {
                    last->next = cell;
                }
                last = cell;
            }
        }
        if (kept != 0) {
            SetScriptValueChain(&result, kept->node);
        } else {
            result.tag = SCRIPT_TAG_EMPTY_LIST;
        }
    }
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&answer, 2);
    ScriptValueNode* end = call + 5;
    while (call != end) {
        end--;
        DestroyScriptValue(end, 2);
    }
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script's for-each built-in: calls the function args[0] on each element of the list args[1]
// for its side effects, then gives back nothing. Like MapScriptList it evaluates a small call
// expression once per element.
ScriptValue* ForEachScriptListItem(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValueNode call[5];
    ScriptValueNode* node;
    InitScriptValue(&result);
    node = call;
    for (s32 left = 4; left != -1; left--) {
        InitScriptValue(node);
        node->tag = SCRIPT_TAG_UNSET;
        node++;
    }
    if (args[1].tag == SCRIPT_TAG_LIST) {
        ScriptValueNode* slots[2];
        // A call expression whose two slots hold the function and the current element
        for (u32 i = 0; i < 2; i++) {
            slots[i] = NewScriptValueNode();
        }
        SetScriptValueChain(&call[0], &call[1]);
        call[0].next = 0;
        SetScriptValueChain(&call[1], &call[3]);
        call[1].next = &call[2];
        SetScriptValueChain(&call[2], &call[4]);
        call[2].next = 0;
        call[3].tag = SCRIPT_FORM_QUOTE;
        call[3].next = slots[0];
        AssignScriptValue(slots[0], args);
        call[4].tag = SCRIPT_FORM_QUOTE;
        call[4].next = slots[1];
        // Evaluate it for each element
        ScriptValue* list = &args[1];
        for (ScriptValueNode* element = list->node; element != 0; element = element->next) {
            ScriptValue value;
            AssignScriptValue(slots[1], element);
            EvalScriptExpression(&value, &call[0], scope);
            AssignScriptValue(&result, &value);
            DestroyScriptValue(&value, 2);
        }
    }
    result.tag = SCRIPT_TAG_NOTHING;
    CopyConstructScriptValue(ret, &result);
    ScriptValueNode* end = call + 5;
    while (call != end) {
        end--;
        DestroyScriptValue(end, 2);
    }
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: evaluates its argument value as an expression in the calling scope and gives
// back the result.
ScriptValue* EvalScriptArgument(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue value;
    InitScriptValue(&result);
    ScriptValueNode* expression = NewScriptValueNode();
    AssignScriptValue(expression, args);
    EvalScriptExpression(&value, expression, scope);
    AssignScriptValue(&result, &value);
    DestroyScriptValue(&value, 2);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: builds a vector value from the first three arguments, each converted to a
// float.
ScriptValue* MakeScriptVector(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue component;
    s32 left = 2;
    InitScriptValue(&result);
    ScriptValue* argument = args;
    f32* vector = AcquireVectorAPayload();
    f32* out = vector;
    do {
        ConvertScriptValueToFloat(&component, argument);
        argument++;
        AssignScriptValue(&result, &component);
        left--;
        DestroyScriptValue(&component, 2);
        *out = result.f;
        out++;
    } while (left >= 0);
    SetScriptValueVectorA(&result, vector);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script's matrix constructor: with 3 or 4 arguments they are row vectors copied in (the rest
// is the identity); with 9 or 16 numbers they fill a 3x3 or 4x4 block row by row, a 3x3 over the
// identity. The result is a new matrix value.
ScriptValue* MakeScriptMatrix(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result, number;
    InitScriptValue(&result);
    MatrixRow* rows = (MatrixRow*)AcquireMatrixPayload();
    ScriptValueNode* argument = args->node;
    switch (count) {
    // Three or four row vectors over the identity
    case 3:
    case 4: {
        ResetMatrixHomogeneous((HomogeneousMatrix*)rows);
        for (s32 row = 0; row < count; row++) {
            rows[row] = *(MatrixRow*)argument->v;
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
                ConvertScriptValueToFloat(&number, argument);
                AssignScriptValue(&result, &number);
                DestroyScriptValue(&number, 2);
                rows[row].f[column] = result.f;
                argument = argument->next;
            }
        }
        break;
    }
    }
    SetScriptValueMatrix(&result, (f32*)rows);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: sets the cached voice parameter args[0] to args[1] (SetCachedVoiceParam).
ScriptValue* SetScriptVoiceParam(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetCachedVoiceParam(args[0].i, args[1].i);
    InitScriptValue(&result);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: builds a four-float vector value from three float arguments.
ScriptValue* MakeScriptVector4FromThree(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue component;
    f32* vector;
    f32* out;
    s32 left = 2;
    InitScriptValue(&result);
    ScriptValue* argument = args;
    vector = AcquireVectorBPayload();
    out = vector;
    do {
        ConvertScriptValueToFloat(&component, argument);
        argument++;
        AssignScriptValue(&result, &component);
        left--;
        DestroyScriptValue(&component, 2);
        *out++ = result.f;
    } while (left >= 0);
    SetScriptValueVectorB(&result, vector);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: builds a float pair value from its two arguments, each converted to a float.
ScriptValue* MakeScriptFloatPair(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue component;
    f32* pair;
    InitScriptValue(&result);
    pair = AcquirePairPayload();
    ConvertScriptValueToFloat(&component, args);
    AssignScriptValue(&result, &component);
    DestroyScriptValue(&component, 2);
    pair[0] = result.f;
    ConvertScriptValueToFloat(&component, args + 1);
    AssignScriptValue(&result, &component);
    DestroyScriptValue(&component, 2);
    pair[1] = result.f;
    SetScriptValuePair(&result, pair);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script's constructor for a float triple value: converts the three arguments to floats and
// stores them in a new pooled payload.
ScriptValue* MakeScriptFloatTriple(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue component;
    InitScriptValue(&result);
    f32* triple = AcquireTriplePayload();
    ConvertScriptValueToFloat(&component, args);
    AssignScriptValue(&result, &component);
    DestroyScriptValue(&component, 2);
    triple[0] = result.f;
    ConvertScriptValueToFloat(&component, args + 1);
    AssignScriptValue(&result, &component);
    DestroyScriptValue(&component, 2);
    triple[1] = result.f;
    ConvertScriptValueToFloat(&component, args + 2);
    AssignScriptValue(&result, &component);
    DestroyScriptValue(&component, 2);
    triple[2] = result.f;
    SetScriptValueTriple(&result, triple);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script's element accessor: takes a component of a vector, a four-float vector, a float pair
// or a float triple by index, or, for a matrix, gives the row as a vector (two arguments) or one
// element of the row (three arguments).
ScriptValue* GetScriptVectorElement(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    ScriptValueNode* indexNode = args[1].node;
    switch (args[0].tag) {
    case SCRIPT_TAG_VECTOR:
        SetScriptValueFloat(&result, ((ScriptVectorRow*)args[0].v)->v[indexNode->i]);
        break;
    case SCRIPT_TAG_MATRIX: {
        s32 row = indexNode->i;
        ScriptVectorRow* vector;
        if (count == 2) {
            vector = (ScriptVectorRow*)AcquireVectorAPayload();
            *vector = ((ScriptVectorRow*)args[0].v)[row];
            SetScriptValueVectorA(&result, (f32*)vector);
        } else {
            indexNode = indexNode->next;
            vector = &((ScriptMatrixPayload*)args[0].v)->row[row];
            SetScriptValueFloat(&result, vector->v[indexNode->i]);
        }
        break;
    }
    case SCRIPT_TAG_VECTOR4:
        SetScriptValueFloat(&result, ((ScriptVectorRow*)args[0].v)->v[indexNode->i]);
        break;
    case SCRIPT_TAG_FLOAT_PAIR:
        SetScriptValueFloat(&result, indexNode->i == 0 ? args[0].v[0] : args[0].v[1]);
        break;
    case SCRIPT_TAG_FLOAT_TRIPLE:
        switch (indexNode->i) {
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
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: seeds the random number generator with an int or a float argument.
ScriptValue* SetScriptRandomSeed(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    if (args->tag == SCRIPT_TAG_INT) {
        SeedRandom(args->i);
    } else {
        SeedRandom((s32)args->f);
    }
    result.tag = SCRIPT_TAG_NOTHING;
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: a random float between its two arguments (ints or floats).
ScriptValue* GetScriptRandomFloat(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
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
    f32 random = RandomFloatInRange(low, high);
    SetScriptValueFloat(&result, random);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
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
ScriptValue* CallScriptMathFunction(ScriptValue* ret, ScriptValue* arg, s32 function)
{
    ScriptValue result;
    InitScriptValue(&result);
    f32 number;
    if (arg->tag == SCRIPT_TAG_FLOAT) {
        number = arg->f;
    } else {
        number = (f32)arg->i;
    }
    f32 value = g_scriptMathFunctions[function](number);
    SetScriptValueFloat(&result, value);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the square root of a number.
ScriptValue* GetScriptSquareRoot(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    CallScriptMathFunction(ret, args, SCRIPT_MATH_SQUARE_ROOT);
    return ret;
}

// Script built-in: the sine of a number.
ScriptValue* GetScriptSine(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    CallScriptMathFunction(ret, args, SCRIPT_MATH_SINE);
    return ret;
}

// Script built-in: the cosine of a number.
ScriptValue* GetScriptCosine(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    CallScriptMathFunction(ret, args, SCRIPT_MATH_COSINE);
    return ret;
}

// Script built-in: the tangent of a number.
ScriptValue* GetScriptTangent(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    CallScriptMathFunction(ret, args, SCRIPT_MATH_TANGENT);
    return ret;
}

// Script built-in: the arcsine of a number.
ScriptValue* GetScriptArcSine(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    CallScriptMathFunction(ret, args, SCRIPT_MATH_ARCSINE);
    return ret;
}

// Script built-in: the arccosine of a number.
ScriptValue* GetScriptArcCosine(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    CallScriptMathFunction(ret, args, SCRIPT_MATH_ARCCOSINE);
    return ret;
}

// Script built-in: the arctangent of a number.
ScriptValue* GetScriptArcTangent(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    CallScriptMathFunction(ret, args, SCRIPT_MATH_ARCTANGENT);
    return ret;
}

// Script built-in: wraps an angle into range.
ScriptValue* WrapScriptAngle(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    CallScriptMathFunction(ret, args, SCRIPT_MATH_WRAP_ANGLE);
    return ret;
}

// Script built-in: the arctangent of the ratio of its two arguments (ints or floats), using both
// signs as atan2 does.
ScriptValue* GetScriptAtan2(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32 xy[2];
    InitScriptValue(&result);
    f32* out = xy;
    for (s32 left = 1; left >= 0; left--, args++) {
        if (args->tag == SCRIPT_TAG_FLOAT) {
            *out = args->f;
        } else {
            *out = (f32)args->i;
        }
        out++;
    }
    f32 angle = ArctangentOfRatio(xy[0], xy[1]);
    SetScriptValueFloat(&result, angle);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the dot product of two vectors.
ScriptValue* GetScriptDotProduct(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValueFloat(&result, Vu0::ToFloat(Vu0::Dot(Vu0::Q(*(Vec4*)args[0].v), Vu0::Q(*(Vec4*)args[1].v))));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the cross product of two vectors.
ScriptValue* GetScriptCrossProduct(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    f32* product = AcquireVectorAPayload();
    Vu0::Q(*product) = Vu0::Cross(Vu0::Q(*args[0].v), Vu0::Q(*args[1].v));
    SetScriptValueVectorA(&result, product);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the length of a vector.
ScriptValue* GetScriptVectorLength(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValueFloat(&result, Vu0::ToFloat(Vu0::Length(Vu0::Q(*args->v))));
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script's distance built-in: the length of args[0] minus the optional second vector in
// args[1], which defaults to the zero vector (g_zeroVector), so with one argument it is the vector's
// distance from the origin.
ScriptValue* GetScriptDistance(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        SetScriptValueFloat(&result, Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(*(Vec4*)args[0].v), Vu0::Q(g_zeroVector)))));
    } else {
        SetScriptValueFloat(&result, Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(*(Vec4*)args[0].v), Vu0::Q(*(Vec4*)args[1].node->v)))));
    }
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Like GetScriptDistance but gives the squared distance (a dot product of the difference with
// itself), which avoids the square root; the second vector is optional and defaults to the zero
// vector.
ScriptValue* GetScriptDistanceSquared(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        u128 difference = Vu0::Sub(Vu0::Q(*(Vec4*)args[0].v), Vu0::Q(g_zeroVector));
        SetScriptValueFloat(&result, Vu0::ToFloat(Vu0::Dot(difference, difference)));
    } else {
        u128 difference = Vu0::Sub(Vu0::Q(*(Vec4*)args[0].v), Vu0::Q(*(Vec4*)args[1].node->v));
        SetScriptValueFloat(&result, Vu0::ToFloat(Vu0::Dot(difference, difference)));
    }
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Shorter vectors than this have no usable direction for NormalizeScriptVector.
#define SCRIPT_NORMALIZE_MIN_LENGTH 0.0001f

// The script's normalise built-in: args[0] divided by its length. When the length is under
// SCRIPT_NORMALIZE_MIN_LENGTH it gives back the fallback instead: the optional second argument,
// or the zero vector (g_zeroVector) when there is none.
ScriptValue* NormalizeScriptVector(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    Vec4* out = (Vec4*)AcquireVectorAPayload();
    u128 vector = Vu0::Q(*(Vec4*)args[0].v);
    Vu0::Q(*out) = vector;
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        Vec4* fallback = (Vec4*)&g_zeroVector;
        u128 length = Vu0::Length(vector);
        if (Vu0::ToFloatMoved(length) < SCRIPT_NORMALIZE_MIN_LENGTH) {
            *out = *fallback;
        } else {
            Vu0::Q(*out) = Vu0::DivX(vector, length);
        }
    } else {
        Vec4* fallback = (Vec4*)args[1].node->v;
        u128 length = Vu0::Length(vector);
        if (Vu0::ToFloatMoved(length) < SCRIPT_NORMALIZE_MIN_LENGTH) {
            *out = *fallback;
        } else {
            Vu0::Q(*out) = Vu0::DivX(vector, length);
        }
    }
    SetScriptValueVectorA(&result, (f32*)out);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the projection of args[0] onto args[1] (the dot product times args[1]).
ScriptValue* ProjectScriptVector(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    f32* projection = AcquireVectorAPayload();
    u128 vector = Vu0::Q(*(Vec4*)args[0].v);
    u128 onto = Vu0::Q(*(Vec4*)args[1].v);
    Vu0::Q(*(Vec4*)projection) = Vu0::MulX(onto, Vu0::Dot(vector, onto));
    SetScriptValueVectorA(&result, projection);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: args[0] minus its projection onto args[1], that is the part of the first
// vector perpendicular to the second.
ScriptValue* RemoveScriptVectorComponent(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    f32* rest = AcquireVectorAPayload();
    u128 vector = Vu0::Q(*(Vec4*)args[0].v);
    u128 axis = Vu0::Q(*(Vec4*)args[1].v);
    Vu0::Q(*(Vec4*)rest) = Vu0::Sub(vector, Vu0::MulX(axis, Vu0::Dot(vector, axis)));
    SetScriptValueVectorA(&result, rest);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script's launch-velocity built-in: gives the velocity vector that carries a projectile from
// the point args[0] to the point args[1] at the launch angle args[2], through
// ComputeBallisticLaunchVelocity. The optional fourth argument is a pointer passed through as that
// function's object (null when absent).
ScriptValue* GetScriptBallisticVelocity(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue angle;
    InitScriptValue(&result);
    f32* velocity = AcquireVectorAPayload();
    void* object;
    if (args[3].tag == SCRIPT_TAG_EMPTY_LIST) {
        object = 0;
    } else {
        object = args[3].node->p;
    }
    void* start = args[0].p;
    void* target = args[1].p;
    ConvertScriptValueToFloat(&angle, &args[2]);
    ComputeBallisticLaunchVelocity(angle.f, (Vec4*)start, (Vec4*)target, (Vec4*)velocity, (u8*)object);
    DestroyScriptValue(&angle, 2);
    SetScriptValueVectorA(&result, velocity);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the angle between two vectors and the axis they turn about, as a two-node
// list (angle first, axis second).
ScriptValue* GetScriptAngleAndAxis(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    ScriptValueNode* angleCell = NewScriptValueNode();
    ScriptValueNode* axisCell = NewScriptValueNode();
    angleCell->next = axisCell;
    f32* axis = AcquireVectorAPayload();
    SetScriptValueVectorA(axisCell, axis);
    f32 angle = ComputeAngleBetweenVectors((Vec4*)args[0].p, (Vec4*)args[1].p, (Vec4*)axis);
    SetScriptValueFloat(angleCell, angle);
    SetScriptValueChain(&result, angleCell);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the transpose of a matrix.
ScriptValue* TransposeScriptMatrix(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    f32* matrix = AcquireMatrixPayload();
    CopyTransposedMatrix((Quad16*)args[0].p, (Quad16*)matrix);
    SetScriptValueMatrix(&result, matrix);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the inverse of a 4x4 matrix.
ScriptValue* InvertScriptMatrix(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    f32* matrix = AcquireMatrixPayload();
    InvertMatrix4x4(args[0].p, matrix);
    SetScriptValueMatrix(&result, matrix);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the matrix args[0] transformed by an object (args[1]), as a new matrix.
ScriptValue* TransformScriptMatrixByObject(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    f32* matrix = AcquireMatrixPayload();
    TransformMatrixByObject((u8*)args[0].p, args[1].p, (Quad16*)matrix);
    SetScriptValueMatrix(&result, matrix);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script's rotation-blend built-in: takes the rotation between the matrices args[0] and args[1]
// as an axis and an angle, scales the angle by the weight args[2] and applies that partial rotation
// to args[0]'s three rows. The result is a matrix with the translation cleared.
ScriptValue* InterpolateScriptRotation(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Mat3 delta;
    Vec4 axis;
    Mat3 rotated;
    Mat3 rotatedCopy; // written alongside rotated but never read, as retail's stores show
    f32 angle;
    InitScriptValue(&result);
    f32* matrix = AcquireMatrixPayload();
    MultiplyMatrices3x3((Mat3*)args[0].p, (Mat3*)args[1].p, &delta);
    MatrixToAxisAngle(&delta, &angle, (Vec4*)&axis);
    BuildAxisAngleMatrix(&axis, angle * args[2].f, &delta);
    const Mat3* from = (const Mat3*)args[0].p;
    u128 row0 = Vu0::Q(from->r[0]);
    Vu0::Q(rotatedCopy.r[0]) = Vu0::Q(rotated.r[0]) = Vu0::RotateUntied(delta, row0);
    Vu0::Q(rotatedCopy.r[1]) = Vu0::Q(rotated.r[1]) = Vu0::RotateUntied(delta, Vu0::Q(from->r[1]));
    Vu0::Q(rotatedCopy.r[2]) = Vu0::Q(rotated.r[2]) = Vu0::RotateUntied(delta, Vu0::Q(from->r[2]));
    *(Mat3*)matrix = rotated;
    ResetMatrixHomogeneous((HomogeneousMatrix*)matrix);
    SetScriptValueMatrix(&result, matrix);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the translation (the fourth row) of a matrix, as a vector.
ScriptValue* GetScriptMatrixTranslation(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    f32* translation = AcquireVectorAPayload();
    *(Quad16*)translation = *(Quad16*)((Mat4A*)args[0].p)->m[3];
    SetScriptValueVectorA(&result, translation);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: a copy of the matrix in args[0] with its homogeneous column reset.
ScriptValue* GetScriptMatrixRotation(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32* matrix;
    InitScriptValue(&result);
    matrix = AcquireMatrixPayload();
    *(Mat4A*)matrix = *(Mat4A*)args[0].v;
    ResetMatrixHomogeneous((HomogeneousMatrix*)matrix);
    SetScriptValueMatrix(&result, matrix);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the Euler angles of a matrix's rotation, as a vector.
ScriptValue* GetScriptMatrixEuler(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    f32* angles = AcquireVectorAPayload();
    MatrixToEulerAngles((Mat4*)args[0].p, (Vec3*)angles);
    SetScriptValueVectorA(&result, angles);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the rotation of a matrix as a two-node list, the angle first and the axis
// second.
ScriptValue* GetScriptMatrixAxisAngle(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec4U angle; // only x is used: the angle sits in a 16-byte stack slot as in retail
    InitScriptValue(&result);
    ScriptValueNode* angleCell = NewScriptValueNode();
    ScriptValueNode* axisCell = NewScriptValueNode();
    f32* axis = AcquireVectorAPayload();
    SetScriptValueVectorA(axisCell, axis);
    angleCell->next = axisCell;
    MatrixToAxisAngle((Mat3*)args[0].p, &angle.x, (Vec4*)axis);
    SetScriptValueFloat(angleCell, angle.x);
    SetScriptValueChain(&result, angleCell);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: a matrix whose X axis points from args[0] to args[1], with Z as close to the
// up vector args[2] as possible (the world Z axis when args[2] is empty).
ScriptValue* MakeScriptDirectionMatrix(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    u128 direction;
    const Vec4* up;
    InitScriptValue(&result);
    if (args[2].tag == SCRIPT_TAG_EMPTY_LIST) {
        up = &g_unitZVector;
    } else {
        up = (const Vec4*)args[2].node->v;
    }
    direction = Vu0::Sub(Vu0::Q(*(Vec4*)args[1].v), Vu0::Q(*(Vec4*)args[0].v));
    f32* matrix = AcquireMatrixPayload();
    BuildBasisFromXAndZHint((const Vec4*)&direction, (const Vec4*)up, (Mat3*)matrix);
    ResetMatrixHomogeneous((HomogeneousMatrix*)matrix);
    SetScriptValueMatrix(&result, matrix);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: a matrix with the object's rotation made upright and the object's position
// (the matrix's fourth row) as its translation.
ScriptValue* MakeScriptUprightObjectMatrix(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    UprightBasis upright;
    InitScriptValue(&result);
    f32* matrix = AcquireMatrixPayload();
    RotateMatrixUpright((Mat3*)args[0].p, 0, (Mat3*)&upright);
    BuildMatrixFromRotationAndTranslation((const Vec4*)((Mat4A*)args[0].p)->m[3], (const Mat3*)&upright, (Mat4A*)matrix);
    SetScriptValueMatrix(&result, matrix);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: evaluates the polynomial c0 + x * (c1 + x * c2), with the coefficients taken
// from the float triple in args[0] and x from args[1].
ScriptValue* EvalScriptQuadratic(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue number;
    InitScriptValue(&result);
    Vec3* coefficients = (Vec3*)args[0].v;
    ConvertScriptValueToFloat(&number, args + 1);
    f32 x = number.f;
    f32 value = coefficients->x + x * (coefficients->y + x * coefficients->z);
    SetScriptValueFloat(&result, value);
    DestroyScriptValue(&number, 2);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script's clamped polynomial built-in: evaluates c0 + x*(c1 + x*c2) for the coefficient triple
// args[0] at x = args[2], then clamps the value into the float pair args[1] (low, high).
ScriptValue* EvalScriptClampedQuadratic(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue number;
    InitScriptValue(&result);
    f32* coefficients = args[0].v;
    f32* range = args[1].v;
    ConvertScriptValueToFloat(&number, args + 2);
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
    DestroyScriptValue(&number, 2);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script's built-in that fits a quadratic through three points of a curve: the four numbers are
// the values at t = 0 and t = 1, the t of the third point, and the value there; the three
// coefficients come back as a four-float vector (FitQuadraticCurve), the fourth float is not
// written here.
ScriptValue* MakeScriptVector4FromFour(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue startNumber;
    ScriptValue endNumber;
    ScriptValue middleTNumber;
    ScriptValue middleNumber;
    InitScriptValue(&result);
    f32* coefficients = AcquireVectorBPayload();
    ConvertScriptValueToFloat(&startNumber, args);
    f32 start = startNumber.f;
    ConvertScriptValueToFloat(&endNumber, args + 1);
    f32 end = endNumber.f;
    ConvertScriptValueToFloat(&middleTNumber, args + 2);
    f32 middleT = middleTNumber.f;
    ConvertScriptValueToFloat(&middleNumber, args + 3);
    f32 middle = middleNumber.f;
    FitQuadraticCurve(coefficients, start, end, middleT, middle);
    DestroyScriptValue(&middleNumber, 2);
    DestroyScriptValue(&middleTNumber, 2);
    DestroyScriptValue(&endNumber, 2);
    DestroyScriptValue(&startNumber, 2);
    SetScriptValueVectorB(&result, coefficients);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: args[1] clamped to the range in args[0].
ScriptValue* ClampScriptToRange(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue number;
    InitScriptValue(&result);
    void* range = args[0].p;
    ConvertScriptValueToFloat(&number, args + 1);
    f32 clamped = ClampToRange((ValueRange*)range, number.f);
    SetScriptValueFloat(&result, clamped);
    DestroyScriptValue(&number, 2);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: whether args[1] lies inside the range in args[0].
ScriptValue* TestScriptInsideRange(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue number;
    InitScriptValue(&result);
    void* range = args[0].p;
    ConvertScriptValueToFloat(&number, &args[1]);
    s32 inside = IsInsideRange((ValueRange*)range, number.f);
    SetScriptValueBool(&result, inside);
    DestroyScriptValue(&number, 2);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the float argument truncated to an int.
ScriptValue* ConvertScriptFloatToInt(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValueInt(&result, (s32)args->f);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the float plus 1, truncated to an int (so exact integers go up too).
ScriptValue* RoundScriptFloatUp(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    s32 rounded = (s32)(args->f + 1.0f);
    SetScriptValueInt(&result, rounded);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the float plus 0.5, truncated to an int.
ScriptValue* RoundScriptFloat(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    s32 rounded = (s32)(args->f + 0.5f);
    SetScriptValueInt(&result, rounded);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the float truncated toward zero, as an int.
ScriptValue* TruncateScriptFloat(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    s32 truncated = (s32)args->f;
    SetScriptValueInt(&result, truncated);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the absolute value of an int or float.
ScriptValue* GetScriptAbsolute(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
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
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script's max built-in: the largest of args[0] and every element of the rest list in args[1].
// Ints and floats compare across types, and the winning value is kept as it was (an int stays an
// int).
ScriptValue* GetScriptMaximum(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue best;
    InitScriptValue(&best);
    AssignScriptValue(&best, args);
    // args itself holds the rest list's first cell: retail reuses the parameter's register
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        args = 0;
    } else {
        args = args[1].node;
    }
    ScriptValueNode* other = (ScriptValueNode*)args;
    if (other != 0) {
        do {
            if (best.tag == SCRIPT_TAG_INT) {
                if (other->tag == SCRIPT_TAG_INT) {
                    if (best.i < other->i) {
                        AssignScriptValue(&best, other);
                    }
                } else {
                    if ((f32)best.i < other->f) {
                        AssignScriptValue(&best, other);
                    }
                }
            } else {
                if (other->tag == SCRIPT_TAG_INT) {
                    if (best.f < (f32)other->i) {
                        AssignScriptValue(&best, other);
                    }
                } else {
                    f32 otherFloat = other->f;
                    if (best.f < otherFloat) {
                        AssignScriptValue(&best, other);
                    }
                }
            }
            other = other->next;
        } while (other != 0);
    }
    CopyConstructScriptValue(ret, &best);
    DestroyScriptValue(&best, 2);
    return ret;
}

// The script's min built-in, GetScriptMaximum with the comparison reversed: the smallest of args[0]
// and every element of the rest list, keeping the winner's own type.
ScriptValue* GetScriptMinimum(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue best;
    InitScriptValue(&best);
    AssignScriptValue(&best, args);
    // args itself holds the rest list's first cell: retail reuses the parameter's register
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        args = 0;
    } else {
        args = args[1].node;
    }
    ScriptValueNode* other = (ScriptValueNode*)args;
    if (other != 0) {
        do {
            if (best.tag == SCRIPT_TAG_INT) {
                if (other->tag == SCRIPT_TAG_INT) {
                    if (other->i < best.i) {
                        AssignScriptValue(&best, other);
                    }
                } else {
                    if (other->f < (f32)best.i) {
                        AssignScriptValue(&best, other);
                    }
                }
            } else {
                if (other->tag == SCRIPT_TAG_INT) {
                    if ((f32)other->i < best.f) {
                        AssignScriptValue(&best, other);
                    }
                } else {
                    f32 otherFloat = other->f;
                    if (otherFloat < best.f) {
                        AssignScriptValue(&best, other);
                    }
                }
            }
            other = other->next;
        } while (other != 0);
    }
    CopyConstructScriptValue(ret, &best);
    DestroyScriptValue(&best, 2);
    return ret;
}

// Script built-in: the integer remainder of args[0] divided by args[1].
ScriptValue* GetScriptRemainder(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    s32 remainder = args[0].i % args[1].i;
    SetScriptValueInt(&result, remainder);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the game time, as a float.
ScriptValue* GetScriptClock(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValueFloat(&result, g_gameTime);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script's delayed-call built-in: makes an entry from the delay in args[0], the function in
// args[1] and the remaining arguments (each as a quoted constant) and pushes it on the list the
// current world keeps in its script scope under scopeVariableId (world.cpp reads that list back).
// Gives back the empty value.
ScriptValue* ScheduleScriptCall(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue scheduled;
    InitScriptValue(&result);
    InitScriptValue(&scheduled);
    // The entry: (delay (quote function)), then each further argument quoted
    ScriptValueNode* entry = NewScriptValueNode();
    ScriptValueNode* delay = NewScriptValueNode();
    ScriptValueNode* callCell = NewScriptValueNode();
    ScriptValueNode* quoted = NewScriptValueNode();
    ScriptValueNode* quote;
    ScriptValueNode* function;
    quote = NewScriptValueNode();
    function = NewScriptValueNode();
    SetScriptValueChain(entry, delay);
    ScriptValue value;
    ConvertScriptValueToFloat(&value, args);
    SetScriptValueFloat(delay, value.f);
    DestroyScriptValue(&value, 2);
    delay->next = callCell;
    SetScriptValueChain(callCell, quoted);
    SetScriptValueChain(quoted, quote);
    SetScriptValueTag(quote, SCRIPT_FORM_QUOTE);
    quote->next = function;
    SetScriptValueRecord(function, args[1].rec);
    // The rest argument: append each of its cells to the call as (quote argument)
    s32 restIndex = g_scheduleScriptCallArgCount;
    if (restIndex < count) {
        ScriptValueNode* argument = args[restIndex].node;
        if (argument) {
            ScriptValueNode* previous = quoted;
            do {
                quoted = NewScriptValueNode();
                quote = NewScriptValueNode();
                SetScriptValueChain(quoted, quote);
                SetScriptValueTag(quote, SCRIPT_FORM_QUOTE);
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
    LookupScriptVariable((ScriptScope*)g_currentWorld->scriptScope, g_currentWorld->scopeVariableId, 0, &scheduled);
    if (scheduled.tag == SCRIPT_TAG_LIST) {
        entry->next = scheduled.node;
    }
    SetScriptValueChain(&scheduled, entry);
    AssignScriptVariable(&value, (ScriptScope*)g_currentWorld->scriptScope, g_currentWorld->scopeVariableId, &scheduled);
    DestroyScriptValue(&value, 2);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&scheduled, 2);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: sets the event timer of the placed object args[0] to args[1].
ScriptValue* SetScriptObjectEventTimer(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue number;
    InitScriptValue(&result);
    PlacedObject* object = (PlacedObject*)args[0].p;
    ConvertScriptValueToFloat(&number, args + 1);
    f32 timer = number.f;
    DestroyScriptValue(&number, 2);
    object->eventTimer = timer;
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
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
ScriptValue* DispatchScriptObjectProperty(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope, s32 op)
{
    ScriptValue result;
    ScriptValue value;

    InitScriptValue(&result);
    BaseObject* object = (BaseObject*)args[0].p;
    s32 key = args[1].i;
    switch (op) {
    case SCRIPT_PROPERTY_ADD:
        AddObjectProperty(&value, object, key, &args[2]);
        AssignScriptValue(&result, &value);
        DestroyScriptValue(&value, 2);
        break;
    case SCRIPT_PROPERTY_SET_EXTRA:
        SetExtraObjectProperty(&value, object, key, &args[2]);
        AssignScriptValue(&result, &value);
        DestroyScriptValue(&value, 2);
        break;
    case SCRIPT_PROPERTY_UPDATE:
        UpdateObjectProperty(&value, object, key, &args[2]);
        AssignScriptValue(&result, &value);
        DestroyScriptValue(&value, 2);
        break;
    case SCRIPT_PROPERTY_GET:
        GetObjectProperty(&value, object, key);
        AssignScriptValue(&result, &value);
        DestroyScriptValue(&value, 2);
        break;
    }
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: adds a property to an object.
ScriptValue* AddScriptObjectProperty(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    DispatchScriptObjectProperty(ret, count, args, scope, SCRIPT_PROPERTY_ADD);
    return ret;
}

// Script built-in: sets an extra property of an object.
ScriptValue* SetScriptExtraObjectProperty(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    DispatchScriptObjectProperty(ret, count, args, scope, SCRIPT_PROPERTY_SET_EXTRA);
    return ret;
}

// Script built-in: updates a property of an object.
ScriptValue* UpdateScriptObjectProperty(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    DispatchScriptObjectProperty(ret, count, args, scope, SCRIPT_PROPERTY_UPDATE);
    return ret;
}

// Script built-in: reads a property of an object.
ScriptValue* GetScriptObjectProperty(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    DispatchScriptObjectProperty(ret, count, args, scope, SCRIPT_PROPERTY_GET);
    return ret;
}

// Turns count object pointers into a script list of reference values, in order; a count of 0
// gives the empty list. The built-ins that search for objects use it to hand their results to the
// script.
RetValue MakeScriptRefList(s32 count, void** values)
{
    RetValue list;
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
                SetScriptValuePointerB(cell, *value);
                last = cell;
                value++;
            } while (--left != 0);
        }
    } else {
        SetScriptValueTag(&list, SCRIPT_TAG_EMPTY_LIST);
    }
    return list;
}

// The search FindScriptObject and its list form use: the asker's own group when the script names
// an asker (args[1]), the whole world when it does not; unattached objects count either way.
#define SCRIPT_SEARCH_ASKER_GROUP (OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_GROUP)
#define SCRIPT_SEARCH_WORLD (OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD)
// FindScriptObjectById's search: the group level nearest the asker.
#define SCRIPT_SEARCH_NEAREST (OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST)
// How many objects the list built-ins gather at most (the stack buffer's size in pointers).
#define SCRIPT_OBJECT_LIST_MAX 0x40
#define SCRIPT_GATHER_LIST_MAX 0x100

// Script built-in (find-object id asker): the first object with the object id args[0], searched in
// the asker's group (args[1]) or the whole world when there is no asker; null when none.
ScriptValue* FindScriptObject(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    void* found;
    InitScriptValue(&result);
    found = FindFirstObjectById(g_currentWorld, args[1].i ? SCRIPT_SEARCH_ASKER_GROUP : SCRIPT_SEARCH_WORLD,
                                args[0].i, args[1].p);
    SetScriptValuePointerB(&result, found);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in (find-object-list id asker): like FindScriptObject, but a list of up to 0x40
// objects.
ScriptValue* FindScriptObjectList(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    void* found[SCRIPT_OBJECT_LIST_MAX];
    InitScriptValue(&result);
    s32 n = GatherObjectsByMode(g_currentWorld, args[1].i ? SCRIPT_SEARCH_ASKER_GROUP : SCRIPT_SEARCH_WORLD,
                                args[0].i, args[1].p, SCRIPT_OBJECT_LIST_MAX, found);
    {
        RetValue list = MakeScriptRefList(n, found);
        AssignScriptValue(&result, &list);
    }
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the first object with the object id args[0] at the group level nearest the
// asker (args[1]); null when none.
ScriptValue* FindScriptObjectById(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    void* found;
    InitScriptValue(&result);
    found = FindFirstObjectById(g_currentWorld, SCRIPT_SEARCH_NEAREST, args[0].i, args[1].p);
    SetScriptValuePointerB(&result, found);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: like FindScriptObjectById, but a list of up to 0x40 objects.
ScriptValue* FindScriptObjectListById(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    void* found[SCRIPT_OBJECT_LIST_MAX];
    InitScriptValue(&result);
    s32 n = GatherObjectsByMode(g_currentWorld, SCRIPT_SEARCH_NEAREST, args[0].i, args[1].p, SCRIPT_OBJECT_LIST_MAX, found);
    {
        RetValue list = MakeScriptRefList(n, found);
        AssignScriptValue(&result, &list);
    }
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the switched collider that is active now (the one the player controls).
ScriptValue* GetScriptControlledObject(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValuePointerB(&result, GetActiveSwitchedCollider());
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the current world.
ScriptValue* GetScriptWorld(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValuePointerB(&result, g_currentWorld);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the camera.
ScriptValue* GetScriptCamera(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    SetScriptValuePointerB(&result, g_camera);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: like FindScriptObjectList but gathers up to 0x100 objects through
// GatherObjectsById.
ScriptValue* GatherScriptObjectsById(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    void* found[SCRIPT_GATHER_LIST_MAX];
    InitScriptValue(&result);
    s32 n = GatherObjectsById(g_currentWorld, args[1].i ? SCRIPT_SEARCH_ASKER_GROUP : SCRIPT_SEARCH_WORLD,
                              args[0].i, args[1].p, SCRIPT_GATHER_LIST_MAX, found);
    {
        RetValue list = MakeScriptRefList(n, found);
        AssignScriptValue(&result, &list);
    }
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the colliders of the current world inside the box between its two corner
// vectors (taken component by component, so either corner order works), as a list of references.
// Both are read through ScriptValue::Vector(): the second's `this` is the inliner's fresh pseudo,
// so its pointer is read again after the store of lo, as retail does (docs/TOOLCHAIN.md, "An
// inline method's this").
ScriptValue* FindScriptObjectsInBox(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec4 lo;
    Vec4 hi;
    s32 n;
    Collider** found;
    InitScriptValue(&result);
    Vu0::Set(lo, Vu0::Min(Vu0::Q(*args[0].Vector()), Vu0::Q(*args[1].Vector())));
    Vu0::Set(hi, Vu0::Max(Vu0::Q(*args[0].Vector()), Vu0::Q(*args[1].Vector())));
    // The found list lives in back memory until the reference list is built
    PushBackMemoryMark();
    GatherCollidersInBox(g_currentWorld, 0, &lo, &hi, 0, 0, &n, &found);
    {
        RetValue list = MakeScriptRefList(n, (void**)found);
        AssignScriptValue(&result, &list);
    }
    PopBackMemoryMark();
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the colliders of the current world within a radius (args[1], an int or a float)
// of a point (args[0]), as a list of references.
ScriptValue* FindScriptObjectsInSphere(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 n;
    Collider** found;
    f32 radius;
    InitScriptValue(&result);
    if (args[1].tag == SCRIPT_TAG_INT) radius = (f32)args[1].i; else radius = args[1].f;
    PushBackMemoryMark();
    GatherCollidersInSphere(g_currentWorld, 0, radius, (Vec4*)args[0].v, 0, 0, &n, &found);
    {
        RetValue list = MakeScriptRefList(n, (void**)found);
        AssignScriptValue(&result, &list);
    }
    PopBackMemoryMark();
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The two modes of SearchScriptObjectHits.
enum ScriptHitSearch {
    SCRIPT_HITS_ALL = 0x71,     // every hit, as a list of (object entry exit)
    SCRIPT_HIT_FIRST = 0x72     // the first hit, as (object exit)
};

// A 16-byte vector payload (AcquireVectorAPayload) holding a copy of point.
static inline f32* NewScriptPointPayload(const Quad16& point)
{
    Quad16* payload = (Quad16*)AcquireVectorAPayload();
    *payload = point;
    return (f32*)payload;
}

// The shared search of the two ray-test built-ins: tests each object of the list args[0] against
// the segment from args[1] to args[2] (FindNearestSpanObject). SCRIPT_HITS_ALL collects every hit
// as a list of (object entry-point exit-point); SCRIPT_HIT_FIRST stops at the first hit and gives
// (object exit-point). No hit gives the empty list.
RetValue SearchScriptObjectHits(s32 mode, s32 count, ScriptValue* args, ScriptScope* scope)
{
    RetValue result;
    ColliderSpan span;
    void* tested;
    if (args[0].tag == SCRIPT_TAG_EMPTY_LIST) {
        AssignScriptValue(&result, args);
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
            void* object = it->p;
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
                SetScriptValuePointerB(objectNode, object);
                objectNode->next = pointNode;
                SetScriptValueVectorA(pointNode, NewScriptPointPayload(span.q[0]));
                pointNode->next = secondPointNode;
                SetScriptValueVectorA(secondPointNode, NewScriptPointPayload(span.q[1]));
                ScriptValueNode* hitNode = NewScriptValueNode();
                SetScriptValueChain(hitNode, objectNode);
                if (head != 0)
                    tail->next = hitNode;
                else
                    head = hitNode;
                tail = hitNode;
            } else {
                // The first hit ends the search: (object exit)
                objectNode = NewScriptValueNode();
                pointNode = NewScriptValueNode();
                SetScriptValuePointerB(objectNode, object);
                objectNode->next = pointNode;
                SetScriptValueVectorA(pointNode, NewScriptPointPayload(span.q[1]));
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
ScriptValue* CollectScriptObjectHits(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    {
        RetValue hits = SearchScriptObjectHits(SCRIPT_HITS_ALL, count, args, scope);
        AssignScriptValue(&result, &hits);
    }
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the first object of args[0] hit by the segment args[1] to args[2], as
// (object exit), or the empty list.
ScriptValue* FindScriptObjectHit(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    {
        RetValue hit = SearchScriptObjectHits(SCRIPT_HIT_FIRST, count, args, scope);
        AssignScriptValue(&result, &hit);
    }
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the point args[2], given in the frame of object args[0], expressed in the frame
// of object args[1].
ScriptValue* TransformScriptPointBetweenFrames(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    f32* point = AcquireVectorAPayload();
    TransformPointBetweenFrames((PlacedObject*)args[0].p, (PlacedObject*)args[1].p, (Vec4*)args[2].p, (Vec4*)point);
    SetScriptValueVectorA(&result, point);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the direction args[2] moved from one object's frame to the other's (rotation
// only).
ScriptValue* TransformScriptDirectionBetweenFrames(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    f32* direction = AcquireVectorAPayload();
    TransformDirectionBetweenFrames((PlacedObject*)args[0].p, (PlacedObject*)args[1].p, (Vec4*)args[2].p, (Vec4*)direction);
    SetScriptValueVectorA(&result, direction);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the rotation args[2] expressed in one object's frame, converted to the other
// object's frame, as a matrix (no translation).
ScriptValue* TransformScriptRotationBetweenFrames(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32* matrix;
    InitScriptValue(&result);
    matrix = AcquireMatrixPayload();
    TransformRotationBetweenFrames((PlacedObject*)args[0].p, (PlacedObject*)args[1].p, (Mat3*)args[2].v, (Mat3*)matrix);
    ResetMatrixHomogeneous((HomogeneousMatrix*)matrix);
    SetScriptValueMatrix(&result, matrix);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: the point in front of the camera, at the camera's near distance along its
// forward axis (the rotation's first row).
ScriptValue* GetScriptPointAheadOfCamera(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec4 offset;
    Vec4 distance;
    InitScriptValue(&result);
    f32* point = AcquireVectorAPayload();
    Camera* camera = g_camera;
    Vu0::Q(distance) = Vu0::FromFloatAt(camera->nearDistance);
    Vu0::Q(offset) = Vu0::MulX(Vu0::Q(camera->rotation), Vu0::Q(distance));
    Vu0::Q(*(Vec4*)point) = Vu0::Add(Vu0::Q(camera->position), Vu0::Q(offset));
    SetScriptValueVectorA(&result, point);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: plays the sound effect numbered args[0], attached to the object args[1] if
// there is one (asking for its handle only then), and gives back the handle (0 when none), then
// lets go of the handle so the sound runs on by itself.
ScriptValue* StartScriptEffect(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 handle;
    InitScriptValue(&result);
    handle = 0;
    StartSoundEffect(args[0].i, (PlayingSound**)(args[1].i ? &handle : 0), (BaseObject*)args[1].i, 0,
                     3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    SetScriptValueInt(&result, handle);
    if (handle != 0) ClearSoundRecordHandle((PlayingSound**)&handle);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: stops the sound whose handle is args[0]; gives back the empty value.
ScriptValue* StopScriptEffect(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    StopSoundRecord((PlayingSound*)args[0].p, 0);
    result.tag = SCRIPT_TAG_NOTHING;
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: starts the pad record's pattern args[0] at the rate given by args[1] (an int or
// a float). Gives back the unset value.
ScriptValue* StartScriptPadRecordPattern(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue rate;
    InitScriptValue(&result);
    PadRecord* record = &g_padRecord;
    s32 pattern = args[0].i;
    ConvertScriptValueToFloat(&rate, args + 1);
    StartPadRecordPattern(record, pattern, rate.f);
    DestroyScriptValue(&rate, 2);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Script built-in: sends a point event (a position, args[0], and a value, args[1]) to the world's
// listener; gives back the empty value.
ScriptValue* SendScriptPointEventToWorldListener(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue value;
    InitScriptValue(&result);
    void* point = args[0].p;
    ConvertScriptValueToFloat(&value, args + 1);
    SendPointEventToWorldListener((Quad16*)point, value.f);
    DestroyScriptValue(&value, 2);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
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
ScriptValue* SampleScriptAnimation(ScriptValue* ret, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue converted;
    s32 sampleCount;
    s32 mask;
    void* from;
    void* to;
    InitScriptValue(&result);
    u8* positions = 0;
    u8* rotations = 0;
    u8* extraA = 0;
    u8* extraB = 0;
    void* anim = args[0].p;
    ConvertScriptValueToFloat(&converted, args + 1);
    f32 start = converted.f;
    DestroyScriptValue(&converted, 2);
    ConvertScriptValueToFloat(&converted, args + 2);
    f32 end = converted.f;
    DestroyScriptValue(&converted, 2);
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
        SetScriptValueTag(node, SCRIPT_TAG_EMPTY_LIST);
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
                SetScriptValueVectorA(node, (f32*)p);
                break;
            }
            case SCRIPT_SAMPLE_ROTATIONS: {
                f32* m = AcquireMatrixPayload();
                CopyRotationMatrix((Quad16*)m, (const Quad16*)(rotations + rot));
                SetScriptValueMatrix(node, m);
                break;
            }
            case SCRIPT_SAMPLE_EXTRA_A: {
                ScriptSampleQuad* p = (ScriptSampleQuad*)AcquireVectorAPayload();
                *p = *(ScriptSampleQuad*)(extraA + quad);
                SetScriptValueVectorA(node, (f32*)p);
                break;
            }
            case SCRIPT_SAMPLE_EXTRA_B: {
                ScriptSampleQuad* p = (ScriptSampleQuad*)AcquireVectorAPayload();
                *p = *(ScriptSampleQuad*)(extraB + quad);
                SetScriptValueVectorA(node, (f32*)p);
                break;
            }
            }
            if (last != 0) {
                last->next = node;
            } else {
                SetScriptValueChain(tail, node);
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
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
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
    u128 v = *(u128*)src;
    *out = v;
    return out;
}

// Stores a 128-bit value into out.
u128* StoreQuadword(u128* out, u128 v)
{
    *out = v;
    return out;
}

ASM_FUNC(func_00118D30);

// Evaluator for a variable node (its int is the variable's key): looks the key up through the
// scope chain and gives back its value.
ScriptValue* EvalScriptVariable(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue value;
    InitScriptValue(&value);
    LookupScriptVariable(scope, expr->i, 1, &value);
    CopyConstructScriptValue(ret, &value);
    DestroyScriptValue(&value, 2);
    return ret;
}

// Evaluator for an assignment (set! name value): evaluates the value, stores it into the existing
// variable of that key in the scope chain (AssignScriptVariable) and gives back what that gives.
ScriptValue* EvalScriptAssign(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue temp;
    InitScriptValue(&result);
    ScriptValueNode* op = expr->node;
    ScriptValueNode* name = op->next;
    EvalScriptExpression(&temp, name->next, scope);
    AssignScriptValue(&result, &temp);
    DestroyScriptValue(&temp, 2);
    AssignScriptVariable(&temp, scope, name->i, &result);
    AssignScriptValue(&result, &temp);
    DestroyScriptValue(&temp, 2);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Evaluator for a definition (define name value): evaluates the value and defines a new variable
// of that key in the innermost scope (DefineScriptVariable), giving back what that gives.
ScriptValue* EvalScriptDefine(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue temp;
    InitScriptValue(&result);
    ScriptValueNode* op = expr->node;
    ScriptValueNode* name = op->next;
    EvalScriptExpression(&temp, name->next, scope);
    AssignScriptValue(&result, &temp);
    DestroyScriptValue(&temp, 2);
    DefineScriptVariable(&temp, scope, name->i, &result);
    AssignScriptValue(&result, &temp);
    DestroyScriptValue(&temp, 2);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The message EvalScriptAssert prints, kept as retail's bytes: retail places it on 16 bytes, 8 past
// where GCC puts the literal (the 8 zero bytes before it are not explained yet).
INCLUDE_RODATA(D_00249200);

// The script's assert form (assert condition (message...)): evaluates the condition and, when its
// value is zero, prints the failure message (PrintFormatted) and evaluates the message list's
// arguments for nothing (IgnoreScriptArgument). Either way it gives back the empty result.
ScriptValue* EvalScriptAssert(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue temp;
    InitScriptValue(&result);
    ScriptValueNode* op = expr->node;
    ScriptValueNode* condition = op->next;
    ScriptValueNode* message = condition->next;
    EvalScriptExpression(&temp, condition, scope);
    AssignScriptValue(&result, &temp);
    DestroyScriptValue(&temp, 2);
    if (result.i == 0) {
        ScriptValueNode* messageHead = message->node;
        ScriptValueNode* messageArgs = messageHead->next;
        PrintFormatted(g_assertFailedMessage);
        IgnoreScriptArgument(&temp, 1, messageArgs, scope);
        DestroyScriptValue(&temp, 2);
    }
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script's if form (if condition then [else]): evaluates the condition; if it is true (a bool
// value of 1) it evaluates and gives back the then-branch, otherwise the else-branch, or the empty
// result when there is no else.
ScriptValue* EvalScriptIf(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue temp;
    ScriptValueNode* condition;
    ScriptValueNode* thenBranch;
    ScriptValueNode* elseBranch;
    InitScriptValue(&result);
    condition = expr->node->next;
    thenBranch = condition->next;
    elseBranch = thenBranch->next;
    EvalScriptExpression(&temp, condition, scope);
    AssignScriptValue(&result, &temp);
    DestroyScriptValue(&temp, 2);
    if (result.i == 1) {
        EvalScriptExpression(&temp, thenBranch, scope);
        AssignScriptValue(&result, &temp);
        DestroyScriptValue(&temp, 2);
    } else if (elseBranch != 0) {
        EvalScriptExpression(&temp, elseBranch, scope);
        AssignScriptValue(&result, &temp);
        DestroyScriptValue(&temp, 2);
    } else {
        SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    }
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script's or form: evaluates the operands in order and gives back the first one that is not
// boolean false, without evaluating the rest; false when none is.
ScriptValue* EvalScriptOr(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue temp;
    ScriptValueNode* operand;

    InitScriptValue(&result);
    operand = expr->node->next;
    if (operand != 0) {
        do {
            EvalScriptExpression(&temp, operand, scope);
            AssignScriptValue(&result, &temp);
            DestroyScriptValue(&temp, 2);
            if (result.tag != SCRIPT_TAG_BOOL || result.i != 0) {
                CopyConstructScriptValue(ret, &result);
                DestroyScriptValue(&result, 2);
                goto done;
            }
            operand = operand->next;
        } while (operand != 0);
    }
    SetScriptValueBool(&result, 0);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    // One shared return: a return inside the loop lays the blocks out differently from retail
done:
    return ret;
}

// The script's and form: starts from true and evaluates the operands in order, stopping at the
// first boolean false (which it gives back); otherwise it gives back the last operand's value.
RetValue EvalScriptAnd(ScriptValueNode* expr, ScriptScope* scope)
{
    RetValue result;
    SetScriptValueBool(&result, 1);
    for (ScriptValueNode* operand = expr->node->next; operand != 0; operand = operand->next) {
        ScriptValue temp;
        EvalScriptExpression(&temp, operand, scope);
        AssignScriptValue(&result, &temp);
        DestroyScriptValue(&temp, 2);
        if (result.tag == SCRIPT_TAG_BOOL && result.i == 0)
            return result;
    }
    return result;
}

// The script's cond form: each clause is a test followed by a body. It runs the body of the first
// clause whose test is not boolean false (an else clause always matches) and gives back the body's
// last value, or the test's own value when the body is empty; no matching clause gives the empty
// result.
ScriptValue* EvalScriptCond(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result, test, temp;
    InitScriptValue(&result);
    InitScriptValue(&test);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    ScriptValueNode* clause = expr->node->next;
    while (clause) {
        ScriptValueNode* e = clause->node;
        s32 matched;
        if (e->tag == SCRIPT_FORM_ELSE) {
            matched = 1;
        } else {
            EvalScriptExpression(&temp, e, scope);
            matched = 0;
            AssignScriptValue(&test, &temp);
            DestroyScriptValue(&temp, 2);
            if (test.tag != SCRIPT_TAG_BOOL || test.i != 0)
                matched = 1;
            if (matched && e->next == 0)
                AssignScriptValue(&result, &test);
        }
        if (matched) {
            // Run the body; the loop then ends
            for (e = e->next; e; e = e->next) {
                EvalScriptExpression(&temp, e, scope);
                AssignScriptValue(&result, &temp);
                DestroyScriptValue(&temp, 2);
            }
            clause = 0;
        } else {
            clause = clause->next;
        }
    }
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&test, 2);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script's case form: evaluates the key, then walks the clauses, each a list of constants and a
// body. The first clause that has a constant identical to the key (TestScriptValuesIdentical), or
// the else clause, has its body evaluated and the last value is the result; no match gives the
// empty result.
ScriptValue* EvalScriptCase(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue compared[2];    // the key and the constant, as TestScriptValuesIdentical's arguments
    ScriptValue same;
    ScriptValue temp;
    InitScriptValue(&result);
    // The array's construction and destruction loops are GCC's own for a local array
    ScriptValue* p = compared;
    for (s32 left = 1; left != -1; left--) {
        InitScriptValue(p);
        p++;
    }
    InitScriptValue(&same);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    // The key
    ScriptValueNode* key = expr->node->next;
    EvalScriptExpression(&temp, key, scope);
    AssignScriptValue(&compared[0], &temp);
    DestroyScriptValue(&temp, 2);
    // The first clause holding an identical constant (or the else clause) runs its body
    expr = key->next;
    if (expr) do {
        ScriptValueNode* e = expr->node;
        s32 found;
        if (e->tag == SCRIPT_FORM_ELSE) {
            found = 1;
        } else {
            found = 0;
            ScriptValueNode* constant = e->node;
            if (constant) {
                do {
                    AssignScriptValue(&compared[1], constant);
                    TestScriptValuesIdentical(&temp, 2, compared, scope);
                    AssignScriptValue(&same, &temp);
                    DestroyScriptValue(&temp, 2);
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
                    EvalScriptExpression(&temp, e, scope);
                    AssignScriptValue(&result, &temp);
                    DestroyScriptValue(&temp, 2);
                    e = e->next;
                } while (e);
            }
            expr = 0;
        } else {
            expr = expr->next;
        }
    } while (expr);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&same, 2);
    ScriptValue* end = compared + 2;
    if (compared != end) {
        do {
            end--;
            DestroyScriptValue(end, 0);
        } while (compared != end);
    }
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script's let form: when the first operand is a list of (name value) bindings, evaluates each
// value in the outer scope and defines it in a new scope whose parent is the current one; otherwise
// the body runs in the current scope. The remaining operands are evaluated in order and the last
// value is the result.
ScriptValue* EvalScriptLet(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result, value, defined, temp;
    InitScriptValue(&result);
    InitScriptValue(&value);
    InitScriptValue(&defined);
    ScriptValueNode* bindings = expr->node->next;
    ScriptScope* bodyScope;
    ScriptValueNode* body;
    // The bindings: each value evaluated in the outer scope and defined in the new one
    if (bindings->tag == SCRIPT_TAG_LIST) {
        bodyScope = NewScriptScope();
        ScriptValueNode* binding = bindings->node;
        if (binding) {
            do {
                ScriptValueNode* name = binding->node;
                ScriptValue* pvalue = &value;
                EvalScriptExpression(&temp, name->next, scope);
                AssignScriptValue(pvalue, &temp);
                DestroyScriptValue(&temp, 2);
                DefineScriptVariable(&temp, bodyScope, name->i, pvalue);
                AssignScriptValue(&defined, &temp);
                DestroyScriptValue(&temp, 2);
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
        EvalScriptExpression(&temp, body, bodyScope);
        AssignScriptValue(&result, &temp);
        DestroyScriptValue(&temp, 2);
        body = body->next;
    }
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&defined, 2);
    DestroyScriptValue(&value, 2);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script's while form: evaluates the test and, for as long as it is not boolean false,
// evaluates the body; gives back the empty result.
ScriptValue* EvalScriptWhile(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue value, temp;
    InitScriptValue(&value);
    ScriptValueNode* test = expr->node->next;
    ScriptValueNode* body = test->next;
    for (;;) {
        EvalScriptExpression(&temp, test, scope);
        AssignScriptValue(&value, &temp);
        DestroyScriptValue(&temp, 2);
        if (value.tag == SCRIPT_TAG_BOOL && value.i == 0)
            break;
        EvalScriptExpression(&temp, body, scope);
        AssignScriptValue(&value, &temp);
        DestroyScriptValue(&temp, 2);
    }
    SetScriptValueTag(&value, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &value);
    DestroyScriptValue(&value, 2);
    return ret;
}

// The script's lambda form (lambda (params...) body...): makes a function record holding the
// defining scope, the parameter list, the body and the parameter count; a rest marker ends the
// fixed parameters and says the function takes the rest of the arguments as a list.
ScriptValue* EvalScriptLambda(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    InitScriptValue(&result);
    ScriptValueNode* params = expr->node->next;
    ScriptValueNode* body = params->next;
    ScriptValueRecord* function = NewScriptValueRecord();
    function->scope = (s32)scope;
    if (params->tag == SCRIPT_TAG_EMPTY_LIST)
        function->params = 0;
    else
        function->params = (s32)params->node;
    function->body = (s32)body;
    // Count the fixed parameters, up to a rest marker
    s32 takesRest = 0;
    s32 fixedCount = 0;
    ScriptValueNode* param = (ScriptValueNode*)function->params;
    while (param != 0) {
        if (param->tag == SCRIPT_FORM_REST) {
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
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Evaluates a chain of expressions (at least one) in order and gives back the last result: a
// script function's body.
ScriptValue* EvalScriptBody(ScriptValue* ret, ScriptValueNode* list, ScriptScope* scope)
{
    ScriptValue result, temp;
    InitScriptValue(&result);
    ScriptValueNode* e = list;
    do {
        EvalScriptExpression(&temp, e, scope);
        AssignScriptValue(&result, &temp);
        DestroyScriptValue(&temp, 2);
        e = e->next;
    } while (e);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Evaluator for a sequence (begin e...): evaluates each expression in order and gives back the last
// result (the empty value when there are none).
ScriptValue* EvalScriptSequence(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result, temp;
    InitScriptValue(&result);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    for (ScriptValueNode* e = expr->node->next; e != 0; e = e->next) {
        EvalScriptExpression(&temp, e, scope);
        AssignScriptValue(&result, &temp);
        DestroyScriptValue(&temp, 2);
    }
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The most arguments a call evaluates (EvalScriptCall's argument array).
#define SCRIPT_CALL_MAX_ARGS 32

// Evaluates a call: the operator is a built-in (an index into g_scriptBuiltins), a host function or
// a script function. The fixed arguments are evaluated into an array and, when the operator takes
// the rest, the extra ones are collected into a list after them. A built-in or host function is
// called directly; a script function's body runs in a new scope under its defining scope.
ScriptValue* EvalScriptCall(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValueNode* arg;
    ScriptValue op;
    ScriptValue value;
    ScriptValue args[SCRIPT_CALL_MAX_ARGS];
    ScriptValue temp;
    ScriptValue defined;
    s32 paramTotal;
    ScriptBuiltin* builtin;
    ScriptHostCall* host;
    ScriptValueRecord* function;
    s32 fixedCount;
    s32 takesRest;
    s32 argCount;
    s32 i;
    ScriptValue* p;

    InitScriptValue(&op);
    InitScriptValue(&value);
    // The array's construction and destruction loops are GCC's own for a local array
    p = args;
    for (s32 left = SCRIPT_CALL_MAX_ARGS - 1; left != -1; left--) {
        InitScriptValue(p);
        p++;
    }
    // The operator: how many fixed arguments it takes and whether it takes the rest
    ScriptValueNode* head = expr->node;
    EvalScriptExpression(&temp, head, scope);
    AssignScriptValue(&op, &temp);
    DestroyScriptValue(&temp, 2);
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
        ScriptValue* pvalue = &value;
        EvalScriptExpression(&temp, arg, scope);
        AssignScriptValue(pvalue, &temp);
        DestroyScriptValue(&temp, 2);
        AssignScriptValue(&args[i], pvalue);
        arg = arg->next;
    }
    if (takesRest) {
        ScriptValueNode* tail = 0;
        ScriptValueNode* restHead = 0;
        ScriptValueNode* m;
        for (m = arg; m; m = m->next) {
            ScriptValueNode* e = NewScriptValueNode();
            EvalScriptExpression(&temp, m, scope);
            AssignScriptValue(e, &temp);
            DestroyScriptValue(&temp, 2);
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
        builtin->fn(&temp, argCount, args, scope);
        AssignScriptValue(&value, &temp);
        DestroyScriptValue(&temp, 2);
        break;
    // A script function: bind each argument to its parameter (skipping the rest marker) in a new
    // scope under its defining one, then run the body there
    case SCRIPT_TAG_FUNCTION: {
        function = op.rec;
        ScriptScope* callScope = NewScriptScope();
        SetScriptScopeParent(callScope, (ScriptScope*)function->scope);
        ScriptValueNode* param = (ScriptValueNode*)function->params;
        for (i = 0; i < paramTotal; i++) {
            InitScriptValue(&temp);
            if (SCRIPT_FORM_REST == param->tag) {
                param = param->next;
            }
            DefineScriptVariable(&defined, callScope, param->i, &args[i]);
            AssignScriptValue(&temp, &defined);
            DestroyScriptValue(&defined, 2);
            param = param->next;
            DestroyScriptValue(&temp, 2);
        }
        EvalScriptBody(&temp, (ScriptValueNode*)function->body, callScope);
        AssignScriptValue(&value, &temp);
        DestroyScriptValue(&temp, 2);
        break;
    }
    // A host function
    case SCRIPT_TAG_HOST_FUNCTION:
        host->fn(&temp, host->self, argCount, args);
        AssignScriptValue(&value, &temp);
        DestroyScriptValue(&temp, 2);
        break;
    }
    CopyConstructScriptValue(ret, &value);
    p = args + SCRIPT_CALL_MAX_ARGS;
    while (args != p) {
        p--;
        DestroyScriptValue(p, 0);
    }
    DestroyScriptValue(&value, 2);
    DestroyScriptValue(&op, 2);
    return ret;
}

// The script's import form: takes the entry number written after the operator, finds that script
// entry's scope in the current world (evaluating the entry first if it has not run yet) and adds it
// as another parent of the current scope. Gives back the empty result.
ScriptValue* EvalScriptImportScope(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue temp;
    ScriptScope* imported;
    s32 entry;

    InitScriptValue(&result);
    entry = expr->node->next->i;
    imported = GetScriptEntryScope(entry, g_currentWorld);
    if (imported == 0) {
        EvalScriptEntry(&temp, entry, g_currentWorld);
        AssignScriptValue(&result, &temp);
        DestroyScriptValue(&temp, 2);
        imported = GetScriptEntryScope(entry, g_currentWorld);
    }
    AddScriptScopeParent(scope, imported);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// The script evaluator: a constant (int, float, vector, matrix, bool, built-in, function, empty
// list...) evaluates to itself, a variable node is looked up in the scope, and a list is dispatched
// on its head's node kind to the form handlers; quote gives its operand unevaluated. Any other list
// is a call. The gotos share the two tails (copy a value, or take a handler's result), as retail's
// code does.
ScriptValue* EvalScriptExpression(ScriptValue* ret, ScriptValueNode* expr, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue handled;
    ScriptValue* constant;
    ScriptValueNode* head;
    InitScriptValue(&result);
    switch (expr->tag) {
    case SCRIPT_TAG_EMPTY_LIST:
    case SCRIPT_TAG_INT: case SCRIPT_TAG_FLOAT: case SCRIPT_TAG_VECTOR: case SCRIPT_TAG_MATRIX:
    case SCRIPT_TAG_VECTOR4: case SCRIPT_TAG_FLOAT_PAIR: case SCRIPT_TAG_FLOAT_TRIPLE: case SCRIPT_TAG_BOOL:
    case SCRIPT_TAG_BUILTIN:
    case SCRIPT_TAG_REF: case SCRIPT_TAG_HOST_FUNCTION:
        constant = expr;
        goto copy;
    // A variable: the reader stores a name as a tag 0x1C node holding its key
    case SCRIPT_TAG_POINTER:
        EvalScriptVariable(&handled, expr, scope);
        goto take;
    case SCRIPT_TAG_LIST:
        head = expr->node;
        switch (head->tag) {
        case SCRIPT_FORM_ASSIGN: EvalScriptAssign(&handled, expr, scope); goto take;
        case SCRIPT_FORM_DEFINE: EvalScriptDefine(&handled, expr, scope); goto take;
        case SCRIPT_FORM_ASSERT: EvalScriptAssert(&handled, expr, scope); goto take;
        case SCRIPT_FORM_IF: EvalScriptIf(&handled, expr, scope); goto take;
        case SCRIPT_FORM_OR: EvalScriptOr(&handled, expr, scope); goto take;
        // EvalScriptAnd gives its value back as a class; the evaluator passes its own
        // temporary as the result's place, as for the other forms
        case SCRIPT_FORM_AND: ((ScriptValue* (*)(ScriptValue*, ScriptValueNode*, ScriptScope*))EvalScriptAnd)(&handled, expr, scope); goto take;
        case SCRIPT_FORM_COND: EvalScriptCond(&handled, expr, scope); goto take;
        case SCRIPT_FORM_CASE: EvalScriptCase(&handled, expr, scope); goto take;
        case SCRIPT_FORM_LET: EvalScriptLet(&handled, expr, scope); goto take;
        case SCRIPT_FORM_WHILE: EvalScriptWhile(&handled, expr, scope); goto take;
        case SCRIPT_FORM_SEQUENCE: EvalScriptSequence(&handled, expr, scope); goto take;
        case SCRIPT_FORM_LAMBDA: EvalScriptLambda(&handled, expr, scope); goto take;
        case SCRIPT_FORM_QUOTE:
            constant = head->next;
        copy:
            AssignScriptValue(&result, constant);
            goto end;
        case SCRIPT_FORM_IMPORT:
            EvalScriptImportScope(&handled, expr, scope);
        take:
            AssignScriptValue(&result, &handled);
            DestroyScriptValue(&handled, 2);
            goto end;
        default:
            EvalScriptCall(&handled, expr, scope);
            AssignScriptValue(&result, &handled);
            DestroyScriptValue(&handled, 2);
            break;
        }
        break;
    default:
        break;
    }
end:
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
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
ScriptValue* DefineScriptVariable(ScriptValue* ret, ScriptScope* scope, s32 key, ScriptValue* value)
{
    ScriptValue result;
    KeyedScriptValue* variable;

    InitScriptValue(&result);
    variable = NewKeyedValue();
    variable->key = key;
    AssignScriptValue(&variable->value, value);
    variable->next = scope->head;
    scope->head = variable;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Stores value into the variable of that key found in the scope chain (nothing if there is none)
// and gives back the empty value.
ScriptValue* AssignScriptVariable(ScriptValue* ret, ScriptScope* scope, s32 key, ScriptValue* value)
{
    ScriptValue result;
    ScriptValue* variable;

    InitScriptValue(&result);
    variable = FindScriptVariable(scope, key, 1);
    if (variable != 0) {
        AssignScriptValue(variable, value);
    }
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    CopyConstructScriptValue(ret, &result);
    DestroyScriptValue(&result, 2);
    return ret;
}

// Finds the variable of that key (in the parent scopes too when searchParents is set); copies its
// value into out (when out is not null) and gives back 1, or gives back 0 when there is none.
s32 LookupScriptVariable(ScriptScope* scope, s32 key, s32 searchParents, ScriptValue* out)
{
    ScriptValue* variable = FindScriptVariable(scope, key, searchParents);
    if (variable != 0) {
        if (out)
            AssignScriptValue(out, variable);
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
    // Both finds jump to the one exit (a found-test in the loops adds code retail does not have)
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
// The three tag switches are written out: an inline helper for them changes the registers.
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
