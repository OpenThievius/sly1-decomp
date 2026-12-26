// SPDX-License-Identifier: CC0-1.0
// The kernel library's formatted output: a small printf, whose characters go to the serial port or to
// the debug console.
#include "common.h"
#include "ee_registers.h"
#include "functions/command_channel.h"
#include "varargs.h"
#include "functions/formatted_output.h"

typedef void (*OutputCharFn)(s32 c);

// The EE's serial port.
#define SIO_STATUS 0x1000F130
#define SIO_STATUS_BUSY 0x8000          // no room for another character
#define SIO_TRANSMIT 0x1000F180

#define OUTPUT_LINE_SIZE 128

static u8 g_outputLine[OUTPUT_LINE_SIZE];   // what BufferOutputChar has not printed yet
s32 g_outputLineLength = 0;

// Writes a character to the serial port.
s32 WriteSerialChar(s32 c)
{
    while (EE_REGISTER(SIO_STATUS) & SIO_STATUS_BUSY) {
    }
    *(volatile u8*)SIO_TRANSMIT = c;
    return c;
}

// Writes a character to the debug console, which takes whole lines: it waits for the end of the line,
// or a full buffer.
void BufferOutputChar(s32 c)
{
    s32 length = g_outputLineLength;
    if (length >= OUTPUT_LINE_SIZE - 2) {
        g_outputLineLength = 0;
        g_outputLine[OUTPUT_LINE_SIZE - 1] = 0;
        PrintToDebugConsole(g_outputLine);
        length = g_outputLineLength;
    }
    if (c == '\n') {
        g_outputLineLength = 0;
        g_outputLine[length] = (u8)c;
        g_outputLine[length + 1] = 0;
        PrintToDebugConsole(g_outputLine);
        return;
    }
    g_outputLineLength = length + 1;
    g_outputLine[length] = (u8)c;
}

// Writes a character to the serial port as a terminal wants it.
void WriteConsoleChar(s32 c)
{
    if (c == '\n') {
        WriteSerialChar('\r');
        WriteSerialChar('\n');
    } else {
        WriteSerialChar(c);
    }
}

// Where formatted output sends each character.
OutputCharFn g_outputHook = WriteConsoleChar;

// The exponent bias of a double and its fraction's size: the exponent field less this is how far the
// 53-bit mantissa, as an integer, must shift to give the value.
#define DOUBLE_INTEGER_EXPONENT (1023 + 52)

// Rounds the magnitude of a double, given as its bits, to an integer: up from three quarters, else down. Returns 9999
// from 2^65 on; below that, a result of more than 32 bits loses its high ones.
s32 RoundDoubleToInteger(u64 bits)
{
    u64 mantissa = bits;
    s64 shift = (bits << 1) >> 53;
    shift -= DOUBLE_INTEGER_EXPONENT;
    if (shift < -53) {
        return 0;
    }
    if (shift >= 13) {
        return 9999;
    }
    mantissa = (mantissa << 12) >> 12;
    mantissa |= (u64)1 << 52;
    if (shift < 0) {
        // Round up when the fraction's top two bits are both set: three quarters or more.
        // Bug: from 2^51 up to 2^52 the fraction has a single bit, and this shifts by -1. C leaves that undefined; the EE
        // shifts by 63, which gives 0.
        shift = -shift;
        mantissa >>= shift - 2;
        if ((mantissa & 3) == 3) {
            mantissa = (mantissa >> 2) + 1;
        } else {
            mantissa >>= 2;
        }
    } else {
        mantissa <<= shift;
    }
    return mantissa;
}

// Writes a double as 0.dddddde+n.
void FormatExponent(double value)
{
    s32 exponent = 0;
    if (value < 0.0) {
        value = -value;
        g_outputHook('-');
    }
    if (value < 0.1) {
        while (value < 0.1) {
            value *= 10.0;
            exponent--;
        }
    } else if (value >= 1.0) {
        while (value >= 1.0) {
            exponent++;
            value /= 10.0;
        }
    }
    // Bug: the value becomes an integer here, whose bits RoundDoubleToInteger then takes for a double's.
    // The digits are always 0.
    s32 digits = RoundDoubleToInteger((u64)(value * 1000000.0));
    PrintToOutputHook("0.%d", digits);
    if (exponent >= 0) {
        PrintToOutputHook("e+%d", exponent);
    } else {
        PrintToOutputHook("e%d", exponent);
    }
}

#define MAX_NUMBER_WIDTH 31     // the most digits a number is printed with, zero padding included

// An unsigned argument, of the size a modifier gives: 'l' for 64 bits, 'h' for 16, 0 for 32.
static inline u64 NextUnsignedArg(char*& args, s32 sizeModifier)
{
    if (sizeModifier == 'l') {
        return VA_ARG_WORD(args, u64);
    } else if (sizeModifier == 'h') {
        return VA_ARG_WORD(args, u16);
    }
    return VA_ARG_WORD(args, u32);
}

// A signed argument, of the size a modifier gives.
static inline s64 NextSignedArg(char*& args, s32 sizeModifier)
{
    if (sizeModifier == 'l') {
        return VA_ARG_WORD(args, s64);
    } else if (sizeModifier == 'h') {
        return VA_ARG_WORD(args, s16);
    }
    return VA_ARG_WORD(args, s32);
}

