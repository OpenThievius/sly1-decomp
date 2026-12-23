// SPDX-License-Identifier: CC0-1.0
// The script language's built-in functions, and g_scriptBuiltins, their table. A level's scripts
// know a built-in only by its index in the table; the calls shown in the comments use the names
// Scheme has for these functions, or names in its style.
#include "common.h"
#include "game_clock.h"
#include "vu0.h"
#include "world.h"
#include "camera.h"
#include "shapes.h"
#include "collider.h"
#include "mul_rotation.h"
#include "scaled_quadword.h"
#include "script_value.h"
#include "script_builtin.h"
#include "object_finder.h"
#include "pad_record.h"
#include "functions/effect_spawner.h"
#include "functions/game_clock.h"
#include "functions/heap.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/random.h"
#include "functions/sound_system.h"
#include "functions/controllable.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "functions/collider_span.h"
#include "functions/matrix.h"
#include "functions/object_properties.h"
#include "functions/script_memory.h"
#include "functions/script_machine.h"
#include "functions/arccosine.h"
#include "functions/arcsine.h"
#include "functions/arctangent.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/camera.h"
#include "functions/cosine.h"
#include "functions/global_tables.h"
#include "functions/script_builtins.h"
#include "functions/sine.h"
#include "functions/square_root.h"
#include "functions/tangent.h"
#include "functions/script_value.h"
#include "scalar_math.h"
#include "sound_effect.h"

// Indexes into g_scriptBuiltins: ScheduleScriptCall looks up its own entry, and the built-ins that
// share a body tell it by these which of them was called.
enum ScriptBuiltinIndex {
    SCRIPT_BUILTIN_SET_LIST_HEAD = 35,
    SCRIPT_BUILTIN_SET_LIST_TAIL = 36,
    SCRIPT_BUILTIN_SCHEDULE_CALL = 97,
    SCRIPT_BUILTIN_ADD_OBJECT_PROPERTY = 99,
    SCRIPT_BUILTIN_SET_CUSTOM_OBJECT_PROPERTY = 100,
    SCRIPT_BUILTIN_UPDATE_OBJECT_PROPERTY = 101,
    SCRIPT_BUILTIN_GET_OBJECT_PROPERTY = 102,
    SCRIPT_BUILTIN_COLLECT_OBJECT_HITS = 113,
    SCRIPT_BUILTIN_FIND_FIRST_OBJECT_HIT = 114
};

// Indexes into g_scriptMathFunctions.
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

typedef f32 (*ScriptMathFn)(f32 x);

ScriptMathFn g_scriptMathFunctions[] = { SquareRoot, Sine, Cosine, Tangent, Arcsine, Arccosine, Arctangent, WrapAngle };

ScriptBuiltin g_scriptBuiltins[] = {
    { AddScriptValues, 1, 1 },
    { SubtractScriptValues, 1, 1 },
    { MultiplyScriptValues, 1, 1 },
    { DivideScriptValues, 1, 1 },
    { PrintScriptValue, 1, 0 },
    { PrintScriptValues, 0, 1 },
    { DiscardScriptArgument, 1, 0 },
    { AreScriptNumbersEqual, 2, 0 },
    { IsScriptNumberLess, 2, 0 },
    { IsScriptNumberLessOrEqual, 2, 0 },
    { IsScriptNumberGreater, 2, 0 },
    { IsScriptNumberGreaterOrEqual, 2, 0 },
    { AreScriptValuesIdentical, 2, 0 },
    { AreScriptValuesDeeplyEqual, 2, 0 },
    { IsScriptBool, 1, 0 },
    { IsScriptNumber, 1, 0 },
    { IsScriptInt, 1, 0 },
    { IsScriptFloat, 1, 0 },
    { IsScriptSymbol, 1, 0 },
    { IsScriptVector, 1, 0 },
    { IsScriptMatrix, 1, 0 },
    { IsScriptQuadratic, 1, 0 },
    { IsScriptFloatPair, 1, 0 },
    { IsScriptFloatTriple, 1, 0 },
    { IsScriptList, 1, 0 },
    { IsScriptEmptyList, 1, 0 },
    { IsScriptObject, 1, 0 },
    { IsScriptNullObject, 1, 0 },
    { IsScriptMethod, 1, 0 },
    { IsScriptFunction, 1, 0 },
    { AreScriptNumbersNearlyEqual, 3, 0 },
    { IsScriptFalse, 1, 0 },
    { PrependScriptListItem, 2, 0 },
    { GetScriptListHead, 1, 0 },
    { GetScriptListTail, 1, 0 },
    { SetScriptListHead, 2, 0 },
    { SetScriptListTail, 2, 0 },
    { GetScriptListLength, 1, 0 },
    { GetScriptListItem, 2, 0 },
    { IsScriptListMember, 2, 0 },
    { MakeScriptList, 0, 1 },
    { AppendScriptLists, 0, 1 },
    { MapScriptList, 2, 0 },
    { FilterScriptList, 2, 0 },
    { ForEachScriptListItem, 2, 0 },
    { EvalScriptArgument, 1, 0 },
    { MakeScriptVector, 3, 0 },
    { MakeScriptMatrix, 0, 1 },
    { MakeScriptQuadratic, 3, 0 },
    { MakeScriptFloatPair, 2, 0 },
    { MakeScriptFloatTriple, 3, 0 },
    { GetScriptElement, 1, 1 },
    { SetScriptRandomSeed, 1, 0 },
    { GetScriptRandomFloat, 2, 0 },
    { GetScriptSquareRoot, 1, 0 },
    { GetScriptSine, 1, 0 },
    { GetScriptCosine, 1, 0 },
    { GetScriptTangent, 1, 0 },
    { GetScriptArcsine, 1, 0 },
    { GetScriptArccosine, 1, 0 },
    { GetScriptArctangent, 1, 0 },
    { WrapScriptAngle, 1, 0 },
    { GetScriptArctangentOfRatio, 2, 0 },
    { GetScriptDotProduct, 2, 0 },
    { GetScriptCrossProduct, 2, 0 },
    { GetScriptVectorLength, 1, 0 },
    { GetScriptDistance, 1, 1 },
    { GetScriptDistanceSquared, 1, 1 },
    { NormalizeScriptVector, 1, 1 },
    { ProjectScriptVector, 2, 0 },
    { RemoveScriptVectorComponent, 2, 0 },
    { GetScriptBallisticVelocity, 3, 1 },
    { GetScriptAxisAngleBetweenVectors, 2, 0 },
    { TransposeScriptMatrix, 1, 0 },
    { InvertScriptMatrix, 1, 0 },
    { MultiplyScriptInverseByMatrix, 2, 0 },
    { InterpolateScriptRotation, 3, 0 },
    { GetScriptMatrixTranslation, 1, 0 },
    { GetScriptMatrixRotation, 1, 0 },
    { GetScriptMatrixEulerAngles, 1, 0 },
    { GetScriptMatrixAxisAngle, 1, 0 },
    { MakeScriptLookAtMatrix, 2, 1 },
    { MakeScriptUprightMatrix, 1, 0 },
    { EvalScriptQuadratic, 2, 0 },
    { EvalScriptClampedQuadratic, 3, 0 },
    { FitScriptQuadratic, 4, 0 },
    { ClampScriptNumberToRange, 2, 0 },
    { IsScriptNumberInRange, 2, 0 },
    { ConvertScriptFloatToInt, 1, 0 },
    { RoundScriptFloatUp, 1, 0 },
    { RoundScriptFloat, 1, 0 },
    { TruncateScriptFloat, 1, 0 },
    { GetScriptAbsoluteValue, 1, 0 },
    { GetScriptMaximum, 1, 1 },
    { GetScriptMinimum, 1, 1 },
    { GetScriptRemainder, 2, 0 },
    { GetScriptGameTime, 0, 0 },
    { ScheduleScriptCall, 2, 1 },
    { SetScriptObjectEventTimer, 2, 0 },
    { AddScriptObjectProperty, 3, 0 },
    { SetScriptCustomObjectProperty, 3, 0 },
    { UpdateScriptObjectProperty, 3, 0 },
    { GetScriptObjectProperty, 2, 0 },
    { FindScriptObject, 2, 0 },
    { FindScriptObjects, 2, 0 },
    { FindScriptNearestObject, 2, 0 },
    { FindScriptNearestObjects, 2, 0 },
    { GetScriptControlledObject, 0, 0 },
    { GetScriptWorld, 0, 0 },
    { GetScriptCamera, 0, 0 },
    { FindScriptObjectsOfClass, 2, 0 },
    { FindScriptObjectsInBox, 2, 0 },
    { FindScriptObjectsInSphere, 2, 0 },
    { CollectScriptObjectHits, 3, 0 },
    { FindScriptFirstObjectHit, 3, 0 },
    { TransformScriptPointBetweenFrames, 3, 0 },
    { TransformScriptDirectionBetweenFrames, 3, 0 },
    { TransformScriptRotationBetweenFrames, 3, 0 },
    { GetScriptPointAheadOfCamera, 0, 0 },
    { StartScriptSound, 2, 0 },
    { StopScriptSound, 1, 0 },
    { StartScriptPadVibration, 2, 0 },
    { SpawnScriptSmokePuff, 2, 0 },
    { SampleScriptAnimation, 7, 0 },
    { SetScriptLevelMusicParam, 2, 0 }
};

// matrix += operand and matrix -= operand, element by element.
static inline void AddMatrixElements(f32* matrix, const f32* operand)
{
    matrix[0] += operand[0];
    matrix[1] += operand[1];
    matrix[2] += operand[2];
    matrix[3] += operand[3];
    matrix[4] += operand[4];
    matrix[5] += operand[5];
    matrix[6] += operand[6];
    matrix[7] += operand[7];
    matrix[8] += operand[8];
    matrix[9] += operand[9];
    matrix[10] += operand[10];
    matrix[11] += operand[11];
    matrix[12] += operand[12];
    matrix[13] += operand[13];
    matrix[14] += operand[14];
    matrix[15] += operand[15];
}

