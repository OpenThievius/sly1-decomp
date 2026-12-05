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

static u8 g_outputLine[0x80];
s32 g_outputLineLength = 0;

// Waits on the status word at 0x1000F130 and writes a character to the serial
// port at 0x1000F180 (WriteConsoleChar calls it).
s32 WriteSerialChar(s32 c)
{
    while (*(volatile u32*)0x1000F130 & 0x8000) {
    }
    *(volatile u8*)0x1000F180 = c;
    return c;
}

// Gathers characters in g_outputLine and hands the line to PrintToDebugConsole at a newline or when
// it is full (PrintBuffered's output).
void BufferOutputChar(s32 c)
{
    s32 pos = g_outputLineLength;
    if (pos >= 0x7E) {
        g_outputLineLength = 0;
        g_outputLine[0x7F] = 0;
        PrintToDebugConsole(g_outputLine);
        pos = g_outputLineLength;
    }
    if (c == 0xA) {
        g_outputLineLength = 0;
        g_outputLine[pos] = (u8)c;
        g_outputLine[pos + 1] = 0;
        PrintToDebugConsole(g_outputLine);
        return;
    }
    g_outputLineLength = pos + 1;
    g_outputLine[pos] = (u8)c;
}

// Writes a character to the serial port with WriteSerialChar, a newline as a carriage return and a
// line feed; g_outputHook's default.
void WriteConsoleChar(s32 c)
{
    if (c == 10) {
        WriteSerialChar(13);
        WriteSerialChar(10);
    } else {
        WriteSerialChar(c);
    }
}

OutputCharFn g_outputHook = WriteConsoleChar;  // where formatted output sends each character

