// SPDX-License-Identifier: CC0-1.0
// The kernel library's formatted output, its own object from 0x1F7270 to 0x1F7BE8, built whole
// (config/us/files.tsv): the serial port's character output WriteSerialChar (it waits on the
// status word at 0x1000F130 and writes to 0x1000F180), BufferOutputChar, which gathers characters
// in the line g_outputLine and hands each full line to PrintToDebugConsole, WriteConsoleChar, which writes
// a newline as a carriage return and a line feed, the output hook g_outputHook (WriteConsoleChar by
// default), RoundDoubleToInteger and FormatExponent, which write a double in the form 0.ddddddde+n,
// the formatter FormatOutput, and the two entries PrintToOutputHook (through the hook) and
// PrintBuffered (through BufferOutputChar for the call). Its .rodata is the three formats, the
// constants of FormatExponent and the formatter's jump table, its .data the line's length
// g_outputLineLength and the hook, its .bss the line.
#include "common.h"
#include "asm_func.h"
#include "functions/command_channel.h"

typedef void (*OutputCharFn)(s32 c);

// The double arithmetic of the toolchain's runtime, and the formatter's entry through the hook.
extern "C" s32 CompareDoubles(double a, double b);
extern "C" double SubtractDoubles(double a, double b);
extern "C" double MultiplyDoubles(double a, double b);
extern "C" double DivideDoubles(double a, double b);
extern "C" double ConvertDoubleToU64(double a);
void PrintToOutputHook(const char* fmt, ...);

// The EE's serial port: its status word and transmit register (public hardware notes); the
// status bit is the one retail waits on before each write [inference: the transmit FIFO full].
#define SIO_ISR 0x1000F130
#define SIO_ISR_TX_FULL 0x8000
#define SIO_TXFIFO 0x1000F180

// The buffered output line: a line is printed once it holds OUTPUT_LINE_SIZE - 2 characters.
#define OUTPUT_LINE_SIZE 0x80

static u8 g_outputLine[OUTPUT_LINE_SIZE];
s32 g_outputLineLength = 0;

// Waits on the status word at 0x1000F130 and writes a character to the serial
// port at 0x1000F180 (WriteConsoleChar calls it).
s32 WriteSerialChar(s32 c)
{
    while (*(volatile u32*)SIO_ISR & SIO_ISR_TX_FULL) {
    }
    *(volatile u8*)SIO_TXFIFO = c;
    return c;
}