static inline void SubtractMatrixElements(f32* matrix, const f32* operand)
{
    matrix[0] -= operand[0];
    matrix[1] -= operand[1];
    matrix[2] -= operand[2];
    matrix[3] -= operand[3];
    matrix[4] -= operand[4];
    matrix[5] -= operand[5];
    matrix[6] -= operand[6];
    matrix[7] -= operand[7];
    matrix[8] -= operand[8];
    matrix[9] -= operand[9];
    matrix[10] -= operand[10];
    matrix[11] -= operand[11];
    matrix[12] -= operand[12];
    matrix[13] -= operand[13];
    matrix[14] -= operand[14];
    matrix[15] -= operand[15];
}

// The operands after the first: the cells of the rest list, or null when there are none.
static inline ScriptCell* GetRestOperands(ScriptValue* args)
{
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        return NULL;
    }
    ScriptValue* rest = &args[1];
    return rest->list;
}

// (+ a b...): adds numbers, vectors or matrices, all operands of the first one's kind. The sum of
// numbers is an int only when every operand is.
ScriptValue AddScriptValues(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 tag = args[0].tag;
    ScriptCell* operand = GetRestOperands(args);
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
        for (; operand; operand = operand->next) {
            if (operand->value.tag == SCRIPT_TAG_INT) {
                sum += (f32)operand->value.i;
            } else {
                allInts = 0;
                sum += operand->value.f;
            }
        }
        if (allInts) {
            SetScriptValueInt(&result, (s32)sum);
        } else {
            SetScriptValueFloat(&result, sum);
        }
        break;
    }
    case SCRIPT_TAG_VECTOR: {
        Vec4* sum = AcquireVectorPayload();
        *sum = *args[0].vector;
        for (; operand; operand = operand->next) {
            Vu0::Q(*sum) = Vu0::Add(Vu0::Q(*sum), Vu0::Q(*operand->value.vector));
        }
        SetScriptValueVector(&result, sum);
        break;
    }
    case SCRIPT_TAG_MATRIX: {
        Mat4A* sum = AcquireMatrixPayload();
        *sum = *args[0].matrix;
        for (; operand; operand = operand->next) {
            AddMatrixElements((f32*)sum, operand->value.floats);
        }
        SetScriptValueMatrix(&result, sum);
        break;
    }
    }
    return result;
}

// (- a b...): takes each further operand from the first, as AddScriptValues adds them.
ScriptValue SubtractScriptValues(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 tag = args[0].tag;
    ScriptCell* operand = GetRestOperands(args);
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
        for (; operand; operand = operand->next) {
            if (operand->value.tag == SCRIPT_TAG_INT) {
                difference -= (f32)operand->value.i;
            } else {
                allInts = 0;
                difference -= operand->value.f;
            }
        }
        if (allInts) {
            SetScriptValueInt(&result, (s32)difference);
        } else {
            SetScriptValueFloat(&result, difference);
        }
        break;
    }
    case SCRIPT_TAG_VECTOR: {
        Vec4* difference = AcquireVectorPayload();
        *difference = *args[0].vector;
        for (; operand; operand = operand->next) {
            Vu0::Q(*difference) = Vu0::Sub(Vu0::Q(*difference), Vu0::Q(*operand->value.vector));
        }
        SetScriptValueVector(&result, difference);
        break;
    }
    case SCRIPT_TAG_MATRIX: {
        Mat4A* difference = AcquireMatrixPayload();
        *difference = *args[0].matrix;
        for (; operand; operand = operand->next) {
            SubtractMatrixElements((f32*)difference, operand->value.floats);
        }
        SetScriptValueMatrix(&result, difference);
        break;
    }
    }
    return result;
}

// Declared without its result, which the copies here ignore.
extern "C" void CopyBytes(void* dst, const void* src, s32 n);

struct __attribute__((aligned(16))) ScriptMatrixRow {
    f32 v[4];
};

// A matrix that the arithmetic built-ins pass and assign by value.
struct ScriptMatrix {
    ScriptMatrixRow row[4];
    ScriptMatrix() {}
    ScriptMatrix(const ScriptMatrix& src) { CopyBytes(this, &src, sizeof(*this)); }
};

// matrix scaled by the x of scale.
static inline ScriptMatrix ScaledMatrix(const ScriptMatrix* matrix, u128 scale)
{
    ScriptMatrix result;
    ScaleMatrix((Mat4A*)&result, (const Mat4A*)matrix, scale);
    return result;
}

// (* a b...): multiplies the operands from left to right. A number scales a vector, a quadratic, a
// matrix or a pair, on either side of it; a matrix transforms a vector on its right, as a point;
// two matrices are multiplied. The product of numbers is an int only when every operand is.
ScriptValue MultiplyScriptValues(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32 number = 0.0f;
    s32 tag;                    // the kind of the product so far, an int counting as a float
    s32 isInt = 0;
    Vec4* vector = NULL;
    PaddedQuadratic* quadratic = NULL;
    ScriptFloatPair* pair = NULL;
    ScriptMatrix* matrix = NULL;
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
        vector = AcquireVectorPayload();
        tag = SCRIPT_TAG_VECTOR;
        *vector = *args[0].vector;
        break;
    case SCRIPT_TAG_MATRIX:
        matrix = (ScriptMatrix*)AcquireMatrixPayload();
        tag = SCRIPT_TAG_MATRIX;
        *matrix = *args[0].matrixRows;
        break;
    case SCRIPT_TAG_QUADRATIC:
        quadratic = AcquireQuadraticPayload();
        tag = SCRIPT_TAG_QUADRATIC;
        *quadratic = *args[0].quadratic;
        break;
    case SCRIPT_TAG_FLOAT_PAIR:
        pair = AcquirePairPayload();
        tag = SCRIPT_TAG_FLOAT_PAIR;
        *pair = *args[0].pair;
        break;
    }
    for (ScriptCell* operand = GetRestOperands(args); operand; operand = operand->next) {
        switch (tag) {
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
                vector = AcquireVectorPayload();
                tag = SCRIPT_TAG_VECTOR;
                u128 scale = Vu0::Scalar(number);
                Vu0::Q(*vector) = Vu0::MulX(Vu0::Q(*operand->value.vector), scale);
                break;
            }
            case SCRIPT_TAG_MATRIX:
                matrix = (ScriptMatrix*)AcquireMatrixPayload();
                tag = SCRIPT_TAG_MATRIX;
                *matrix = ScaledMatrix(operand->value.matrixRows, Vu0::ScalarInGpr(number));
                break;
            case SCRIPT_TAG_QUADRATIC:
                quadratic = AcquireQuadraticPayload();
                tag = SCRIPT_TAG_QUADRATIC;
                StoreScaledQuadword(quadratic, number, operand->value.quadratic);
                break;
            case SCRIPT_TAG_FLOAT_PAIR: {
                pair = AcquirePairPayload();
                tag = SCRIPT_TAG_FLOAT_PAIR;
                ScriptFloatPair* source = operand->value.pair;
                pair->v[0] = source->v[0] * number;
                pair->v[1] = source->v[1] * number;
                break;
            }
            }
            break;
        case SCRIPT_TAG_VECTOR:
            switch (operand->value.tag) {
            case SCRIPT_TAG_INT:
                Vu0::Q(*vector) = Vu0::MulX(Vu0::Q(*vector), Vu0::Scalar((f32)operand->value.i));
                break;
            case SCRIPT_TAG_FLOAT:
                Vu0::Q(*vector) = Vu0::MulX(Vu0::Q(*vector), Vu0::LoadScalar(operand->value.f));
                break;
            }
            break;
        case SCRIPT_TAG_MATRIX:
            switch (operand->value.tag) {
            case SCRIPT_TAG_INT:
                *matrix = ScaledMatrix(matrix, Vu0::ScalarInGpr((f32)operand->value.i));
                break;
            case SCRIPT_TAG_FLOAT:
                *matrix = ScaledMatrix(matrix, Vu0::LoadScalarInGpr(operand->value.f));
                break;
            case SCRIPT_TAG_VECTOR:
                vector = AcquireVectorPayload();
                tag = SCRIPT_TAG_VECTOR;
                TransformByMatrixWithW((const Mat4A*)matrix, operand->value.vector, 1.0f, vector);
                break;
            case SCRIPT_TAG_MATRIX: {
                ScriptMatrix product;
                *(Mat4A*)&product = MultiplyMatrices(*(Mat4A*)matrix, *operand->value.matrix);
                *matrix = product;
                break;
            }
            }
            break;
        case SCRIPT_TAG_QUADRATIC:
            switch (operand->value.tag) {
            case SCRIPT_TAG_INT:
                StoreScaledQuadword(quadratic, (f32)operand->value.i, quadratic);
                break;
            case SCRIPT_TAG_FLOAT:
                StoreScaledQuadword(quadratic, operand->value.f, quadratic);
                break;
            }
            break;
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
    switch (tag) {
    case SCRIPT_TAG_FLOAT:
        if (isInt) {
            SetScriptValueInt(&result, (s32)number);
        } else {
            SetScriptValueFloat(&result, number);
        }
        break;
    case SCRIPT_TAG_VECTOR:
        SetScriptValueVector(&result, vector);
        // The matrix that transformed the vector was a copy.
        if (matrix) {
            FreeMatrixPayload(matrix);
        }
        break;
    case SCRIPT_TAG_MATRIX:
        SetScriptValueMatrix(&result, (Mat4A*)matrix);
        break;
    case SCRIPT_TAG_QUADRATIC:
        SetScriptValueQuadratic(&result, quadratic);
        break;
    case SCRIPT_TAG_FLOAT_PAIR:
        SetScriptValuePair(&result, pair);
        break;
    }
    return result;
}

