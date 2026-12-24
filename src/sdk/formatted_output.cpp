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

// Rounds a double, given as its bits, to an integer; 9999 for one that is too large.
s32 RoundDoubleToInteger(u64 bits)
{
    u64 mantissa = bits;
    s64 shift = (mantissa << 1) >> 53;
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
        // Round on the last two bits before they go.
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
        value = 0.0 - value;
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

// Takes the next argument.
#define NEXT_FORMAT_ARG(args, T) (args += VA_SLOT_SIZE, *(T*)(args - VA_SLOT_SIZE))

// An unsigned argument, of the size a modifier gives: 'l' for 64 bits, 'h' for 16, 0 for 32.
static inline u64 NextUnsignedArg(char*& args, s32 sizeModifier)
{
    if (sizeModifier == 'l') {
        return NEXT_FORMAT_ARG(args, u64);
    } else if (sizeModifier == 'h') {
        return NEXT_FORMAT_ARG(args, u16);
    }
    return NEXT_FORMAT_ARG(args, u32);
}

// Formats a string to the output hook: %d %u %o %x, with l or h, and with 0 and a width for zero
// padding; %c, %s, %e, and %f, which is %e.
void FormatOutput(const char* format, char* args)
{
    char digits[32];        // a number's digits, written from the end back
    char* cursor;
    u64 value;
    char* padding;
    s32 sizeModifier;
    s32 width;
    char secondDigit;

    for (; *format; format++) {
        padding = NULL;
        sizeModifier = 0;
        if (*format == '%') {
        next:
            format++;
            switch (*format) {
            case '0':
                width = format[1] - '0';
                secondDigit = format[2];
                if ((u8)width < 10) {
                    if ('0' <= secondDigit && secondDigit <= '9') {
                        width = width * 10 + (secondDigit - '0');
                        if (width >= 32) {
                            width = 31;
                        }
                        format += 2;
                    } else {
                        format += 1;
                    }
                    padding = &digits[31 - width];
                    for (; width > 0; width--) {
                        digits[31 - width] = '0';
                    }
                }
                goto next;
            case 'l':
                sizeModifier = 'l';
                goto next;
            case 'h':
                sizeModifier = 'h';
                goto next;
            case 'o':
                value = NextUnsignedArg(args, sizeModifier);
                cursor = &digits[31];
                *cursor = 0;
                if (value == 0) {
                    *--cursor = '0';
                } else {
                    while (value) {
                        *--cursor = (value & 7) + '0';
                        value >>= 3;
                    }
                }
                if (padding && padding < cursor) {
                    cursor = padding;
                }
                while (*cursor) {
                    g_outputHook(*cursor++);
                }
                break;
            case 'x':
                value = NextUnsignedArg(args, sizeModifier);
                cursor = &digits[31];
                *cursor = 0;
                if (value == 0) {
                    *--cursor = '0';
                } else {
                    while (value) {
                        u64 digit = value & 15;
                        if (digit < 10) {
                            *--cursor = digit + '0';
                        } else {
                            *--cursor = digit + 'a' - 10;
                        }
                        value >>= 4;
                    }
                }
                if (padding && padding < cursor) {
                    cursor = padding;
                }
                while (*cursor) {
                    g_outputHook(*cursor++);
                }
                break;
            case 'd':
                if (sizeModifier == 'l') {
                    value = NEXT_FORMAT_ARG(args, s64);
                } else if (sizeModifier == 'h') {
                    value = NEXT_FORMAT_ARG(args, s16);
                } else {
                    value = NEXT_FORMAT_ARG(args, s32);
                }
                cursor = &digits[31];
                *cursor = 0;
                if (value == 0) {
                    *--cursor = '0';
                } else {
                    if ((s64)value < 0) {
                        value = -value;
                        g_outputHook('-');
                    }
                    while (value) {
                        *--cursor = (s64)value % 10 + '0';
                        value = (s64)value / 10;
                    }
                }
                if (padding && padding < cursor) {
                    cursor = padding;
                }
                while (*cursor) {
                    g_outputHook(*cursor++);
                }
                break;
            case 'u':
                value = NextUnsignedArg(args, sizeModifier);
                cursor = &digits[31];
                *cursor = 0;
                if (value == 0) {
                    *--cursor = '0';
                } else {
                    while (value) {
                        *--cursor = value % 10 + '0';
                        value /= 10;
                    }
                }
                if (padding && padding < cursor) {
                    cursor = padding;
                }
                while (*cursor) {
                    g_outputHook(*cursor++);
                }
                break;
            case 'e':
            case 'f': {
                f32 number = NEXT_FORMAT_ARG(args, f32);
                if (number == 0.0f) {
                    g_outputHook('0');
                } else {
                    FormatExponent(number);
                }
                break;
            }
            case 's': {
                char* string = NEXT_FORMAT_ARG(args, char*);
                if (*string == 0) {
                    g_outputHook('(');
                    g_outputHook('n');
                    g_outputHook('u');
                    g_outputHook('l');
                    g_outputHook('l');
                    g_outputHook(')');
                } else {
                    cursor = string;
                    while (*cursor) {
                        g_outputHook(*cursor);
                        cursor++;
                    }
                }
                break;
            }
            case 'c':
                value = NEXT_FORMAT_ARG(args, char);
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