// Gathers characters in g_outputLine and hands the line to PrintToDebugConsole at a newline or when
// it is full (PrintBuffered's output).
void BufferOutputChar(s32 c)
{
    s32 length = g_outputLineLength;
    // A full line goes out first (terminated at the buffer's last byte).
    if (length >= OUTPUT_LINE_SIZE - 2) {
        g_outputLineLength = 0;
        g_outputLine[OUTPUT_LINE_SIZE - 1] = 0;
        PrintToDebugConsole(g_outputLine);
        length = g_outputLineLength;
    }
    // A newline ends the line and prints it, the newline included.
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

// Writes a character to the serial port with WriteSerialChar, a newline as a carriage return and a
// line feed; g_outputHook's default.
void WriteConsoleChar(s32 c)
{
    if (c == '\n') {
        WriteSerialChar('\r');
        WriteSerialChar('\n');
    } else {
        WriteSerialChar(c);
    }
}

OutputCharFn g_outputHook = WriteConsoleChar;  // where formatted output sends each character

// A double's exponent bias plus its 52 fraction bits: the exponent field less this is the shift
// that turns the 53-bit mantissa into the value.
#define DOUBLE_INTEGER_EXPONENT (1023 + 52)

// Takes a double's bits, returns 0 for magnitudes below 1/2, 9999 for those of 2^65 and over, else
// the mantissa shifted to an integer and rounded to nearest; FormatExponent turns its scaled digits
// into an integer with it.
s32 RoundDoubleToInteger(double value)
{
    union {
        double d;
        u64 u;
    } bits;
    u64 mantissa;
    s64 shift;

    bits.d = value;
    mantissa = bits.u;
    // shift: how far the mantissa, read as a 53-bit integer, must shift to give the value.
    shift = (mantissa << 1) >> 53;
    shift -= DOUBLE_INTEGER_EXPONENT;
    if (shift < -53) {
        return 0;
    }
    if (shift >= 13) {
        return 9999;
    }
    // Restore the implicit leading bit, then shift right with rounding (two guard bits) or left.
    mantissa = (mantissa << 12) >> 12;
    mantissa |= (u64)1 << 52;
    if (shift < 0) {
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

// Writes a double through the output hook in the form 0.ddddddde+n (the formatter's %e and %f).
void FormatExponent(double value)
{
    s32 exp10 = 0;
    if (CompareDoubles(value, 0.0) < 0) {
        value = SubtractDoubles(0.0, value);
        g_outputHook('-');
    }
    if (CompareDoubles(value, 0.1) < 0) {
        while (CompareDoubles(value, 0.1) < 0) {
            value = MultiplyDoubles(value, 10.0);
            exp10--;
        }
    } else if (CompareDoubles(value, 1.0) >= 0) {
        while (CompareDoubles(value, 1.0) >= 0) {
            exp10++;
            value = DivideDoubles(value, 10.0);
        }
    }
    s32 digits = RoundDoubleToInteger(ConvertDoubleToU64(MultiplyDoubles(value, 1000000.0)));
    PrintToOutputHook("0.%d", digits);
    if (exp10 >= 0)
        PrintToOutputHook("e+%d", exp10);
    else
        PrintToOutputHook("e%d", exp10);
}

// The formatter's arguments come from 8-byte slots.
#define NEXT_FORMAT_ARG(args, T) (args += 8, *(T*)(args - 8))

// The next unsigned argument, read at the size modifier's width.
static inline u64 NextUnsignedArg(char*& args, s32 sizeModifier)
{
    if (sizeModifier == 'l')
    {
        return NEXT_FORMAT_ARG(args, u64);
    }
    else if (sizeModifier == 'h')
    {
        return NEXT_FORMAT_ARG(args, u16);
    }
    return NEXT_FORMAT_ARG(args, u32);
}

// The small formatter of %c %d %u %o %x %s %e %f with l, h and a zero-padded width, writing each
// character through its character function (PrintToOutputHook and PrintBuffered call it).
// Each integer conversion repeats its write-out tail: an inline helper (taking the cursor by
// value or by reference, or giving the start) moves the digit cursor to another register.
void FormatOutput(const char* fmt, char* args)
{
    char digits[32];
    char* cursor;
    u64 value;
    char* padStart;
    s32 sizeModifier;
    s32 width;
    char secondDigit;

    for (; *fmt; fmt++)
    {
        padStart = 0;
        sizeModifier = 0;
        if (*fmt == '%')
        {
        next:
            fmt++;
            switch (*fmt)
            {
            // %0N: a zero-padded width of one or two digits, at most 31. The digit buffer's left
            // part is filled with zeros and `padStart` marks where the padded number starts.
            case '0':
                width = fmt[1] - '0';
                secondDigit = fmt[2];
                if ((u8)width < 10)
                {
                    if ((u32)(secondDigit - '0') < 10)
                    {
                        width = width * 10 + (secondDigit - '0');
                        if (width >= 32)
                        {
                            width = 31;
                        }
                        fmt += 2;
                    }
                    else
                    {
                        fmt += 1;
                    }
                    padStart = &digits[31 - width];
                    for (; width > 0; width--)
                    {
                        digits[31 - width] = '0';
                    }
                }
                goto next;
            // The size modifiers: l reads 64 bits, h 16, none 32.
            case 'l':
                sizeModifier = 'l';
                goto next;
            case 'h':
                sizeModifier = 'h';
                goto next;
            // Each integer conversion writes its digits backwards from the buffer's end, then
            // starts at the padding instead when that reaches further left.
            case 'o':
                value = NextUnsignedArg(args, sizeModifier);
                cursor = &digits[31];
                *cursor = 0;
                if (value == 0)
                {
                    *--cursor = '0';
                }
                else
                {
                    while (value)
                    {
                        *--cursor = (value & 7) + '0';
                        value >>= 3;
                    }
                }
                if (padStart && padStart < cursor)
                {
                    cursor = padStart;
                }
                while (*cursor)
                {
                    g_outputHook(*cursor++);
                }
                break;
            case 'x':
                value = NextUnsignedArg(args, sizeModifier);
                cursor = &digits[31];
                *cursor = 0;
                if (value == 0)
                {
                    *--cursor = '0';
                }
                else
                {
                    while (value)
                    {
                        u64 digit = value & 15;
                        if (digit < 10)
                        {
                            *--cursor = digit + '0';
                        }
                        else
                        {
                            *--cursor = digit + 'a' - 10;
                        }
                        value >>= 4;
                    }
                }
                if (padStart && padStart < cursor)
                {
                    cursor = padStart;
                }
                while (*cursor)
                {
                    g_outputHook(*cursor++);
                }
                break;
            case 'd':
                if (sizeModifier == 'l')
                {
                    value = NEXT_FORMAT_ARG(args, s64);
                }
                else if (sizeModifier == 'h')
                {
                    value = NEXT_FORMAT_ARG(args, s16);
                }
                else
                {
                    value = NEXT_FORMAT_ARG(args, s32);
                }
                cursor = &digits[31];
                *cursor = 0;
                if (value == 0)
                {
                    *--cursor = '0';
                }
                else
                {
                    if ((s64)value < 0)
                    {
                        value = -value;
                        g_outputHook('-');
                    }
                    while (value)
                    {
                        *--cursor = (s64)value % 10 + '0';
                        value = (s64)value / 10;
                    }
                }
                if (padStart && padStart < cursor)
                {
                    cursor = padStart;
                }
                while (*cursor)
                {
                    g_outputHook(*cursor++);
                }
                break;
            case 'u':
                value = NextUnsignedArg(args, sizeModifier);
                cursor = &digits[31];
                *cursor = 0;
                if (value == 0)
                {
                    *--cursor = '0';
                }
                else
                {
                    while (value)
                    {
                        *--cursor = value % 10 + '0';
                        value /= 10;
                    }
                }
                if (padStart && padStart < cursor)
                {
                    cursor = padStart;
                }
                while (*cursor)
                {
                    g_outputHook(*cursor++);
                }
                break;
            // %e and %f read a float; zero prints a lone 0, anything else FormatExponent's form.
            case 'e':
            case 'f':
            {
                f32 floatValue = NEXT_FORMAT_ARG(args, f32);
                if (floatValue == 0.0f)
                {
                    g_outputHook('0');
                }
                else
                {
                    FormatExponent(floatValue);
                }
                break;
            }
            // %s: an empty string prints (null).
            case 's':
            {
                char* string = NEXT_FORMAT_ARG(args, char*);
                if (*string == 0)
                {
                    g_outputHook('(');
                    g_outputHook('n');
                    g_outputHook('u');
                    g_outputHook('l');
                    g_outputHook('l');
                    g_outputHook(')');
                }
                else
                {
                    cursor = string;
                    while (*cursor)
                    {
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
        }
        else
        {
            g_outputHook(*fmt);
        }
    }
}

// Formats its arguments through FormatOutput to g_outputHook (RunRequestThread and the TLB set-up
// print with it).
void PrintToOutputHook(const char* fmt, ...)
{
    char* ap = (char*)__builtin_next_arg(fmt) - 56;
    FormatOutput(fmt, ap);
}

// Formats its arguments through FormatOutput into g_outputLine with BufferOutputChar, so that
// each finished line reaches PrintToDebugConsole, then puts the previous output hook back.
extern "C" void PrintBuffered(const char* fmt, ...)
{
    char* ap = (char*)__builtin_next_arg(fmt) - 56;
    OutputCharFn saved = g_outputHook;
    g_outputHook = BufferOutputChar;
    FormatOutput(fmt, ap);
    g_outputHook = saved;
}