// (/ a b...): divides a number, vector, quadratic, matrix or pair by each further operand, all
// numbers. The quotient of ints is an int, truncated once at the end.
ScriptValue DivideScriptValues(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32 number = 0.0f;
    s32 tag = args[0].tag;
    Vec4* vector = NULL;
    PaddedQuadratic* quadratic = NULL;
    s32 isInt = 0;
    ScriptFloatPair* pair = NULL;
    ScriptMatrix* matrix = NULL;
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
        vector = AcquireVectorPayload();
        *vector = *args[0].vector;
        break;
    case SCRIPT_TAG_MATRIX:
        matrix = (ScriptMatrix*)AcquireMatrixPayload();
        *matrix = *args[0].matrixRows;
        break;
    case SCRIPT_TAG_QUADRATIC:
        quadratic = AcquireQuadraticPayload();
        *quadratic = *args[0].quadratic;
        break;
    case SCRIPT_TAG_FLOAT_PAIR:
        pair = AcquirePairPayload();
        *pair = *args[0].pair;
        break;
    }
    for (ScriptCell* operand = GetRestOperands(args); operand; operand = operand->next) {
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
            case SCRIPT_TAG_INT:
                *matrix = ScaledMatrix(matrix, Vu0::ScalarInGpr(1.0f / (f32)operand->value.i));
                break;
            case SCRIPT_TAG_FLOAT:
                *matrix = ScaledMatrix(matrix, Vu0::ScalarInGpr(1.0f / operand->value.f));
                break;
            }
            break;
        case SCRIPT_TAG_QUADRATIC:
            switch (operand->value.tag) {
            case SCRIPT_TAG_INT:
                StoreScaledQuadword(quadratic, 1.0f / (f32)operand->value.i, quadratic);
                break;
            case SCRIPT_TAG_FLOAT:
                StoreScaledQuadword(quadratic, 1.0f / operand->value.f, quadratic);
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
    switch (tag) {
    case SCRIPT_TAG_FLOAT:
        if (isInt) {
            SetScriptValueInt(&result, (s32)number);
        } else {
            SetScriptValueFloat(&result, number);
        }
        break;
    case SCRIPT_TAG_VECTOR:
        SetScriptValueVector(&result, vector);
        break;
    case SCRIPT_TAG_MATRIX:
        SetScriptValueMatrix(&result, (Mat4A*)matrix);
        break;
    case SCRIPT_TAG_QUADRATIC:
        SetScriptValueQuadratic(&result, quadratic);
        break;
    case SCRIPT_TAG_FLOAT_PAIR:
        SetScriptValuePair(&result, pair);
        break;
    }
    return result;
}

// The result of a built-in that returns none.
static inline ScriptValue ReturnScriptNothing()
{
    ScriptValue result;
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// (print value) and (print value...): the scripts' debugging output, compiled out of this build.
ScriptValue PrintScriptValue(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return ReturnScriptNothing();
}

ScriptValue PrintScriptValues(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return ReturnScriptNothing();
}

// Accepts any value and returns nothing.
ScriptValue DiscardScriptArgument(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return ReturnScriptNothing();
}

// (= a b), for two numbers.
// Bug: compares their words, so an int and a float of the same value are equal only at 0.
ScriptValue AreScriptNumbersEqual(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].i == args[1].i);
    return result;
}

enum ScriptNumberComparison {
    SCRIPT_COMPARE_LESS = 0,
    SCRIPT_COMPARE_LESS_OR_EQUAL = 1,
    SCRIPT_COMPARE_GREATER = 2,
    SCRIPT_COMPARE_GREATER_OR_EQUAL = 3
};

// Compares two numbers of either kind.
ScriptValue CompareScriptNumbers(ScriptValue* args, s32 comparison)
{
    f32 numbers[2];
    ScriptValue result;
    for (s32 i = 0; i < 2; i++) {
        if (args[i].tag == SCRIPT_TAG_FLOAT) {
            numbers[i] = args[i].f;
        } else {
            numbers[i] = (f32)args[i].i;
        }
    }
    switch (comparison) {
    case SCRIPT_COMPARE_LESS:
        SetScriptValueBool(&result, numbers[0] < numbers[1]);
        break;
    case SCRIPT_COMPARE_LESS_OR_EQUAL:
        SetScriptValueBool(&result, numbers[0] <= numbers[1]);
        break;
    case SCRIPT_COMPARE_GREATER:
        SetScriptValueBool(&result, numbers[0] > numbers[1]);
        break;
    case SCRIPT_COMPARE_GREATER_OR_EQUAL:
        SetScriptValueBool(&result, numbers[0] >= numbers[1]);
        break;
    }
    return result;
}

// (< a b)
ScriptValue IsScriptNumberLess(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CompareScriptNumbers(args, SCRIPT_COMPARE_LESS);
}

// (<= a b)
ScriptValue IsScriptNumberLessOrEqual(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CompareScriptNumbers(args, SCRIPT_COMPARE_LESS_OR_EQUAL);
}

// (> a b)
ScriptValue IsScriptNumberGreater(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CompareScriptNumbers(args, SCRIPT_COMPARE_GREATER);
}

// (>= a b)
ScriptValue IsScriptNumberGreaterOrEqual(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CompareScriptNumbers(args, SCRIPT_COMPARE_GREATER_OR_EQUAL);
}

// (eqv? a b): whether two ints, bools, symbols, lists, functions or objects are the same one.
// Bug: returns an undefined result for two floats, vectors or other payloads of the same kind.
ScriptValue AreScriptValuesIdentical(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 identical;
    ScriptValue* first = &args[0];
    ScriptValue* second = &args[1];
    if (first->tag != second->tag) {
        identical = 0;
    } else {
        switch (first->tag) {
        case SCRIPT_TAG_INT:
        case SCRIPT_TAG_BOOL ... SCRIPT_TAG_METHOD:
            identical = first->i == second->i;
            break;
        case SCRIPT_TAG_EMPTY_LIST ... SCRIPT_TAG_INT - 1:
        case SCRIPT_TAG_NOTHING:
            identical = 1;
            break;
        }
    }
    SetScriptValueBool(&result, identical);
    return result;
}

// Whether two values are equal, comparing lists item by item and closures by their number of
// parameters, scope and body.
// Bug: returns an undefined result for two floats, vectors or other payloads of the same kind.
ScriptValue CompareScriptValues(ScriptValue* a, ScriptValue* b)
{
    ScriptValue result;
    s32 equal;
    if (a->tag != b->tag) {
        equal = 0;
    } else {
        switch (a->tag) {
        case SCRIPT_TAG_LIST: {
            ScriptCell* cellA = a->list;
            ScriptCell* cellB = b->list;
            if (cellA == cellB) {
                equal = 1;
            } else if ((cellA->next == NULL) != (cellB->next == NULL)) {
                equal = 0;
            } else {
                ScriptValue partsEqual;
                partsEqual = CompareScriptValues(&cellA->value, &cellB->value);
                if (partsEqual.i == 0) {
                    equal = 0;
                } else if (!cellA->next) {
                    equal = 1;
                } else {
                    ScriptValue tailA;
                    ScriptValue tailB;
                    SetScriptValueList(&tailA, cellA->next);
                    SetScriptValueList(&tailB, cellB->next);
                    partsEqual = CompareScriptValues(&tailA, &tailB);
                    equal = partsEqual.i;
                }
            }
            break;
        }
        case SCRIPT_TAG_CLOSURE: {
            ScriptClosure* closureA = a->closure;
            ScriptClosure* closureB = b->closure;
            if (closureA == closureB) {
                equal = 1;
            } else if (closureA->paramCount != closureB->paramCount || closureA->takesRest != closureB->takesRest
                       || closureA->scope != closureB->scope) {
                equal = 0;
            } else {
                ScriptValue bodyA;
                ScriptValue bodyB;
                ScriptValue bodiesEqual;
                SetScriptValueList(&bodyA, closureA->body);
                SetScriptValueList(&bodyB, closureB->body);
                bodiesEqual = CompareScriptValues(&bodyA, &bodyB);
                equal = bodiesEqual.i;
            }
            break;
        }
        case SCRIPT_TAG_INT:
        case SCRIPT_TAG_BOOL:
        case SCRIPT_TAG_SYMBOL:
        case SCRIPT_TAG_BUILTIN:
        case SCRIPT_TAG_OBJECT:
            equal = a->i == b->i;
            break;
        case SCRIPT_TAG_METHOD: {
            ScriptBoundMethod* methodA = a->method;
            ScriptBoundMethod* methodB = b->method;
            if (methodA == methodB) {
                equal = 1;
            } else {
                equal = methodA->self == methodB->self && methodA->fn == methodB->fn;
            }
            break;
        }
        case SCRIPT_TAG_FLOAT ... SCRIPT_TAG_FLOAT_TRIPLE:
            break;
        case SCRIPT_TAG_EMPTY_LIST ... SCRIPT_TAG_INT - 1:
        case SCRIPT_TAG_NOTHING:
            equal = 1;
            break;
        }
    }
    SetScriptValueBool(&result, equal);
    return result;
}

// (equal? a b): CompareScriptValues.
ScriptValue AreScriptValuesDeeplyEqual(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CompareScriptValues(&args[0], &args[1]);
}

// The tests of a value's kind.
ScriptValue IsScriptBool(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_BOOL);
    return result;
}

ScriptValue IsScriptNumber(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_INT || args[0].tag == SCRIPT_TAG_FLOAT);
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

ScriptValue IsScriptSymbol(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_SYMBOL);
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

ScriptValue IsScriptQuadratic(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_QUADRATIC);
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

ScriptValue IsScriptObject(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_OBJECT);
    return result;
}

// Whether the value is the null object, which the searches for an object return when they find none.
ScriptValue IsScriptNullObject(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_OBJECT && args[0].p == NULL);
    return result;
}

ScriptValue IsScriptMethod(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_METHOD);
    return result;
}

// Whether the value is a closure or a built-in.
ScriptValue IsScriptFunction(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 tag = args[0].tag;
    SetScriptValueBool(&result, tag == SCRIPT_TAG_CLOSURE || tag == SCRIPT_TAG_BUILTIN);
    return result;
}

