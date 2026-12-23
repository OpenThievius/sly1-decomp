// SPDX-License-Identifier: CC0-1.0
// Linear systems by LU factors, for the active-set solver (active_set_solver.cpp) and the swing on a hook (player_swing.cpp).
#include "common.h"
#include "libm.h"

// Element (row, col) of an n by n row-major matrix.
#define AT(m, row, col) (m)[(row) * n + (col)]
// A pivot smaller than this counts as 0.
#define FACTOR_PIVOT_EPSILON 1e-8f

// Factors an n by n matrix, by rows, into L U without pivoting (Doolittle): U on and above factor's
// diagonal, L below it, its own diagonal all ones. A pivot of 0 leaves its column of L 0 too, which drops
// that unknown from the solve.
void FactorMatrixLU(s32 n, f32* matrix, f32* factor)
{
    s32 i;
    s32 j;
    s32 k;
    f32 sum;

    if (n == 0) {
        return;
    }
    // The first row is copied, and the first column divided by the first pivot.
    for (i = 0; i < n; i++) {
        AT(factor, 0, i) = AT(matrix, 0, i);
    }
    if (fabsf(AT(factor, 0, 0)) < FACTOR_PIVOT_EPSILON) {
        for (j = 0; j < n; j++) {
            AT(factor, j, 0) = 0.0f;
        }
    } else {
        for (j = 1; j < n; j++) {
            AT(factor, j, 0) = AT(matrix, j, 0) / AT(factor, 0, 0);
        }
    }
    // Each middle row: its upper part less the products so far, then the column below its pivot.
    for (j = 1; j < n - 1; j++) {
        for (i = j; i < n; i++) {
            sum = 0.0f;
            for (k = 0; k < j; k++) {
                sum += AT(factor, k, i) * AT(factor, j, k);
            }
            AT(factor, j, i) = AT(matrix, j, i) - sum;
        }
        if (fabsf(AT(factor, j, j)) < FACTOR_PIVOT_EPSILON) {
            for (k = j; k < n; k++) {
                AT(factor, k, j) = 0.0f;
            }
        } else {
            for (k = j + 1; k < n; k++) {
                sum = 0.0f;
                for (i = 0; i < j; i++) {
                    sum += AT(factor, i, j) * AT(factor, k, i);
                }
                AT(factor, k, j) = (AT(matrix, k, j) - sum) / AT(factor, j, j);
            }
        }
    }
    // The last pivot.
    sum = 0.0f;
    for (k = 0; k < n - 1; k++) {
        sum += AT(factor, k, n - 1) * AT(factor, n - 1, k);
    }
    AT(factor, n - 1, n - 1) = AT(matrix, n - 1, n - 1) - sum;
    if (fabsf(AT(factor, n - 1, n - 1)) < FACTOR_PIVOT_EPSILON) {
        AT(factor, n - 1, n - 1) = 0.0f;
    }
}

// Solves M^T x = rhs with the factors of M. Row i of M holds what a unit of the
// unknown x[i] adds to each element of rhs. An unknown whose pivot is 0 comes out as 0.
void SolveTransposedLU(s32 n, f32* factor, f32* rhs, f32* x)
{
    s32 i;
    s32 k;
    f32 sum;

    // U^T y = rhs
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

    // L^T x = y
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