// Takes a double's bits, returns 0 for magnitudes below 1/2, 9999 for those of 2^65 and over, else
// the mantissa shifted to an integer and rounded to nearest; FormatExponent turns its scaled digits
// into an integer with it.
s32 RoundDoubleToInteger(double a)
{
    union {
        double d;
        u64 u;
    } v;
    u64 m;
    s64 e;

    v.d = a;
    m = v.u;
    // e: how far the mantissa, read as a 53-bit integer, must shift to give the value.
    e = (m << 1) >> 53;
    e -= 0x433;
    if (e < -0x35) {
        return 0;
    }
    if (e >= 13) {
        return 9999;
    }
    // Restore the implicit leading bit, then shift right with rounding (two guard bits) or left.
    m = (m << 12) >> 12;
    m |= (u64)1 << 52;
    if (e < 0) {
        e = -e;
        m >>= e - 2;
        if ((m & 3) == 3) {
            m = (m >> 2) + 1;
        } else {
            m >>= 2;
        }
    } else {
        m <<= e;
    }
    return m;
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
#define NEXT_ARG_1F7588(ap, T) (ap += 8, *(T*)(ap - 8))

// The small formatter of %c %d %u %o %x %s %e %f with l, h and a zero-padded width, writing each
// character through its character function (PrintToOutputHook and PrintBuffered call it).
void FormatOutput(const char* fmt, char* ap)
{
    char buf[32];
    char* p;
    u64 val;
    char* pad;
    s32 mod;
    s32 width;
    char c;

    for (; *fmt; fmt++)
    {
        pad = 0;
        mod = 0;
        if (*fmt == '%')
        {
        next:
            fmt++;
            switch (*fmt)
            {
            // %0N: a zero-padded width of one or two digits, at most 31. The digit buffer's left
            // part is filled with zeros and `pad` marks where the padded number starts.
            case '0':
                width = fmt[1] - '0';
                c = fmt[2];
                if ((u8)width < 10)
                {
                    if ((u32)(c - '0') < 10)
                    {
                        width = width * 10 + (c - '0');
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
                    pad = &buf[31 - width];
                    for (; width > 0; width--)
                    {
                        buf[31 - width] = '0';
                    }
                }
                goto next;
            // The size modifiers: l reads 64 bits, h 16, none 32.
            case 'l':
                mod = 'l';
                goto next;
            case 'h':
                mod = 'h';
                goto next;
            // Each integer conversion writes its digits backwards from the buffer's end, then
            // starts at the padding instead when that reaches further left.
            case 'o':
                if (mod == 'l')
                {
                    val = NEXT_ARG_1F7588(ap, u64);
                }
                else if (mod == 'h')
                {
                    val = NEXT_ARG_1F7588(ap, u16);
                }
                else
                {
                    val = NEXT_ARG_1F7588(ap, u32);
                }
                p = &buf[31];
                *p = 0;
                if (val == 0)
                {
                    *--p = '0';
                }
                else
                {
                    while (val)
                    {
                        *--p = (val & 7) + '0';
                        val >>= 3;
                    }
                }
                if (pad && pad < p)
                {
                    p = pad;
                }
                while (*p)
                {
                    g_outputHook(*p++);
                }
                break;
            case 'x':
                if (mod == 'l')
                {
                    val = NEXT_ARG_1F7588(ap, u64);
                }
                else if (mod == 'h')
                {
                    val = NEXT_ARG_1F7588(ap, u16);
                }
                else
                {
                    val = NEXT_ARG_1F7588(ap, u32);
                }
                p = &buf[31];
                *p = 0;
                if (val == 0)
                {
                    *--p = '0';
                }
                else
                {
                    while (val)
                    {
                        u64 digit = val & 15;
                        if (digit < 10)
                        {
                            *--p = digit + '0';
                        }
                        else
                        {
                            *--p = digit + 'a' - 10;
                        }
                        val >>= 4;
                    }
                }
                if (pad && pad < p)
                {
                    p = pad;
                }
                while (*p)
                {
                    g_outputHook(*p++);
                }
                break;
            case 'd':
                if (mod == 'l')
                {
                    val = NEXT_ARG_1F7588(ap, s64);
                }
                else if (mod == 'h')
                {
                    val = NEXT_ARG_1F7588(ap, s16);
                }
                else
                {
                    val = NEXT_ARG_1F7588(ap, s32);
                }
                p = &buf[31];
                *p = 0;
                if (val == 0)
                {
                    *--p = '0';
                }
                else
                {
                    if ((s64)val < 0)
                    {
                        val = -val;
                        g_outputHook('-');
                    }
                    while (val)
                    {
                        *--p = (s64)val % 10 + '0';
                        val = (s64)val / 10;
                    }
                }
                if (pad && pad < p)
                {
                    p = pad;
                }
                while (*p)
                {
                    g_outputHook(*p++);
                }
                break;
            case 'u':
                if (mod == 'l')
                {
                    val = NEXT_ARG_1F7588(ap, u64);
                }
                else if (mod == 'h')
                {
                    val = NEXT_ARG_1F7588(ap, u16);
                }
                else
                {
                    val = NEXT_ARG_1F7588(ap, u32);
                }
                p = &buf[31];
                *p = 0;
                if (val == 0)
                {
                    *--p = '0';
                }
                else
                {
                    while (val)
                    {
                        *--p = val % 10 + '0';
                        val /= 10;
                    }
                }
                if (pad && pad < p)
                {
                    p = pad;
                }
                while (*p)
                {
                    g_outputHook(*p++);
                }
                break;
            // %e and %f read a float; zero prints a lone 0, anything else FormatExponent's form.
            case 'e':
            case 'f':
            {
                f32 f = NEXT_ARG_1F7588(ap, f32);
                if (f == 0.0f)
                {
                    g_outputHook('0');
                    }
                else
                {
                        FormatExponent(f);
                }
                break;
            }
            // %s: an empty string prints (null).
            case 's':
            {
                char* str = NEXT_ARG_1F7588(ap, char*);
                if (*str == 0)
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
                    p = str;
                    while (*p)
                    {
                        g_outputHook(*p);
                        p++;
                    }
                }
                break;
            }
            case 'c':
                val = NEXT_ARG_1F7588(ap, char);
                g_outputHook(val);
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