// (nearly-equal? a b tolerance): AreFloatsNearlyEqual.
ScriptValue AreScriptNumbersNearlyEqual(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32 numbers[3];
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

// (not value): true only for the bool false.
ScriptValue IsScriptFalse(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueBool(&result, args[0].tag == SCRIPT_TAG_BOOL && args[0].i == 0);
    return result;
}

// (cons item list): the list with the item in front of it.
ScriptValue PrependScriptListItem(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptCell* cell = NewScriptCell();
    cell->value = args[0];
    ScriptValue* list = &args[1];
    if (list->tag == SCRIPT_TAG_EMPTY_LIST) {
        cell->next = NULL;
    } else if (list->tag == SCRIPT_TAG_LIST) {
        cell->next = list->list;
    }
    SetScriptValueList(&result, cell);
    return result;
}

// (car list): the first item.
ScriptValue GetScriptListHead(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    result = args[0].list->value;
    return result;
}

// (cdr list): the list without its first item.
ScriptValue GetScriptListTail(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptCell* tail = args[0].list->next;
    if (tail) {
        SetScriptValueList(&result, tail);
    } else {
        SetScriptValueTag(&result, SCRIPT_TAG_EMPTY_LIST);
    }
    return result;
}

// Replaces the first item of the list args[0], or all that follows it, with args[1].
ScriptValue SetScriptListCell(s32 count, ScriptValue* args, ScriptScope* scope, s32 builtin)
{
    ScriptValue result;
    ScriptCell* cell = args[0].list;
    if (builtin == SCRIPT_BUILTIN_SET_LIST_HEAD) {
        cell->value = args[1];
    } else if (args[1].tag == SCRIPT_TAG_LIST) {
        cell->next = args[1].list;
    } else {
        cell->next = NULL;
    }
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// (set-car! list item)
ScriptValue SetScriptListHead(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return SetScriptListCell(count, args, scope, SCRIPT_BUILTIN_SET_LIST_HEAD);
}

// (set-cdr! list tail)
ScriptValue SetScriptListTail(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return SetScriptListCell(count, args, scope, SCRIPT_BUILTIN_SET_LIST_TAIL);
}

// (length list)
ScriptValue GetScriptListLength(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 length = 0;
    if (args[0].tag == SCRIPT_TAG_LIST) {
        for (ScriptCell* cell = args[0].list; cell; cell = cell->next) {
            length++;
        }
    }
    SetScriptValueInt(&result, length);
    return result;
}

// (list-ref list index): the item at the index, from 0, or the empty list when there is none.
ScriptValue GetScriptListItem(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueTag(&result, SCRIPT_TAG_EMPTY_LIST);
    if (args[0].tag == SCRIPT_TAG_LIST) {
        ScriptValue* index = &args[1];
        s32 i = 0;
        for (ScriptCell* cell = args[0].list; cell; cell = cell->next) {
            if (i == index->i) {
                result = cell->value;
                break;
            }
            i++;
        }
    }
    return result;
}

// (member? item list): whether the list has an item equal to `item`.
ScriptValue IsScriptListMember(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue found;
    ScriptValue equal;
    ScriptValue compared[2];
    SetScriptValueBool(&found, 0);
    if (args[1].tag == SCRIPT_TAG_LIST) {
        compared[0] = args[0];
        for (ScriptCell* cell = args[1].list; cell; cell = cell->next) {
            compared[1] = cell->value;
            equal = AreScriptValuesDeeplyEqual(2, compared, scope);
            if (equal.tag == SCRIPT_TAG_BOOL && equal.i != 0) {
                SetScriptValueBool(&found, 1);
                break;
            }
        }
    }
    return found;
}

// (list item...): the arguments already come as a list.
ScriptValue MakeScriptList(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return args[0];
}

// (append list...): the items of all the lists in one. The last list is shared with the result, not
// copied.
ScriptValue AppendScriptLists(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    if (args[0].tag == SCRIPT_TAG_EMPTY_LIST) {
        return args[0];
    }
    ScriptCell* head = NULL;
    ScriptCell* last;
    for (ScriptCell* argument = args[0].list; argument; argument = argument->next) {
        if (argument->value.tag == SCRIPT_TAG_LIST) {
            ScriptCell* cells;
            if (argument->next) {
                cells = NewScriptCell();
                CopyScriptList(argument->value.list, cells, NULL);
            } else {
                cells = argument->value.list;
            }
            if (!head) {
                head = NewScriptCell();
                SetScriptValueList(&head->value, cells);
            } else {
                last->next = cells;
            }
            last = cells;
            while (last->next) {
                last = last->next;
            }
        }
    }
    if (head) {
        SetScriptValueList(&result, head->value.list);
    } else {
        result.tag = SCRIPT_TAG_EMPTY_LIST;
    }
    return result;
}

// map, filter and for-each call a function on each item of a list by evaluating the expression
// ((quote function) (quote item)), built once from the cells of `call` and two from the pool:
// call[0] is the expression, call[1] and call[2] its items, call[3] and call[4] their quote
// operators, and `operands` holds the function and the item, replaced for each call.

// (map function list): the list of the function's results.
ScriptValue MapScriptList(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptCell call[5];
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        result = args[1];
    } else {
        ScriptCell* results = NewScriptCell();
        ScriptCell* operands[2];
        ScriptCell* last;
        results->value.tag = SCRIPT_TAG_LIST;
        for (u32 i = 0; i < 2; i++) {
            operands[i] = NewScriptCell();
        }
        SetScriptValueList(&call[0].value, &call[1]);
        call[0].next = NULL;
        SetScriptValueList(&call[1].value, &call[3]);
        call[1].next = &call[2];
        SetScriptValueList(&call[2].value, &call[4]);
        call[2].next = NULL;
        call[3].value.tag = SCRIPT_FORM_QUOTE;
        call[3].next = operands[0];
        operands[0]->value = args[0];
        call[4].value.tag = SCRIPT_FORM_QUOTE;
        call[4].next = operands[1];
        ScriptValue* list = &args[1];
        for (ScriptCell* item = list->list; item; item = item->next) {
            ScriptCell* cell = NewScriptCell();
            operands[1]->value = item->value;
            cell->value = EvalScriptExpression(&call[0], scope);
            if (!results->value.list) {
                SetScriptValueList(&results->value, cell);
            } else {
                last->next = cell;
            }
            last = cell;
        }
        SetScriptValueList(&result, results->value.list);
    }
    return result;
}

// (filter function list): the list of the items the function returns true for.
ScriptValue FilterScriptList(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptCell call[5];
    ScriptCell* operands[2];
    ScriptValue answer;
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        result = args[1];
    } else {
        ScriptCell* kept = NULL;
        ScriptCell* last;
        for (u32 i = 0; i < 2; i++) {
            operands[i] = NewScriptCell();
        }
        SetScriptValueList(&call[0].value, &call[1]);
        call[0].next = NULL;
        SetScriptValueList(&call[1].value, &call[3]);
        call[1].next = &call[2];
        SetScriptValueList(&call[2].value, &call[4]);
        call[2].next = NULL;
        call[3].value.tag = SCRIPT_FORM_QUOTE;
        call[3].next = operands[0];
        operands[0]->value = args[0];
        call[4].value.tag = SCRIPT_FORM_QUOTE;
        call[4].next = operands[1];
        ScriptValue* list = &args[1];
        for (ScriptCell* item = list->list; item; item = item->next) {
            operands[1]->value = item->value;
            answer = EvalScriptExpression(&call[0], scope);
            if (answer.tag == SCRIPT_TAG_BOOL && answer.i != 0) {
                ScriptCell* cell = NewScriptCell();
                cell->value = item->value;
                if (!kept) {
                    kept = NewScriptCell();
                    SetScriptValueList(&kept->value, cell);
                } else {
                    last->next = cell;
                }
                last = cell;
            }
        }
        if (kept) {
            SetScriptValueList(&result, kept->value.list);
        } else {
            result.tag = SCRIPT_TAG_EMPTY_LIST;
        }
    }
    return result;
}

// (for-each function list): calls the function for its effects.
// Bug: the last call's result is overwritten without releasing its reference, so a vector or other payload it
// holds keeps its pool slot until the pools are set up again.
ScriptValue ForEachScriptListItem(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptCell call[5];
    if (args[1].tag == SCRIPT_TAG_LIST) {
        ScriptCell* operands[2];
        for (u32 i = 0; i < 2; i++) {
            operands[i] = NewScriptCell();
        }
        SetScriptValueList(&call[0].value, &call[1]);
        call[0].next = NULL;
        SetScriptValueList(&call[1].value, &call[3]);
        call[1].next = &call[2];
        SetScriptValueList(&call[2].value, &call[4]);
        call[2].next = NULL;
        call[3].value.tag = SCRIPT_FORM_QUOTE;
        call[3].next = operands[0];
        operands[0]->value = args[0];
        call[4].value.tag = SCRIPT_FORM_QUOTE;
        call[4].next = operands[1];
        ScriptValue* list = &args[1];
        for (ScriptCell* item = list->list; item; item = item->next) {
            operands[1]->value = item->value;
            result = EvalScriptExpression(&call[0], scope);
        }
    }
    result.tag = SCRIPT_TAG_NOTHING;
    return result;
}

// (evaluate expression): evaluates a value as an expression, in the scope of the call.
ScriptValue EvalScriptArgument(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptCell* expression = NewScriptCell();
    expression->value = args[0];
    result = EvalScriptExpression(expression, scope);
    return result;
}

// (vector x y z)
ScriptValue MakeScriptVector(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec4* vector = AcquireVectorPayload();
    f32* components = &vector->x;
    for (s32 i = 0; i < 3; i++) {
        result = ConvertScriptValueToFloat(&args[i]);
        components[i] = result.f;
    }
    SetScriptValueVector(&result, vector);
    return result;
}

// (matrix row...) with three or four vectors, or (matrix number...) with the nine numbers of a
// rotation or all sixteen, row by row. The rest is taken from the identity matrix.
ScriptValue MakeScriptMatrix(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Mat4A* matrix = AcquireMatrixPayload();
    ScriptCell* argument = args[0].list;
    switch (count) {
    case 3:
    case 4:
        ClearMatrixTranslation(matrix);
        for (s32 row = 0; row < count; row++) {
            *(Vec4*)matrix->m[row] = *argument->value.vector;
            argument = argument->next;
        }
        break;
    case 9:
        ClearMatrixTranslation(matrix);
    case 16: {
        s32 size = count == 9 ? 3 : 4;
        for (s32 row = 0; row < size; row++) {
            for (s32 column = 0; column < size; column++) {
                result = ConvertScriptValueToFloat(&argument->value);
                matrix->m[row][column] = result.f;
                argument = argument->next;
            }
        }
        break;
    }
    }
    SetScriptValueMatrix(&result, matrix);
    return result;
}

