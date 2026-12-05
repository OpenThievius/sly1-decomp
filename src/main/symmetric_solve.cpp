// SPDX-License-Identifier: CC0-1.0
// The symmetric solve, 0x14B0C0 to 0x14B550 (no .rodata, .data or .bss of its own):
// FactorSymmetricMatrix and SolveFactoredSystem, the factor and the forward and back
// substitution the active-set solver (active_set_solver.cpp) runs each round. Its edges are not
// proved by retail, only by the change of role from the item column (item_column.cpp) and to
// the class 0x10 and 0x11 methods (agent_registration.cpp): none of these functions reads .rodata or
// .data, so the cut before could lie from 0x14AF38 to 0x14B0C0 and the one after at 0x14B550 or
// later, up to 0x14B6A8. The name is ours, after its role.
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

// Factors the n by n symmetric matrix a into l (looks like an LDL-transpose decomposition: the
// pivots and the scaled lower part are kept in one array), with pivots below 1e-8 treated as
// zero. For SolveFactoredSystem.
void FactorSymmetricMatrix(s32 n, f32* a, f32* l)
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
        l[i] = a[i];
    }
    if (__builtin_fabsf(l[0]) < 1e-8f)
    {
        for (j = 0; j < n; j++)
        {
            l[j * n] = 0.0f;
        }
    }
    else
    {
        for (j = 1; j < n; j++)
        {
            l[j * n] = a[j * n] / l[0];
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
                sum += l[i + k * n] * l[j * n + k];
            }
            l[j * n + i] = a[j * n + i] - sum;
        }
        if (__builtin_fabsf(l[j * n + j]) < 1e-8f)
        {
            for (k = j; k < n; k++)
            {
                l[k * n + j] = 0.0f;
            }
        }
        else
        {
            for (k = j + 1; k < n; k++)
            {
                sum = 0.0f;
                for (i = 0; i < j; i++)
                {
                    sum += l[j + i * n] * l[k * n + i];
                }
                l[k * n + j] = (a[k * n + j] - sum) / l[j * n + j];
            }
        }
    }
    // The last pivot.
    sum = 0.0f;
    for (k = 0; k < n - 1; k++)
    {
        sum += l[(n - 1) + k * n] * l[(n - 1) * n + k];
    }
    l[(n - 1) * n + (n - 1)] = a[(n - 1) * n + (n - 1)] - sum;
    if (__builtin_fabsf(l[(n - 1) * n + (n - 1)]) < 1e-8f)
    {
        l[(n - 1) * n + (n - 1)] = 0.0f;
    }
}

// Solves a linear system with the factor FactorSymmetricMatrix made: forward then backward
// substitution of the right-hand side b into x (a zero pivot gives a zero component).
void SolveFactoredSystem(s32 n, f32* m, f32* b, f32* x)
{
    s32 i;
    s32 k;
    f32 sum;

    // Forward: through the lower factor and the pivots.
    for (i = 0; i < n; i++) {
        if (m[i * n + i] == 0.0f) {
            x[i] = 0.0f;
        } else {
            sum = 0.0f;
            for (k = 0; k < i; k++) {
                sum += m[k * n + i] * x[k];
            }
            x[i] = (b[i] - sum) / m[i * n + i];
        }
    }

    // Backward: through the upper factor.
    for (i = n - 2; i >= 0; i--) {
        if (m[i * n + i] != 0.0f) {
            sum = 0.0f;
            for (k = i + 1; k < n; k++) {
                sum += m[k * n + i] * x[k];
            }
            x[i] -= sum;
        }
    }
}