// Where a number's text starts: at its zero padding, if it has any and that starts before its digits.
static inline char* PaddedStart(char* digits, char* padding)
{
    if (padding && padding < digits) {
        return padding;
    }
    return digits;
}

static inline bool IsDigit(char c)
{
    return c >= '0' && c <= '9';
}

// Formats a string to the output hook: %d %u %o %x, with l or h, and with 0 and a width for zero
// padding, which does not count the sign; %c, %s, %e, and %f, which is %e. Any other
// character after the % is dropped, and what follows it is printed as text.
// Bug: a % at the end of the format skips the terminating 0, and the loop reads on past it.
void FormatOutput(const char* format, char* args)
{
    char digits[MAX_NUMBER_WIDTH + 1];    // a number's digits, written from the end back
    char* cursor;
    u64 value;

    for (; *format; format++) {
        char* padding = NULL;
        s32 sizeModifier = 0;
        if (*format == '%') {
        nextSpecifierChar:
            format++;
            switch (*format) {
            case '0': {
                s32 width = format[1] - '0';
                char secondDigit = format[2];
                if (IsDigit(format[1])) {
                    if (IsDigit(secondDigit)) {
                        width = width * 10 + (secondDigit - '0');
                        if (width > MAX_NUMBER_WIDTH) {
                            width = MAX_NUMBER_WIDTH;
                        }
                        format += 2;
                    } else {
                        format += 1;
                    }
                    padding = &digits[MAX_NUMBER_WIDTH - width];
                    for (; width > 0; width--) {
                        digits[MAX_NUMBER_WIDTH - width] = '0';
                    }
                }
                goto nextSpecifierChar;
            }
            case 'l':
                sizeModifier = 'l';
                goto nextSpecifierChar;
            case 'h':
                sizeModifier = 'h';
                goto nextSpecifierChar;
            case 'o':
                value = NextUnsignedArg(args, sizeModifier);
                cursor = &digits[MAX_NUMBER_WIDTH];
                *cursor = 0;
                if (value == 0) {
                    *--cursor = '0';
                }
                while (value) {
                    *--cursor = value % 8 + '0';
                    value /= 8;
                }
                cursor = PaddedStart(cursor, padding);
                while (*cursor) {
                    g_outputHook(*cursor++);
                }
                break;
            case 'x':
                value = NextUnsignedArg(args, sizeModifier);
                cursor = &digits[MAX_NUMBER_WIDTH];
                *cursor = 0;
                if (value == 0) {
                    *--cursor = '0';
                }
                while (value) {
                    u64 digit = value % 16;
                    if (digit < 10) {
                        *--cursor = digit + '0';
                    } else {
                        *--cursor = digit + 'a' - 10;
                    }
                    value /= 16;
                }
                cursor = PaddedStart(cursor, padding);
                while (*cursor) {
                    g_outputHook(*cursor++);
                }
                break;
            case 'd': {
                s64 number = NextSignedArg(args, sizeModifier);
                cursor = &digits[MAX_NUMBER_WIDTH];
                *cursor = 0;
                if (number == 0) {
                    *--cursor = '0';
                } else {
                    if (number < 0) {
                        number = -number;
                        g_outputHook('-');
                    }
                    while (number) {
                        *--cursor = number % 10 + '0';
                        number /= 10;
                    }
                }
                cursor = PaddedStart(cursor, padding);
                while (*cursor) {
                    g_outputHook(*cursor++);
                }
                break;
            }
            case 'u':
                value = NextUnsignedArg(args, sizeModifier);
                cursor = &digits[MAX_NUMBER_WIDTH];
                *cursor = 0;
                if (value == 0) {
                    *--cursor = '0';
                }
                while (value) {
                    *--cursor = value % 10 + '0';
                    value /= 10;
                }
                cursor = PaddedStart(cursor, padding);
                while (*cursor) {
                    g_outputHook(*cursor++);
                }
                break;
            case 'e':
            case 'f': {
                // Bug: a float reaches a variadic function as a double, of which this reads the low word.
                f32 number = VA_ARG_WORD(args, f32);
                if (number == 0.0f) {
                    g_outputHook('0');
                } else {
                    FormatExponent(number);
                }
                break;
            }
            case 's': {
                char* string = VA_ARG_WORD(args, char*);
                if (*string == 0) {
                    // Bug: an empty string prints this, and a null pointer is not caught.
                    g_outputHook('(');
                    g_outputHook('n');
                    g_outputHook('u');
                    g_outputHook('l');
                    g_outputHook('l');
                    g_outputHook(')');
                } else {
                    for (cursor = string; *cursor; cursor++) {
                        g_outputHook(*cursor);
                    }
                }
                break;
            }
            case 'c':
                value = VA_ARG_WORD(args, char);
                g_outputHook(value);
                break;
            }
        } else {
            g_outputHook(*format);
        }
    }
}

// Prints to the output hook, the serial port unless it was changed.
void PrintToOutputHook(const char* format, ...)
{
    char* args = VA_START(format);
    FormatOutput(format, args);
}

// Prints to the debug console, line by line.
extern "C" void PrintBuffered(const char* format, ...)
{
    char* args = VA_START(format);
    OutputCharFn previous = g_outputHook;
    g_outputHook = BufferOutputChar;
    FormatOutput(format, args);
    g_outputHook = previous;
}