// (set-music-param index value): SetMusicParam.
ScriptValue SetScriptLevelMusicParam(s32 count, ScriptValue* args, ScriptScope* scope)
{
    SetMusicParam(args[0].i, args[1].i);
    return ReturnScriptNothing();
}

// (quadratic c0 c1 c2)
ScriptValue MakeScriptQuadratic(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    PaddedQuadratic* quadratic = AcquireQuadraticPayload();
    for (s32 i = 0; i < 3; i++) {
        result = ConvertScriptValueToFloat(&args[i]);
        quadratic->c[i] = result.f;
    }
    SetScriptValueQuadratic(&result, quadratic);
    return result;
}

// (pair first second)
ScriptValue MakeScriptFloatPair(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptFloatPair* pair = AcquirePairPayload();
    result = ConvertScriptValueToFloat(&args[0]);
    pair->v[0] = result.f;
    result = ConvertScriptValueToFloat(&args[1]);
    pair->v[1] = result.f;
    SetScriptValuePair(&result, pair);
    return result;
}

// (triple first second third)
ScriptValue MakeScriptFloatTriple(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptFloatTriple* triple = AcquireTriplePayload();
    result = ConvertScriptValueToFloat(&args[0]);
    triple->v[0] = result.f;
    result = ConvertScriptValueToFloat(&args[1]);
    triple->v[1] = result.f;
    result = ConvertScriptValueToFloat(&args[2]);
    triple->v[2] = result.f;
    SetScriptValueTriple(&result, triple);
    return result;
}

// (element value index): a component of a vector, quadratic, pair or triple, or a row of a matrix.
// (element matrix row column) returns one element of a matrix.
ScriptValue GetScriptElement(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptCell* index = args[1].list;
    switch (args[0].tag) {
    case SCRIPT_TAG_VECTOR:
        SetScriptValueFloat(&result, args[0].triple->v[index->value.i]);
        break;
    case SCRIPT_TAG_MATRIX: {
        s32 rowIndex = index->value.i;
        ScriptMatrixRow* row;
        if (count == 2) {
            row = (ScriptMatrixRow*)AcquireVectorPayload();
            *row = args[0].matrixRows->row[rowIndex];
            SetScriptValueVector(&result, (Vec4*)row);
        } else {
            index = index->next;
            row = &args[0].matrixRows->row[rowIndex];
            SetScriptValueFloat(&result, row->v[index->value.i]);
        }
        break;
    }
    case SCRIPT_TAG_QUADRATIC:
        SetScriptValueFloat(&result, args[0].quadratic->c[index->value.i]);
        break;
    case SCRIPT_TAG_FLOAT_PAIR:
        SetScriptValueFloat(&result, index->value.i == 0 ? args[0].pair->v[0] : args[0].pair->v[1]);
        break;
    case SCRIPT_TAG_FLOAT_TRIPLE:
        switch (index->value.i) {
        case 0:
            SetScriptValueFloat(&result, args[0].triple->v[0]);
            break;
        case 1:
            SetScriptValueFloat(&result, args[0].triple->v[1]);
            break;
        case 2:
            SetScriptValueFloat(&result, args[0].triple->v[2]);
            break;
        }
        break;
    }
    return result;
}

// (set-random-seed number)
ScriptValue SetScriptRandomSeed(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    if (args[0].tag == SCRIPT_TAG_INT) {
        SeedRandom(args[0].i);
    } else {
        SeedRandom((s32)args[0].f);
    }
    result.tag = SCRIPT_TAG_NOTHING;
    return result;
}

// (random low high): a random float between two numbers.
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

// Calls a function of g_scriptMathFunctions on a number of either kind.
ScriptValue CallScriptMathFunction(ScriptValue* arg, s32 function)
{
    ScriptValue result;
    f32 number = arg->tag == SCRIPT_TAG_FLOAT ? arg->f : (f32)arg->i;
    SetScriptValueFloat(&result, g_scriptMathFunctions[function](number));
    return result;
}

// (sqrt number)
ScriptValue GetScriptSquareRoot(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CallScriptMathFunction(&args[0], SCRIPT_MATH_SQUARE_ROOT);
}

// (sin angle)
ScriptValue GetScriptSine(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CallScriptMathFunction(&args[0], SCRIPT_MATH_SINE);
}

// (cos angle)
ScriptValue GetScriptCosine(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CallScriptMathFunction(&args[0], SCRIPT_MATH_COSINE);
}

// (tan angle)
ScriptValue GetScriptTangent(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CallScriptMathFunction(&args[0], SCRIPT_MATH_TANGENT);
}

// (asin number)
ScriptValue GetScriptArcsine(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CallScriptMathFunction(&args[0], SCRIPT_MATH_ARCSINE);
}

// (acos number)
ScriptValue GetScriptArccosine(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CallScriptMathFunction(&args[0], SCRIPT_MATH_ARCCOSINE);
}

// (atan number)
ScriptValue GetScriptArctangent(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CallScriptMathFunction(&args[0], SCRIPT_MATH_ARCTANGENT);
}

// (wrap-angle angle): the angle brought into -pi to pi.
ScriptValue WrapScriptAngle(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return CallScriptMathFunction(&args[0], SCRIPT_MATH_WRAP_ANGLE);
}

// (atan2 y x)
ScriptValue GetScriptArctangentOfRatio(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32 numbers[2];
    for (s32 i = 0; i < 2; i++) {
        if (args[i].tag == SCRIPT_TAG_FLOAT) {
            numbers[i] = args[i].f;
        } else {
            numbers[i] = (f32)args[i].i;
        }
    }
    SetScriptValueFloat(&result, ArctangentOfRatio(numbers[0], numbers[1]));
    return result;
}

// (dot a b)
ScriptValue GetScriptDotProduct(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueFloat(&result, Vu0::ToFloat(Vu0::Dot(Vu0::Q(*args[0].vector), Vu0::Q(*args[1].vector))));
    return result;
}

// (cross a b)
ScriptValue GetScriptCrossProduct(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec4* product = AcquireVectorPayload();
    Vu0::Q(*product) = Vu0::Cross(Vu0::Q(*args[0].vector), Vu0::Q(*args[1].vector));
    SetScriptValueVector(&result, product);
    return result;
}

// (length-of vector)
ScriptValue GetScriptVectorLength(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueFloat(&result, Vu0::ToFloat(Vu0::Length(Vu0::Q(*args[0].vector))));
    return result;
}

// (distance a [b]): the distance between two points, or from the origin to the first.
ScriptValue GetScriptDistance(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        SetScriptValueFloat(&result, Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(*args[0].vector), Vu0::Q(g_zeroVector)))));
    } else {
        SetScriptValueFloat(&result, Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(*args[0].vector),
                                                                       Vu0::Q(*args[1].list->value.vector)))));
    }
    return result;
}

// (distance-squared a [b]): the square of `distance`, without a square root.
ScriptValue GetScriptDistanceSquared(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        u128 difference = Vu0::Sub(Vu0::Q(*args[0].vector), Vu0::Q(g_zeroVector));
        SetScriptValueFloat(&result, Vu0::ToFloat(Vu0::Dot(difference, difference)));
    } else {
        u128 difference = Vu0::Sub(Vu0::Q(*args[0].vector), Vu0::Q(*args[1].list->value.vector));
        SetScriptValueFloat(&result, Vu0::ToFloat(Vu0::Dot(difference, difference)));
    }
    return result;
}

// Shorter vectors than this have no usable direction.
#define SCRIPT_NORMALIZE_MIN_LENGTH 0.0001f

// (normalize vector [fallback]): the unit vector in the vector's direction. For a vector too
// short to have one it returns the fallback, or the zero vector.
ScriptValue NormalizeScriptVector(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec4* out = AcquireVectorPayload();
    u128 vector = Vu0::Q(*args[0].vector);
    Vu0::Q(*out) = vector;
    if (args[1].tag == SCRIPT_TAG_EMPTY_LIST) {
        const Vec4* fallback = &g_zeroVector;
        u128 length = Vu0::Length(vector);
        if (Vu0::ToFpuFloat(length) < SCRIPT_NORMALIZE_MIN_LENGTH) {
            *out = *fallback;
        } else {
            Vu0::Q(*out) = Vu0::DivX(vector, length);
        }
    } else {
        Vec4* fallback = args[1].list->value.vector;
        u128 length = Vu0::Length(vector);
        if (Vu0::ToFloat(length) < SCRIPT_NORMALIZE_MIN_LENGTH) {
            *out = *fallback;
        } else {
            Vu0::Q(*out) = Vu0::DivX(vector, length);
        }
    }
    SetScriptValueVector(&result, out);
    return result;
}

// (project vector axis): the part of the vector along the unit vector `axis`.
ScriptValue ProjectScriptVector(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec4* projection = AcquireVectorPayload();
    u128 vector = Vu0::Q(*args[0].vector);
    u128 axis = Vu0::Q(*args[1].vector);
    Vu0::Q(*projection) = Vu0::MulX(axis, Vu0::Dot(vector, axis));
    SetScriptValueVector(&result, projection);
    return result;
}

// (remove-component vector axis): the part of the vector at right angles to the unit vector `axis`.
ScriptValue RemoveScriptVectorComponent(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec4* rest = AcquireVectorPayload();
    u128 vector = Vu0::Q(*args[0].vector);
    u128 axis = Vu0::Q(*args[1].vector);
    Vu0::Q(*rest) = Vu0::Sub(vector, Vu0::MulX(axis, Vu0::Dot(vector, axis)));
    SetScriptValueVector(&result, rest);
    return result;
}

// (ballistic-velocity start target angle [collider]): the velocity that throws something from the
// start to the target (ComputeLaunchVelocityForPitch), under the collider's gravity or, without
// one, the world's. The zero vector when no speed reaches the target.
ScriptValue GetScriptBallisticVelocity(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec4* velocity = AcquireVectorPayload();
    Collider* collider;
    if (args[3].tag == SCRIPT_TAG_EMPTY_LIST) {
        collider = NULL;
    } else {
        collider = (Collider*)args[3].list->value.p;
    }
    Vec4* start = args[0].vector;
    Vec4* target = args[1].vector;
    ComputeLaunchVelocityForPitch(ConvertScriptValueToFloat(&args[2]).f, start, target, velocity, collider);
    SetScriptValueVector(&result, velocity);
    return result;
}

