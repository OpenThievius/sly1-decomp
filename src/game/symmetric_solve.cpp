// SPDX-License-Identifier: CC0-1.0
// The symmetric solve, 0x14B0C0 to 0x14B550 (no .rodata, .data or .bss of its own):
// FactorSymmetricMatrix and SolveFactoredSystem, the factor and the forward and back
// substitution the active-set solver (active_set_solver.cpp) runs each round. Its edges follow
// only from the change of role from the item column (item_column.cpp) and to the class 0x10 and
// 0x11 methods (agent_registration.cpp): none of these functions reads .rodata or .data, so the
// cut before could lie from 0x14AF38 to 0x14B0C0 and the one after at 0x14B550 or later, up to
// 0x14B6A8. The name is ours, after its role.
#include "common.h"
#include "asm_func.h"
#include "switched_collider.h"
#include "pickup.h"
#include "world.h"
#include "camera.h"
#include "game_progress.h"
#include "effect.h"
#include "screen_element.h"
#include "font.h"
#include "chicken_hunt.h"
#include "pooled_object.h"
#include "masked_collider.h"
#include "object_link.h"
#include "assist_controller.h"
#include "shapes.h"
#include "object_pool.h"
#include "hit_request.h"
#include "vu0.h"
#include "scope_marker.h"
#include "mul_rotation.h"
#include "pad_record.h"
#include "ramp_profile.h"

// Element (row, col) of an n by n row-major matrix.
#define AT(m, row, col) (m)[(row) * n + (col)]
// A pivot smaller than this counts as zero.
#define FACTOR_PIVOT_EPSILON 1e-8f

// Factors the n by n row-major matrix into factor as M = L U without pivoting (Doolittle's LU),
// row by row: U, the upper part with the pivots on its diagonal, on and above the diagonal; L, unit
// lower triangular, below it (its diagonal of ones not stored). For a symmetric M, U is D L^T and
// the factor is LDL^T, but nothing here assumes symmetry: both halves of M are read. A pivot below
// FACTOR_PIVOT_EPSILON in magnitude is set to 0 with the column of L below it, which drops that
// unknown in SolveFactoredSystem. The active-set solver and SolveHookSwingImpulse run it.
void FactorSymmetricMatrix(s32 n, f32* matrix, f32* factor)
{
    s32 i;
    s32 j;
    s32 k;
    f32 sum;

    if (n == 0)
    {
        return;
    }
    // The first row as it is, and the first column divided by the first pivot.
    for (i = 0; i < n; i++)
    {
        AT(factor, 0, i) = AT(matrix, 0, i);
    }
    if (__builtin_fabsf(AT(factor, 0, 0)) < FACTOR_PIVOT_EPSILON)
    {
        for (j = 0; j < n; j++)
        {
            AT(factor, j, 0) = 0.0f;
        }
    }
    else
    {
        for (j = 1; j < n; j++)
        {
            AT(factor, j, 0) = AT(matrix, j, 0) / AT(factor, 0, 0);
        }
    }
    // Each middle row: its upper part less the products so far, then the column below its pivot.
    for (j = 1; j < n - 1; j++)
    {
        for (i = j; i < n; i++)
        {
            sum = 0.0f;
            for (k = 0; k < j; k++)
            {
                sum += AT(factor, k, i) * AT(factor, j, k);
            }
            AT(factor, j, i) = AT(matrix, j, i) - sum;
        }
        if (__builtin_fabsf(AT(factor, j, j)) < FACTOR_PIVOT_EPSILON)
        {
            for (k = j; k < n; k++)
            {
                AT(factor, k, j) = 0.0f;
            }
        }
        else
        {
            for (k = j + 1; k < n; k++)
            {
                sum = 0.0f;
                for (i = 0; i < j; i++)
                {
                    sum += AT(factor, i, j) * AT(factor, k, i);
                }
                AT(factor, k, j) = (AT(matrix, k, j) - sum) / AT(factor, j, j);
            }
        }
    }
    // The last pivot.
    sum = 0.0f;
    for (k = 0; k < n - 1; k++)
    {
        sum += AT(factor, k, n - 1) * AT(factor, n - 1, k);
    }
    AT(factor, n - 1, n - 1) = AT(matrix, n - 1, n - 1) - sum;
    if (__builtin_fabsf(AT(factor, n - 1, n - 1)) < FACTOR_PIVOT_EPSILON)
    {
        AT(factor, n - 1, n - 1) = 0.0f;
    }
}

// Solves M^T x = rhs with the factor M = L U FactorSymmetricMatrix made (M x = rhs for a symmetric
// M): forward substitution through U^T (dividing by the pivots), then back substitution through
// L^T. An unknown whose pivot is 0 is set to 0 and left out. Both callers fill M with one row per
// unknown (row r the effect of a unit of unknown r on each condition), so M^T x is the summed
// effect of the x they solve for.
void SolveFactoredSystem(s32 n, f32* factor, f32* rhs, f32* x)
{
    s32 i;
    s32 k;
    f32 sum;

    // Forward: U^T y = rhs, through the upper factor read by columns and the pivots.
    for (i = 0; i < n; i++) {
        if (AT(factor, i, i) == 0.0f) {
            x[i] = 0.0f;
        } else {
            sum = 0.0f;
            for (k = 0; k < i; k++) {
                sum += AT(factor, k, i) * x[k];
            }
            x[i] = (rhs[i] - sum) / AT(factor, i, i);
        }
    }

    // Backward: L^T x = y, through the lower factor read by columns.
    for (i = n - 2; i >= 0; i--) {
        if (AT(factor, i, i) != 0.0f) {
            sum = 0.0f;
            for (k = i + 1; k < n; k++) {
                sum += AT(factor, k, i) * x[k];
            }
            x[i] -= sum;
        }
    }
}