// (axis-angle-between a b): the list (angle axis) of the rotation that turns the first vector to the
// second.
ScriptValue GetScriptAxisAngleBetweenVectors(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptCell* angleCell = NewScriptCell();
    ScriptCell* axisCell = NewScriptCell();
    angleCell->next = axisCell;
    Vec4* axis = AcquireVectorPayload();
    SetScriptValueVector(&axisCell->value, axis);
    SetScriptValueFloat(&angleCell->value, ComputeAngleBetweenVectors(args[0].vector, args[1].vector, axis));
    SetScriptValueList(&result, angleCell);
    return result;
}

// (transpose matrix)
ScriptValue TransposeScriptMatrix(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Mat4A* matrix = AcquireMatrixPayload();
    CopyTransposedMatrix(args[0].matrix, matrix);
    SetScriptValueMatrix(&result, matrix);
    return result;
}

// (invert matrix)
ScriptValue InvertScriptMatrix(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Mat4A* matrix = AcquireMatrixPayload();
    InvertMatrix4x4(args[0].matrix, matrix);
    SetScriptValueMatrix(&result, matrix);
    return result;
}

// (multiply-inverse frame matrix): MultiplyInverseFrameByMatrix.
ScriptValue MultiplyScriptInverseByMatrix(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Mat4A* matrix = AcquireMatrixPayload();
    MultiplyInverseFrameByMatrix(args[0].matrix, args[1].matrix, matrix);
    SetScriptValueMatrix(&result, matrix);
    return result;
}

// (interpolate-rotation from to weight): the rotation `weight` of the way from one matrix's
// rotation to the other's, turning about a single axis. The weight must be a float.
ScriptValue InterpolateScriptRotation(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Mat3 delta;
    Vec4 axis;
    f32 angle;
    Mat4A* matrix = AcquireMatrixPayload();
    ComputeTurnBetweenRotations(args[0].rotation, args[1].rotation, &delta);
    ConvertMatrixToAxisAngle(&delta, &angle, &axis);
    BuildAxisAngleMatrix(&axis, angle * args[2].f, &delta);
    MulRotationInto((Mat3*)matrix, delta, *args[0].rotation);
    ClearMatrixTranslation(matrix);
    SetScriptValueMatrix(&result, matrix);
    return result;
}

// (matrix-translation matrix): its fourth row.
ScriptValue GetScriptMatrixTranslation(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec4* translation = AcquireVectorPayload();
    *translation = *(const Vec4*)args[0].matrix->m[3];
    SetScriptValueVector(&result, translation);
    return result;
}

// (matrix-rotation matrix): the matrix without its translation.
ScriptValue GetScriptMatrixRotation(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Mat4A* matrix = AcquireMatrixPayload();
    *matrix = *args[0].matrix;
    ClearMatrixTranslation(matrix);
    SetScriptValueMatrix(&result, matrix);
    return result;
}

// (matrix-euler-angles matrix): its rotation's angles, as a vector (ConvertMatrixToEulerAngles).
ScriptValue GetScriptMatrixEulerAngles(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec4* angles = AcquireVectorPayload();
    ConvertMatrixToEulerAngles(args[0].rotation, angles);
    SetScriptValueVector(&result, angles);
    return result;
}

// (matrix-axis-angle matrix): the list (angle axis) of its rotation.
ScriptValue GetScriptMatrixAxisAngle(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    f32 angle;
    ScriptCell* angleCell = NewScriptCell();
    ScriptCell* axisCell = NewScriptCell();
    Vec4* axis = AcquireVectorPayload();
    SetScriptValueVector(&axisCell->value, axis);
    angleCell->next = axisCell;
    ConvertMatrixToAxisAngle(args[0].rotation, &angle, axis);
    SetScriptValueFloat(&angleCell->value, angle);
    SetScriptValueList(&result, angleCell);
    return result;
}

// (look-at from to [up]): the rotation whose x axis points from one point to the other and whose z
// axis is as near as it can be to `up`, the world's z axis when none is given.
ScriptValue MakeScriptLookAtMatrix(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    const Vec4* up;
    if (args[2].tag == SCRIPT_TAG_EMPTY_LIST) {
        up = &g_unitZVector;
    } else {
        up = args[2].list->value.vector;
    }
    u128 direction = Vu0::Sub(Vu0::Q(*args[1].vector), Vu0::Q(*args[0].vector));
    Mat4A* matrix = AcquireMatrixPayload();
    BuildBasisFromXAndZHint((const Vec4*)&direction, up, (Mat3*)matrix);
    ClearMatrixTranslation(matrix);
    SetScriptValueMatrix(&result, matrix);
    return result;
}

// (upright matrix): the matrix turned the shortest way that brings its z axis to the world's
// (RotateMatrixUpright), with its translation kept.
ScriptValue MakeScriptUprightMatrix(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Mat3 upright;
    Mat4A* matrix = AcquireMatrixPayload();
    RotateMatrixUpright(args[0].rotation, NULL, &upright);
    BuildMatrixFromRotationAndTranslation((const Vec4*)args[0].matrix->m[3], &upright, matrix);
    SetScriptValueMatrix(&result, matrix);
    return result;
}

// (evaluate-quadratic coefficients x), the coefficients a quadratic or a triple.
ScriptValue EvalScriptQuadratic(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    PaddedQuadratic* quadratic = args[0].quadratic;
    SetScriptValueFloat(&result, quadratic->Eval(ConvertScriptValueToFloat(&args[1]).f));
    return result;
}

// (evaluate-clamped-quadratic coefficients range x): the quadratic's value kept in the range, a pair.
ScriptValue EvalScriptClampedQuadratic(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    PaddedQuadratic* quadratic = args[0].quadratic;
    ScriptFloatPair* range = args[1].pair;
    SetScriptValueFloat(&result, ClampBetween(quadratic->Eval(ConvertScriptValueToFloat(&args[2]).f), range->v[0], range->v[1]));
    return result;
}

// (fit-quadratic start end middle-x middle): the quadratic that is `start` at 0, `end` at 1 and
// `middle` at `middle-x`.
ScriptValue FitScriptQuadratic(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    PaddedQuadratic* quadratic = AcquireQuadraticPayload();
    {
        ScriptValue startValue = ConvertScriptValueToFloat(&args[0]);
        f32 start = startValue.f;
        ScriptValue endValue = ConvertScriptValueToFloat(&args[1]);
        f32 end = endValue.f;
        ScriptValue middleXValue = ConvertScriptValueToFloat(&args[2]);
        f32 middleX = middleXValue.f;
        ScriptValue middle = ConvertScriptValueToFloat(&args[3]);
        FitQuadraticCurve(quadratic->c, start, end, middleX, middle.f);
    }
    SetScriptValueQuadratic(&result, quadratic);
    return result;
}

// (clamp range number), the range a pair.
ScriptValue ClampScriptNumberToRange(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ValueRange* range = (ValueRange*)args[0].pair;
    SetScriptValueFloat(&result, ClampToRange(range, ConvertScriptValueToFloat(&args[1]).f));
    return result;
}

// (in-range? range number)
ScriptValue IsScriptNumberInRange(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ValueRange* range = (ValueRange*)args[0].pair;
    SetScriptValueBool(&result, IsInsideRange(range, ConvertScriptValueToFloat(&args[1]).f));
    return result;
}

// (float->int number): truncates a float.
ScriptValue ConvertScriptFloatToInt(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueInt(&result, (s32)args[0].f);
    return result;
}

// (ceiling number)
// Bug: a whole number, or any number below -1, comes out one too high.
ScriptValue RoundScriptFloatUp(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueInt(&result, (s32)(args[0].f + 1.0f));
    return result;
}

// (round number)
// Bug: most numbers below -0.5 come out one too high: -2 becomes -1.
ScriptValue RoundScriptFloat(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueInt(&result, (s32)(args[0].f + 0.5f));
    return result;
}

// (truncate number)
ScriptValue TruncateScriptFloat(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueInt(&result, (s32)args[0].f);
    return result;
}

// (abs number), of the number's own kind.
ScriptValue GetScriptAbsoluteValue(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    if (args[0].tag == SCRIPT_TAG_INT) {
        s32 value = args[0].i;
        SetScriptValueInt(&result, value < 0 ? -value : value);
    } else {
        f32 value = args[0].f;
        if (value < 0.0f) {
            value = -value;
        }
        SetScriptValueFloat(&result, value);
    }
    return result;
}

// (max number...): the largest, in its own kind.
ScriptValue GetScriptMaximum(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue best;
    best = args[0];
    for (ScriptCell* other = GetRestOperands(args); other; other = other->next) {
        if (best.tag == SCRIPT_TAG_INT) {
            if (other->value.tag == SCRIPT_TAG_INT) {
                if (best.i < other->value.i) {
                    best = other->value;
                }
            } else if ((f32)best.i < other->value.f) {
                best = other->value;
            }
        } else if (other->value.tag == SCRIPT_TAG_INT) {
            if (best.f < (f32)other->value.i) {
                best = other->value;
            }
        } else {
            f32 number = other->value.f;
            if (best.f < number) {
                best = other->value;
            }
        }
    }
    return best;
}

// (min number...): the smallest, in its own kind.
ScriptValue GetScriptMinimum(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue best;
    best = args[0];
    for (ScriptCell* other = GetRestOperands(args); other; other = other->next) {
        if (best.tag == SCRIPT_TAG_INT) {
            if (other->value.tag == SCRIPT_TAG_INT) {
                if (other->value.i < best.i) {
                    best = other->value;
                }
            } else if (other->value.f < (f32)best.i) {
                best = other->value;
            }
        } else if (other->value.tag == SCRIPT_TAG_INT) {
            if ((f32)other->value.i < best.f) {
                best = other->value;
            }
        } else if (other->value.f < best.f) {
            best = other->value;
        }
    }
    return best;
}

// (remainder a b), of two ints.
ScriptValue GetScriptRemainder(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueInt(&result, args[0].i % args[1].i);
    return result;
}

// (game-time): the game clock in seconds.
ScriptValue GetScriptGameTime(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueFloat(&result, g_gameClock.time);
    return result;
}

// (schedule-call delay function argument...): calls a closure with the arguments once `delay`
// seconds have passed. Adds (delay ((quote function) (quote argument)...)) to the world's list of
// scheduled calls, which RunDueDelayedScriptCalls counts down.
ScriptValue ScheduleScriptCall(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ScriptValue scheduled;
    ScriptCell* entry = NewScriptCell();
    ScriptCell* delay = NewScriptCell();
    ScriptCell* call = NewScriptCell();
    ScriptCell* quoted = NewScriptCell();
    ScriptCell* quote = NewScriptCell();
    ScriptCell* function = NewScriptCell();
    SetScriptValueList(&entry->value, delay);
    SetScriptValueFloat(&delay->value, ConvertScriptValueToFloat(&args[0]).f);
    delay->next = call;
    SetScriptValueList(&call->value, quoted);
    SetScriptValueList(&quoted->value, quote);
    SetScriptValueTag(&quote->value, SCRIPT_FORM_QUOTE);
    quote->next = function;
    SetScriptValueClosure(&function->value, args[1].closure);
    s32 fixedCount = g_scriptBuiltins[SCRIPT_BUILTIN_SCHEDULE_CALL].argCount;
    if (fixedCount < count) {
        ScriptCell* argument = args[fixedCount].list;
        ScriptCell* previous = quoted;
        while (argument) {
            quoted = NewScriptCell();
            quote = NewScriptCell();
            SetScriptValueList(&quoted->value, quote);
            SetScriptValueTag(&quote->value, SCRIPT_FORM_QUOTE);
            quote->next = argument;
            previous->next = quoted;
            ScriptCell* following = argument->next;
            argument->next = NULL;
            argument = following;
            previous = quoted;
        }
    }
    LookupScriptVariable(g_currentWorld->scriptScope, g_currentWorld->scheduledCallsKey, 0, &scheduled);
    if (scheduled.tag == SCRIPT_TAG_LIST) {
        entry->next = scheduled.list;
    }
    SetScriptValueList(&scheduled, entry);
    AssignScriptVariable(g_currentWorld->scriptScope, g_currentWorld->scheduledCallsKey, &scheduled);
    return result;
}

// (set-event-timer object seconds): puts off the object's next update event (SuppressScriptEvent).
ScriptValue SetScriptObjectEventTimer(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    PlacedObject* object = args[0].placed;
    f32 seconds = ConvertScriptValueToFloat(&args[1]).f;
    object->eventTimer = seconds;
    return result;
}

// The body of the four built-ins for an object's properties: reads or writes the property of the
// object args[0] with the id args[1], the new value being args[2].
ScriptValue DispatchScriptObjectProperty(s32 count, ScriptValue* args, ScriptScope* scope, s32 builtin)
{
    ScriptValue result;
    BaseObject* object = args[0].object;
    s32 id = args[1].i;
    switch (builtin) {
    case SCRIPT_BUILTIN_ADD_OBJECT_PROPERTY:
        result = AddCustomObjectProperty(object, id, &args[2]);
        break;
    case SCRIPT_BUILTIN_SET_CUSTOM_OBJECT_PROPERTY:
        result = SetCustomObjectProperty(object, id, &args[2]);
        break;
    case SCRIPT_BUILTIN_UPDATE_OBJECT_PROPERTY:
        result = UpdateObjectProperty(object, id, &args[2]);
        break;
    case SCRIPT_BUILTIN_GET_OBJECT_PROPERTY:
        result = GetObjectProperty(object, id);
        break;
    }
    return result;
}

// (add-property object id value): gives the object a property its class does not have.
ScriptValue AddScriptObjectProperty(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return DispatchScriptObjectProperty(count, args, scope, SCRIPT_BUILTIN_ADD_OBJECT_PROPERTY);
}

// (set-property object id value): changes such a property, adding it when the object lacks it.
ScriptValue SetScriptCustomObjectProperty(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return DispatchScriptObjectProperty(count, args, scope, SCRIPT_BUILTIN_SET_CUSTOM_OBJECT_PROPERTY);
}

// (update-property object id value): changes a property the object or its class has.
ScriptValue UpdateScriptObjectProperty(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return DispatchScriptObjectProperty(count, args, scope, SCRIPT_BUILTIN_UPDATE_OBJECT_PROPERTY);
}

// (get-property object id)
ScriptValue GetScriptObjectProperty(s32 count, ScriptValue* args, ScriptScope* scope)
{
    return DispatchScriptObjectProperty(count, args, scope, SCRIPT_BUILTIN_GET_OBJECT_PROPERTY);
}

// The list of the objects found by a search.
ScriptValue MakeScriptObjectList(s32 count, void** objects)
{
    ScriptValue list;
    if (count != 0) {
        ScriptCell* last = NULL;
        for (s32 i = 0; i < count; i++) {
            ScriptCell* cell = NewScriptCell();
            if (last) {
                last->next = cell;
            } else {
                SetScriptValueList(&list, cell);
            }
            SetScriptValueObject(&cell->value, objects[i]);
            last = cell;
        }
    } else {
        SetScriptValueTag(&list, SCRIPT_TAG_EMPTY_LIST);
    }
    return list;
}

// The most objects the searches by id, and by class, return.
#define SCRIPT_FOUND_BY_ID_MAX 64
#define SCRIPT_FOUND_BY_CLASS_MAX 256

// (find-object id root): the first object of the id under the root object, or in the whole world
// when the root is null; the null object when there is none.
ScriptValue FindScriptObject(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 flags = OBJECT_SEARCH_UNATTACHED | (args[1].i ? OBJECT_SEARCH_DESCENDANTS : OBJECT_SEARCH_WORLD);
    BaseObject* found = FindFirstObjectById(g_currentWorld, flags, args[0].i, args[1].placed);
    SetScriptValueObject(&result, found);
    return result;
}

// (find-objects id root): the list of all of them.
ScriptValue FindScriptObjects(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    void* found[SCRIPT_FOUND_BY_ID_MAX];
    s32 flags = OBJECT_SEARCH_UNATTACHED | (args[1].i ? OBJECT_SEARCH_DESCENDANTS : OBJECT_SEARCH_WORLD);
    s32 foundCount = GatherObjectsWithId(g_currentWorld, flags, args[0].i, args[1].placed, SCRIPT_FOUND_BY_ID_MAX, found);
    result = MakeScriptObjectList(foundCount, found);
    return result;
}

// (find-nearest-object id from): the object of the id nearest to `from` in the tree of objects.
ScriptValue FindScriptNearestObject(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    BaseObject* found = FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, args[0].i,
                                      args[1].placed);
    SetScriptValueObject(&result, found);
    return result;
}

// (find-nearest-objects id from): the list of those equally near.
ScriptValue FindScriptNearestObjects(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    void* found[SCRIPT_FOUND_BY_ID_MAX];
    s32 foundCount = GatherObjectsWithId(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, args[0].i,
                                         args[1].placed, SCRIPT_FOUND_BY_ID_MAX, found);
    result = MakeScriptObjectList(foundCount, found);
    return result;
}

// (controlled-object): what the player controls, Sly or a vehicle or gun he has taken over.
ScriptValue GetScriptControlledObject(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueObject(&result, GetActiveControllable());
    return result;
}

// (world)
ScriptValue GetScriptWorld(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueObject(&result, g_currentWorld);
    return result;
}

// (camera)
ScriptValue GetScriptCamera(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    SetScriptValueObject(&result, g_camera);
    return result;
}

// (find-objects-of-class class root): the list of the objects of a class or its subclasses, under
// the root object or in the whole world when the root is null.
ScriptValue FindScriptObjectsOfClass(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    void* found[SCRIPT_FOUND_BY_CLASS_MAX];
    s32 flags = OBJECT_SEARCH_UNATTACHED | (args[1].i ? OBJECT_SEARCH_DESCENDANTS : OBJECT_SEARCH_WORLD);
    s32 foundCount = GatherObjectsOfClass(g_currentWorld, flags, args[0].i, args[1].placed, SCRIPT_FOUND_BY_CLASS_MAX, found);
    result = MakeScriptObjectList(foundCount, found);
    return result;
}

// (find-objects-in-box corner corner): the list of the colliders in the box between two opposite
// corners.
ScriptValue FindScriptObjectsInBox(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec4 low;
    Vec4 high;
    s32 foundCount;
    Collider** found;
    Vu0::Set(low, Vu0::Min(Vu0::Q(*args[0].Vector()), Vu0::Q(*args[1].Vector())));
    Vu0::Set(high, Vu0::Max(Vu0::Q(*args[0].Vector()), Vu0::Q(*args[1].Vector())));
    PushBackMemoryMark();
    GatherCollidersInBox(g_currentWorld, NULL, &low, &high, NULL, NULL, &foundCount, &found);
    result = MakeScriptObjectList(foundCount, (void**)found);
    PopBackMemoryMark();
    return result;
}

// (find-objects-in-sphere center radius): the list of the colliders in the sphere.
ScriptValue FindScriptObjectsInSphere(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 foundCount;
    Collider** found;
    f32 radius;
    if (args[1].tag == SCRIPT_TAG_INT) {
        radius = (f32)args[1].i;
    } else {
        radius = args[1].f;
    }
    PushBackMemoryMark();
    GatherCollidersInSphere(g_currentWorld, NULL, radius, args[0].vector, NULL, NULL, &foundCount, &found);
    result = MakeScriptObjectList(foundCount, (void**)found);
    PopBackMemoryMark();
    return result;
}

// A payload with a copy of the point.
static inline Vec4* NewScriptPointPayload(const Vec4& point)
{
    Vec4* payload = AcquireVectorPayload();
    *payload = point;
    return payload;
}

// Tests the objects of the list args[0] against the segment from args[1] to args[2]: the body of
// CollectScriptObjectHits and FindScriptFirstObjectHit.
ScriptValue SearchScriptObjectHits(s32 builtin, s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    ColliderSpan span;
    if (args[0].tag == SCRIPT_TAG_EMPTY_LIST) {
        result = args[0];
    } else {
        ScriptCell* head = NULL;
        ScriptCell* tail;
        for (ScriptCell* cell = args[0].list; cell; cell = cell->next) {
            ScriptValue* from = &args[1];
            ScriptValue* to = &args[2];
            ScriptCell* objectCell;
            ScriptCell* pointCell;
            void* object = cell->value.p;
            if (!object) {
                continue;
            }
            Collider* tested = (Collider*)object;
            if (!FindFirstColliderOnSegment(0, from->vector, to->vector, 1, &tested, &span)) {
                continue;
            }
            if (builtin == SCRIPT_BUILTIN_COLLECT_OBJECT_HITS) {
                objectCell = NewScriptCell();
                pointCell = NewScriptCell();
                ScriptCell* exitCell = NewScriptCell();
                SetScriptValueObject(&objectCell->value, object);
                objectCell->next = pointCell;
                SetScriptValueVector(&pointCell->value, NewScriptPointPayload(span.point[0]));
                pointCell->next = exitCell;
                SetScriptValueVector(&exitCell->value, NewScriptPointPayload(span.point[1]));
                ScriptCell* hit = NewScriptCell();
                SetScriptValueList(&hit->value, objectCell);
                if (head) {
                    tail->next = hit;
                } else {
                    head = hit;
                }
                tail = hit;
            } else {
                objectCell = NewScriptCell();
                pointCell = NewScriptCell();
                SetScriptValueObject(&objectCell->value, object);
                objectCell->next = pointCell;
                SetScriptValueVector(&pointCell->value, NewScriptPointPayload(span.point[1]));
                SetScriptValueList(&result, objectCell);
                return result;
            }
        }
        if (head) {
            SetScriptValueList(&result, head);
        } else {
            result.tag = SCRIPT_TAG_EMPTY_LIST;
        }
    }
    return result;
}

// (collect-hits objects from to): a list with (object entry-point exit-point) for each of the
// objects the segment meets.
ScriptValue CollectScriptObjectHits(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    result = SearchScriptObjectHits(SCRIPT_BUILTIN_COLLECT_OBJECT_HITS, count, args, scope);
    return result;
}

// (first-hit objects from to): (object exit-point) for the first object of the list that the
// segment meets, or the empty list.
ScriptValue FindScriptFirstObjectHit(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    result = SearchScriptObjectHits(SCRIPT_BUILTIN_FIND_FIRST_OBJECT_HIT, count, args, scope);
    return result;
}

// (transform-point from to point): takes a point from one object's frame to another's. The null
// object stands for the world.
ScriptValue TransformScriptPointBetweenFrames(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec4* point = AcquireVectorPayload();
    TransformPointBetweenFrames(args[0].placed, args[1].placed, args[2].vector, point);
    SetScriptValueVector(&result, point);
    return result;
}

// (transform-direction from to direction)
ScriptValue TransformScriptDirectionBetweenFrames(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec4* direction = AcquireVectorPayload();
    TransformDirectionBetweenFrames(args[0].placed, args[1].placed, args[2].vector, direction);
    SetScriptValueVector(&result, direction);
    return result;
}

// (transform-rotation from to matrix)
ScriptValue TransformScriptRotationBetweenFrames(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Mat4A* matrix = AcquireMatrixPayload();
    TransformRotationBetweenFrames(args[0].placed, args[1].placed, args[2].rotation, (Mat3*)matrix);
    ClearMatrixTranslation(matrix);
    SetScriptValueMatrix(&result, matrix);
    return result;
}

// (point-ahead-of-camera): the middle of the camera's near plane.
ScriptValue GetScriptPointAheadOfCamera(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec4 offset;
    Vec4* point = AcquireVectorPayload();
    Camera* camera = g_camera;
    Vu0::Q(offset) = Vu0::MulX(Vu0::Q(camera->forward), Vu0::LoadScalar(camera->nearDistance));
    Vu0::Q(*point) = Vu0::Add(Vu0::Q(camera->position), Vu0::Q(offset));
    SetScriptValueVector(&result, point);
    return result;
}

// (start-sound id object): plays a sound, at the object if there is one. Returns the playing
// sound's address as an int for `stop-sound`, or 0. Its handle is dropped at once, so the sound plays to
// its end by itself.
ScriptValue StartScriptSound(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    PlayingSound* sound = NULL;
    StartSoundEffect(args[0].i, args[1].placed ? &sound : NULL, args[1].placed, NULL, SOUND_DEFAULT_FAR_RANGE,
                     SOUND_DEFAULT_NEAR_RANGE, 1.0f, 0.0f, 0.0f, NULL, NULL);
    SetScriptValueInt(&result, (s32)sound);
    if (sound) {
        DetachPlayingSoundHandle(&sound);
    }
    return result;
}

// (stop-sound sound)
// Bug: a sound that has already ended is ended again, or another sound that took its record.
ScriptValue StopScriptSound(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    EndPlayingSound(args[0].sound, 0);
    result.tag = SCRIPT_TAG_NOTHING;
    return result;
}

// (vibrate-pad pattern seconds)
ScriptValue StartScriptPadVibration(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    PadRecord* pad = &g_padRecord;
    s32 pattern = args[0].i;
    StartPadRecordPattern(pad, pattern, ConvertScriptValueToFloat(&args[1]).f);
    return result;
}

// (spawn-smoke-puff point size), the size as a percent of the level's smoke puff.
ScriptValue SpawnScriptSmokePuff(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    Vec4* point = args[0].vector;
    SpawnSmokePuff(point, ConvertScriptValueToFloat(&args[1]).f);
    SetScriptValueTag(&result, SCRIPT_TAG_NOTHING);
    return result;
}

// What SampleScriptAnimation is asked for.
enum ScriptSampleMask {
    SCRIPT_SAMPLE_POSITIONS = 1,
    SCRIPT_SAMPLE_ROTATIONS = 2,
    SCRIPT_SAMPLE_VELOCITIES = 4,
    SCRIPT_SAMPLE_SPINS = 8,
    SCRIPT_SAMPLE_LAST = SCRIPT_SAMPLE_SPINS
};

// (sample-animation animation time speed object top depth mask): poses the object and its parents
// up to `top` by the animation at a time (SampleAnimationFrameChain). Returns a list with, for each
// bit of the ScriptSampleMask in order, the list of that quantity for each of the `depth` objects.
ScriptValue SampleScriptAnimation(s32 count, ScriptValue* args, ScriptScope* scope)
{
    ScriptValue result;
    s32 depth;
    s32 mask;
    Vec4* positions = NULL;
    Mat3* rotations = NULL;
    Vec4* velocities = NULL;
    Vec4* spins = NULL;
    Animation* animation = (Animation*)args[0].p;
    f32 time = ConvertScriptValueToFloat(&args[1]).f;
    f32 speed = ConvertScriptValueToFloat(&args[2]).f;
    PlacedObject* object = args[3].placed;
    PlacedObject* top = args[4].placed;
    depth = args[5].i;
    mask = args[6].i;
    PushBackMemoryMark();
    if (mask & SCRIPT_SAMPLE_POSITIONS) {
        positions = (Vec4*)AllocateBackMemory(depth * sizeof(Vec4));
    }
    if (mask & SCRIPT_SAMPLE_ROTATIONS) {
        rotations = (Mat3*)AllocateBackMemory(depth * sizeof(Mat3));
    }
    if (mask & SCRIPT_SAMPLE_VELOCITIES) {
        velocities = (Vec4*)AllocateBackMemory(depth * sizeof(Vec4));
    }
    if (mask & SCRIPT_SAMPLE_SPINS) {
        spins = (Vec4*)AllocateBackMemory(depth * sizeof(Vec4));
    }
    SampleAnimationFrameChain(animation, time, speed, object, top, depth, positions, rotations, velocities, spins);
    ScriptCell* head = NULL;
    ScriptCell* tail = NULL;
    for (s32 bit = 1; bit <= SCRIPT_SAMPLE_LAST; bit <<= 1) {
        if (!(mask & bit)) {
            continue;
        }
        ScriptCell* cell = NewScriptCell();
        if (tail) {
            tail->next = cell;
        } else {
            head = cell;
        }
        tail = cell;
        SetScriptValueTag(&cell->value, SCRIPT_TAG_EMPTY_LIST);
        ScriptCell* last = NULL;
        for (s32 i = 0; i < depth; i++) {
            s32 vectorOffset = i * sizeof(Vec4);
            s32 rotationOffset = i * sizeof(Mat3);
            cell = NewScriptCell();
            switch (bit) {
            case SCRIPT_SAMPLE_POSITIONS:
                SetScriptValueVector(&cell->value, NewScriptPointPayload(*(Vec4*)((u8*)positions + vectorOffset)));
                break;
            case SCRIPT_SAMPLE_ROTATIONS: {
                Mat4A* rotation = AcquireMatrixPayload();
                CopyRotationMatrix(rotation, (const Mat4A*)((u8*)rotations + rotationOffset));
                SetScriptValueMatrix(&cell->value, rotation);
                break;
            }
            case SCRIPT_SAMPLE_VELOCITIES:
                SetScriptValueVector(&cell->value, NewScriptPointPayload(*(Vec4*)((u8*)velocities + vectorOffset)));
                break;
            case SCRIPT_SAMPLE_SPINS:
                SetScriptValueVector(&cell->value, NewScriptPointPayload(*(Vec4*)((u8*)spins + vectorOffset)));
                break;
            }
            if (last) {
                last->next = cell;
            } else {
                SetScriptValueList(&tail->value, cell);
            }
            last = cell;
        }
    }
    PopBackMemoryMark();
    if (head) {
        SetScriptValueList(&result, head);
    } else {
        SetScriptValueTag(&result, SCRIPT_TAG_EMPTY_LIST);
    }
    return result;
}

// Four quadword operations as functions, which StoreScaledQuadword (scaled_quadword.h) and others
// scale a vector with.

// Stores a float in the x of a quadword.
u128* StoreFloatAsQuadword(u128* dst, f32 value)
{
    *dst = Vu0::ScalarInGpr(value);
    return dst;
}

u128* CopyQuadword(u128* dst, void* src)
{
    *dst = *(u128*)src;
    return dst;
}

u128* StoreQuadword(u128* dst, u128 value)
{
    *dst = value;
    return dst;
}

// vector scaled by the x of scale.
u128 ScaleQuadword(u128 scale, u128 vector)
{
    return Vu0::MulX(vector, scale);
}
