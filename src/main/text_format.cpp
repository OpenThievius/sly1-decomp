// SPDX-License-Identifier: CC0-1.0
// The file from 0x1E08F8 to 0x1E2420 (its .rodata from 0x24E1C0, its .data from 0x275940): the
// text formatter (ParseFormatSpec to FormatToStringBounded, its digits g_hexDigits, its jump
// tables and strings), the string functions, the recursive lock and the render thread. It starts
// at an exact edge (commentary_best_time.cpp's end) and could itself be several files. Its end in
// the code is a choice: on_off_object.cpp's .data provably starts at 0x275970 (that file says why);
// this file's .rodata ends with FormatConversionArg's jump table (0x24E4A0), and no function from
// 0x1E1DB8 to 0x1E2420 reads the next file's data, so any function start in that range can begin
// the next file. The cut is at 0x1E2420, after CreateRenderThread, the last reader of this file's
// .data (g_mainAndRenderThreads), where the on-off objects begin. Its name is ours, after the text
// formatter, which holds most of its code.
#include "common.h"
#include "asm_func.h"
#include "on_off_object.h"
#include "collider.h"
#include "world.h"
#include "camera_controller.h"
#include "camera.h"
#include "globals.h"
#include "buffered_stream.h"
#include "key_id.h"
#include "load_progress.h"
#include "output_buffer.h"
#include "game_progress.h"
#include "flag_table.h"
#include "semaphore_params.h"
#include "thread_params.h"
#include "memory_card.h"
#include "screen_element.h"
#include "vu0.h"
#include "fpu.h"
#include "pad_record.h"
#include "ramp_profile.h"
#include "value_range.h"
#include "functions/heap.h"
#include "functions/path_follower.h"
#include "functions/render_frame.h"
#include "functions/warp_menu.h"
#include "double_bits.h"

// The stack room of an output buffer as the format functions declare one: its header and the
// 0x400 bytes AppendToOutputBuffer fills before it flushes.
struct OutputBufferStorage { u8 bytes[0x420]; };

// A lock one thread may take again (InitRecursiveLock, EnterRecursiveLock, LeaveRecursiveLock):
// how many times its holder took it, the holder's thread id (-1 for none) and the semaphore.
struct RecursiveLock { s32 count; s32 last; s32 sema; };

// A conversion of the formatter (FormatToOutputBuffer): ParseFormatSpec parses it from a '%' on, and
// FormatConversionArg hands it to the writer of its kind (FormatStringArg strings, FormatIntegerArg
// integers, FormatFloatArg floats).
struct FormatSpec {
    s32 left;       // 0x00: '-'
    s32 plus;       // 0x04: '+'
    s32 space;      // 0x08: ' '
    s32 alt;        // 0x0C: '#'
    s32 zero;       // 0x10: '0'
    s32 noprec;     // 0x14: the precision given as zero
    s32 width;      // 0x18
    s32 prec;       // 0x1C
    s32 length;     // 0x20: 1 'h', 2 'l' or 'L'
    s32 vectorCount; // 0x24: a vector's count (3, or 4 for an upper-case letter)
    s32 matrixRows; // 0x28: a matrix's rows ('v' for one)
    u8 conv;        // 0x2C: the conversion letter, in lower case
    s8 pad2D[3];
    s32 upper;      // 0x30: the letter was upper case
};

// FormatToOutputBuffer's frame: the conversion it parses, then the argument pointer.
struct FormatFrame {
    FormatSpec spec;    // the conversion spec, at sp + 0
    u8 pad34[0x40 - 0x34];
    void* va;           // the argument pointer, at sp + 0x40
    u8 pad44[0xC];
};

struct IntegerArg {
    u64 v;
};

struct PaddedOutput : OutputBuffer {
    void Pad(u8 ch, s32 count)
    {
        u8 buf = ch;
        while (count-- > 0) {
            if (AppendToOutputBuffer(this, (void*)&buf, 1) != 1) {
                break;
            }
        }
    }
};

extern u8 g_charClassFlags[];
extern u8 g_renderThreadStack[];
extern u8 g_globalPointer[];

s32 FormatToOutputBuffer(OutputBuffer* ctx, const char* fmt, void* args);
s32 PrintFormattedVa(const char* fmt, void* ap);
s32 FormatToStringVa(char* dst, const char* fmt, void* ap);
s32 FormatToStringBoundedVa(char* dst, s32 cap, const char* a, void* b);
s32 ParseFormatSpec(s8* at, FormatSpec* spec, s32** va);
void FormatConversionArg(FormatSpec* sp, OutputBuffer* c, u8** va, const char* fmt, s32 len);
s32 ParseSignedDecimal(s8* s, s32* out);
s32 ExtractIntegerSign(FormatSpec* self, void* dst);
s32 GetConversionRadix(s8 c);
s32 WriteIntegerDigits(u8* buf, s32 len, u64 value, u32 radixArg);
void FormatStringArg(FormatSpec* self, PaddedOutput* ctx, const char* str);
void FormatIntegerArg(FormatSpec* sp, OutputBuffer* c, u64 v);
void FormatFloatArg(FormatSpec* sp, OutputBuffer* c, double value);
s32 FormatFloatDigits(char* buf, s32 capacity, FormatSpec* sp, double value);
s32 GetDecimalExponent(double v);
char* FindCharInString(const char* s, s32 c);
void* CopyString(void* dst, const char* src);
void UppercaseString(char* p);
s32 CreateLockSemaphore(s32 initCount, s32 maxCount);
void SetThreadPriority(s32 a, s32 b);
s32 MakeThread(ThreadParams* p);

extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" s32 GetStringLength(const char* s);
extern "C" s32 NewSemaphore(void* self);
extern "C" s32 PostSemaphore(s32 sema);
extern "C" s32 AwaitSemaphore(s32 sema);
extern "C" s32 GetCurrentThreadId(void);
extern "C" u64 DivideUnsigned64(u64 num, u64 den);
extern "C" s64 RemainderUnsigned64(u64 num, u64 den);
extern "C" f32 Power(f32 x, f32 y);
extern "C" f32 LogarithmBase10(f32 x);
extern "C" double ConvertFloatToDouble(f32 x);
extern "C" f32 ConvertDoubleToFloat(double a);
extern "C" s32 ConvertDoubleToS32(double a);
extern "C" double ConvertS32ToDouble(s32 a);
extern "C" double AddDoubles(double a, double b);
extern "C" double SubtractDoubles(double a, double b);
extern "C" double MultiplyDoubles(double a, double b);
extern "C" s32 CompareDoubles(double a, double b);

// The file's .data, in retail's order; the labels only its assembly reads are included.
u8 g_hexDigits[0x18] = "0123456789abcdef";
ThreadIds g_mainAndRenderThreads = { 0, 0 };
u8 g_backgroundJobThread[4] = { 0 };
s32 g_movieDecodeThread = 0;

// Reads an optional minus sign and decimal digits from s into *out and gives how many characters
// were read.
s32 ParseSignedDecimal(s8* s, s32* out)
{
    s8* p = s;
    s32 sign = 1;
    s32 value = 0;
    s32 count = 0;
    u8 c;

    if (*p == 0x2D) {
        sign = -1;
    }
    if (sign == -1) {
        p++;
        count = 1;
    }
    c = *p;
    if ((u32)(c - 0x30) < 10) {
        do {
            value = value * 10 + ((s8)c - 0x30);
            p++;
            c = *p;
            count++;
        } while ((u32)(c - 0x30) < 10);
    }
    *out = value * sign;
    return count;
}

// Parses the format conversion starting at the '%' into spec and returns how many characters it
// used. A small state machine reads the flags (- + space # 0), width and precision (a number or *
// from the arguments), the length modifier (including vector and matrix counts) and the conversion
// letter, whose upper case sets the upper flag.
s32 ParseFormatSpec(s8* at, FormatSpec* spec, s32** va)
{
    s32 state = 0;
    s8* p = at;
    s32 next;

    FillMemory(spec, 0, 0x34);
    if (*at != 0) {
        for (;;) {
            s32 adv = 0;
            next = state;
            switch (state) {
            // The '%' (a "%%" is complete at once)
            case 0: {
                s8 c = *p;
                if (c != 0x25) {
                    next = 6;
                } else {
                    s8 d = p[1];
                    next = 1;
                    if (d == c) {
                        spec->conv = d;
                        next = 6;
                        adv = 2;
                    } else {
                        adv = 1;
                    }
                }
                break;
            }
            // The flags: - + space # 0
            case 1:
                switch ((s8)((u8)*p - 0x20)) {
                case 13:
                    spec->left = 1;
                    adv = 1;
                    break;
                case 11:
                    spec->plus = 1;
                    adv = 1;
                    break;
                case 0:
                    spec->space = 1;
                    adv = 1;
                    break;
                case 3:
                    spec->alt = 1;
                    adv = 1;
                    break;
                case 16:
                    spec->zero = 1;
                    adv = 1;
                    break;
                default:
                    next = 2;
                    break;
                }
                break;
            // The width (a number, or '*' from the arguments, negative meaning left-aligned),
            // and a '.' that announces a precision
            case 2:
                if (*p == 0x2A) {
                    s32* ap = *va;
                    s32 w;
                    *va = ap + 2;
                    w = *ap;
                    spec->width = w;
                    if (w < 0) {
                        w = (w < 0) ? -w : w;
                        spec->left = 1;
                        spec->width = w;
                    }
                    adv = 1;
                } else {
                    adv = ParseSignedDecimal(p, &spec->width);
                }
                if (p[adv] == 0x2E) {
                    next = 3;
                    adv++;
                } else {
                    next = 4;
                }
                break;
            // The precision; an explicit 0 is remembered as noprec
            case 3:
                if (*p == 0x2A) {
                    s32* ap = *va;
                    s32 w;
                    *va = ap + 2;
                    w = *ap;
                    adv = 1;
                    w = (w < 0) ? -w : w;
                    spec->prec = w;
                } else {
                    adv = ParseSignedDecimal(p, &spec->prec);
                }
                spec->noprec = spec->prec == 0;
                next = 4;
                break;
            // The length: h is 16 bits, l, ll, L and q are 64; v and V a vector of 3 or 4 floats,
            // m and M a 3 by 3 or 4 by 4 matrix
            case 4: {
                switch ((s8)((u8)*p - 0x4C)) {
                case 28:
                    spec->length = 1;
                    adv = 1;
                    break;
                case 32:
                    adv = 1;
                    if (p[1] != 0x6C) {
                        spec->length = 2;
                        break;
                    }
                    // fall through
                case 0:
                case 37:
                    spec->length = 2;
                    adv++;
                    break;
                case 1:
                case 10:
                case 33:
                case 42: {
                    s32 a = 3;
                    s32 r = 1;
                    s32 d;
                    s32 l;
                    if (g_charClassFlags[(s8)(u8)*p] & 1) {
                        a = 4;
                    }
                    spec->vectorCount = a;
                    d = *p;
                    l = (g_charClassFlags[d] & 1) ? d + 0x20 : d;
                    if (l ^ 0x76) {
                        r = a;
                    }
                    spec->matrixRows = r;
                    adv = 1;
                    break;
                }
                default:
                    break;
                }
                next = 5;
                break;
            }
            // The conversion letter, lower-cased, an upper-case one setting the upper flag
            case 5:
                if (*p != 0x25) {
                    s32 e = *p;
                    s32 f;
                    s32 l;
                    spec->upper = g_charClassFlags[e] & 1;
                    f = *p;
                    l = (g_charClassFlags[f] & 1) ? f + 0x20 : f;
                    spec->conv = l;
                }
                adv = 1;
                next = 6;
                break;
            default:
                return p - at;
            }
            p += adv;
            state = next;
            if (*p == 0 || next == 6) {
                break;
            }
        }
    }
    return p - at;
}

// Writes a %s argument: "(null)" for a null pointer, truncated to the precision, padded to the
// width on the left (zeros if the zero flag is set) or on the right.
void FormatStringArg(FormatSpec* self, PaddedOutput* ctx, const char* str)
{
    s32 n;
    s32 right;
    s32 left;
    u8 pad;

    if (str == 0) {
        str = "(null)";
    }
    right = 0;
    n = GetStringLength(str);
    left = 0;
    if (self->prec != 0 && self->prec < n) {
        n = self->prec;
    } else if (self->noprec != 0) {
        n = 0;
    }
    if (n < self->width) {
        pad = (self->zero != 0) ? 0x30 : 0x20;
        s32 d = self->width - n;
        if (self->left != 0) {
            right = d;
        } else {
            left = d;
        }
    }
    ctx->Pad(pad, left);
    AppendToOutputBuffer(ctx, (void*)str, n);
    ctx->Pad(0x20, right);
}

// Prepares an integer argument for printing as an unsigned number: for the short length it
// zero-extends the low 16 bits, and for d and i of the three lengths (16, 32, 64 bits) it negates a
// negative value in place. Gives 1 if it was negative.
s32 ExtractIntegerSign(FormatSpec* self, void* dst)
{
    s32 ret = 0;
    // Widen the argument to 64 bits: a short's low 16 bits, an int's high word cleared
    if (self->length != 1) {
        if (self->length < 2) {
            if (self->length == 0) {
                *(u32*)((u8*)dst + 4) = 0;
            }
        }
    } else {
        *(u64*)dst = *(u16*)dst;
    }
    // Signed conversions print the magnitude
    if (self->conv == 'd' || self->conv == 'i') {
        switch (self->length) {
        case 0:
            if (*(s32*)dst < 0) {
                *(s32*)dst = -*(s32*)dst;
                ret = 1;
            }
            break;
        case 1:
            if (*(s16*)dst < 0) {
                *(s16*)dst = -*(u16*)dst;
                ret = 1;
            }
            break;
        case 2:
            if (*(s64*)dst < 0) {
                *(s64*)dst = -*(s64*)dst;
                ret = 1;
            }
            break;
        }
    }
    return ret;
}

// Gives the radix a format conversion letter stands for: 2 for b or B, 8 for o, 16 for x, and 10
// for d, i, u and anything else.
s32 GetConversionRadix(s8 c)
{
    switch (c) {
    case 0x64:
    case 0x69:
    case 0x75:
        return 10;
    case 0x42:
    case 0x62:
        return 2;
    case 0x6F:
        return 8;
    case 0x78:
        return 16;
    }
    return 10;
}

// Writes value in the given radix into buf, most significant digit first, and gives the digit
// count. The digits are produced from the end of the buffer backwards and then moved to the front.
s32 WriteIntegerDigits(u8* buf, s32 len, u64 value, u32 radixArg)
{
    u64 radix = radixArg;
    u8* end = buf + len;
    u8* stop = end;
    u64 v = value;
    do {
        s64 digit = RemainderUnsigned64(v, radix);
        end--;
        *end = g_hexDigits[(s32)digit];
        v = DivideUnsigned64(v, radix);
    } while (v != 0 && end >= buf);
    s32 count = stop - end;
    if (count != 0 && buf < end) {
        CopyMemory(buf, end, count);
    }
    return count;
}

// Writes one integer conversion into the sink, honouring the spec: sign (d, i), the alternate
// prefix (0b, 0, 0x), precision as minimum digits, width with left, zero or space padding, upper
// case, and the case of a zero value with an explicit precision of zero printing nothing.
void FormatIntegerArg(FormatSpec* self, OutputBuffer* sink, u64 value)
{
    char buf[0x50];
    char pfx[0x10];
    char padc[0x10];
    IntegerArg val;
    s32 total;
    s32 lead;
    s32 trail;
    s32 zeros;
    s32 plen;
    s32 ndig;
    s32 n;

    val.v = value;
    // A precision turns zero padding off; a zero with an explicit precision of 0 prints no digits
    if (self->noprec != 0 || self->prec != 0) {
        self->zero = 0;
    }
    if (self->noprec != 0 && val.v == 0) {
        plen = 0;
        zeros = 0;
        ndig = 0;
    } else {
        // The sign or the alternate prefix, then the digits; zeros make up the precision
        s32 neg = ExtractIntegerSign(self, &val);
        zeros = self->prec;
        pfx[0] = 0;
        switch ((u8)self->conv) {
        case 'd':
        case 'i':
            if (neg) {
                __builtin_strcpy(pfx, "-");
            } else if (self->plus) {
                __builtin_strcpy(pfx, "+");
            } else if (self->space) {
                __builtin_strcpy(pfx, " ");
            }
            zeros -= GetStringLength(pfx);
            break;
        case 'b':
            if (self->alt) {
                __builtin_strcpy(pfx, "0b");
            }
            break;
        case 'o':
            if (self->alt) {
                __builtin_strcpy(pfx, "0");
            }
            break;
        case 'x':
            if (self->alt) {
                __builtin_strcpy(pfx, "0x");
            }
            break;
        }
        plen = GetStringLength(pfx);
        ndig = WriteIntegerDigits((u8*)buf, 0x40, val.v, GetConversionRadix(self->conv));
        zeros -= ndig;
        zeros = zeros >= 0 ? zeros : 0;
    }
    buf[ndig] = 0;
    if (self->upper) {
        UppercaseString(pfx);
        UppercaseString(buf);
    }
    // Pad to the width: spaces before or after, or zeros between the prefix and the digits
    total = plen + zeros + ndig;
    lead = 0;
    trail = 0;
    if (total < self->width) {
        s32 rem = self->width - total;
        if (self->left) {
            trail = rem;
        } else if (self->zero == 0) {
            lead = rem;
        } else if (ndig != 0) {
            zeros += rem;
        } else {
            lead = rem;
        }
    }
    // Spaces, prefix, zeros, digits, spaces
    padc[0] = ' ';
    n = lead;
    while (n-- > 0) {
        if (AppendToOutputBuffer(sink, padc, 1) != 1) {
            break;
        }
    }
    AppendToOutputBuffer(sink, pfx, plen);
    padc[0] = '0';
    n = zeros;
    while (n-- > 0) {
        if (AppendToOutputBuffer(sink, padc, 1) != 1) {
            break;
        }
    }
    AppendToOutputBuffer(sink, buf, ndig);
    padc[0] = ' ';
    n = trail;
    while (n-- > 0) {
        if (AppendToOutputBuffer(sink, padc, 1) != 1) {
            break;
        }
    }
}

// Gives the decimal exponent of v, the floor of its base 10 logarithm; 0 for a value that is not
// positive.
s32 GetDecimalExponent(double v)
{
    s32 i;
    if (CompareDoubles(v, 0.0) > 0) {
        double l = ConvertFloatToDouble(LogarithmBase10(ConvertDoubleToFloat(v)));
        i = ConvertDoubleToS32(l);
        if (CompareDoubles(l, 0.0) < 0 && CompareDoubles(l, ConvertS32ToDouble(i)) != 0)
            i--;
    } else {
        i = 0;
    }
    return i;
}

// Gives the character of the decimal digit of the value at position b (a is the value's decimal
// exponent): '0' outside the 15 digits that follow the first, else the value scaled by 10^-b,
// truncated, modulo 10.
s8 GetDecimalDigit(double self0, s32 a, s32 b)
{
    double self = self0;
    s32 idx;
    if (a < b || a - 15 >= b) {
        idx = 0;
    } else {
        f32 t = Power(10.0f, (f32)(-b));
        double p = MultiplyDoubles(self, ConvertFloatToDouble(t));
        self = TruncateDouble(p);
        p = TruncateDouble(MultiplyDoubles(self, 0.1));
        p = MultiplyDoubles(p, 10.0);
        idx = ConvertDoubleToS32(SubtractDoubles(self, p));
    }
    return ((s8*)&g_hexDigits)[idx];
}

// Writes the digits of a float conversion (e, f or g, per spec) into buf, rounding by adding half a
// unit of the last digit, and returns the length. Gives "(nan)" or "(inf)" for those values. For g
// it picks exponent form when the exponent is below -4 or at least the precision and strips
// trailing zeros.
s32 FormatFloatDigits(char* buf, s32 capacity, FormatSpec* sp, double v)
{
    DoubleBits bits;
    bits.d = v;
    // Infinity and NaN
    if ((bits.u & 0x7FF0000000000000UL) == 0x7FF0000000000000UL) {
        const char* s = (bits.u & 0x000FFFFFFFFFFFFFUL) ? "(nan)" : "(inf)";
        CopyString(buf, (char*)s);
        return GetStringLength(buf);
    }
    char* out = buf;
    // Exponent form for e, and for g when the exponent is out of the precision's range
    s32 e = GetDecimalExponent(v);
    s32 isE = sp->conv == 'e';
    if (sp->conv == 'g') {
        if (e < -4 || e >= sp->prec) {
            isE = 1;
            sp->prec = sp->prec - 1;
        }
    }
    s32 base = 0;
    if (isE) base = e;
    s32 prec = sp->prec;
    // Round by half a unit of the last digit kept, which may carry the exponent up
    f32 p = Power(10.0f, (f32)(base - prec));
    double r = AddDoubles(v, MultiplyDoubles(ConvertFloatToDouble(p), 0.5));
    s32 e2 = GetDecimalExponent(r);
    if (e < GetDecimalExponent(r)) e = e2;
    s32 n, i;
    // The digits before the point: one in exponent form, else the integer part
    if (isE) {
        n = 1;
        i = e;
    } else if (e >= 0) {
        i = e;
        n = e + 1;
    } else {
        n = 1;
        i = 0;
    }
    while (n-- > 0) {
        *out++ = GetDecimalDigit(r, e, i--);
    }
    // The point and the precision's digits (g strips trailing zeros and a bare point)
    if (sp->noprec == 0) {
        *out++ = '.';
        n = sp->prec;
        while (n-- > 0) {
            *out++ = GetDecimalDigit(r, e, i--);
        }
        if (sp->conv == 'g' && buf < out) {
            while (buf < out && out[-1] == '0') out--;
            if (buf < out && out[-1] == '.') out--;
        }
    }
    // The exponent: e, its sign and three digits
    if (isE) {
        *out++ = 'e';
        if (e < 0) {
            *out++ = '-';
            e = -e;
        } else {
            *out++ = '+';
        }
        s32 d = (s32)Power(10.0f, 2.0f);
        for (s32 k = 2; k >= 0; k--) {
            *out++ = g_hexDigits[e / d];
            e = (e % d) * 10;
        }
    }
    return out - buf;
}

// Writes one floating-point conversion into the sink: default precision 6 (1 for g without one),
// the sign (- + or space), the digits from FormatFloatDigits, then padding to the width with spaces
// or zeros, or to the right when left-aligned.
void FormatFloatArg(FormatSpec* spec, OutputBuffer* ctx, double value)
{
    char buf[0x1C0];
    char sign[16];
    char padc[16];
    s32 zeros = 0;
    s32 left;
    s32 lead;
    s32 n;
    s32 len;
    s32 slen;
    s32 width;
    s32 total;
    s32 neg;
    // The default precision, 6 (1 for g with an explicit 0)
    if (spec->prec == 0 && spec->noprec == 0) {
        spec->prec = 6;
    } else if (spec->noprec != 0 && spec->conv == 0x67) {
        spec->prec = 1;
    }
    // The sign, then the digits
    neg = value < 0.0;
    if (neg) value = 0.0 - value;
    sign[0] = 0;
    if (neg) __builtin_strcpy(sign, "-");
    else if (spec->plus) __builtin_strcpy(sign, "+");
    else if (spec->space) __builtin_strcpy(sign, " ");
    slen = GetStringLength(sign);
    len = FormatFloatDigits(buf, 0x1B5, spec, value);
    buf[len] = 0;
    if (spec->upper) UppercaseString(buf);
    // Pad to the width: spaces before or after, or zeros after the sign
    width = spec->width;
    total = slen + len;
    lead = 0;
    left = 0;
    if (total < width) {
        s32 pad = width - total;
        if (spec->left) left = pad;
        else if (spec->zero && len != 0) zeros = pad;
        else lead = pad;
    }
    padc[0] = ' ';
    n = lead;
    while (n-- > 0) {
        if (AppendToOutputBuffer(ctx, padc, 1) != 1) break;
    }
    n = zeros;
    AppendToOutputBuffer(ctx, sign, slen);
    padc[0] = '0';
    while (n-- > 0) {
        if (AppendToOutputBuffer(ctx, padc, 1) != 1) break;
    }
    AppendToOutputBuffer(ctx, buf, len);
    n = left;
    padc[0] = ' ';
    while (n-- > 0) {
        if (AppendToOutputBuffer(ctx, padc, 1) != 1) break;
    }
}

// Writes one parsed conversion of a printf-style format: %% and %c directly, %s via
// FormatStringArg, %p as hex with precision 8, b d i o u x via FormatIntegerArg, e f g via
// FormatFloatArg (vectors and matrices as braces, one row per line, where vectorCount is set), %n
// stores the count, an unknown conversion is copied as text. Arguments are 8-byte slots.
void FormatConversionArg(FormatSpec* sp, OutputBuffer* c, u8** va, const char* fmt, s32 len)
{
    u64 v;
    switch (sp->conv) {
    case '%':
        AppendToOutputBuffer(c, (void*)&sp->conv, 1);
        return;
    case 'c': {
        signed char buf[16];
        u8* p = *va;
        *va = p + 8;
        s32 ch = *(s8*)p;
        buf[0] = ch;
        AppendToOutputBuffer(c, (void*)buf, 1);
        return;
    }
    case 's': {
        u8* p = *va;
        *va = p + 8;
        FormatStringArg(sp, (PaddedOutput*)c, *(const char**)p);
        return;
    }
    // A pointer prints as 8 hex digits
    case 'p':
        sp->prec = 8;
        sp->conv = 'x';
        sp->length = 0;
    case 'b': case 'd': case 'i': case 'o': case 'u': case 'x':
        switch (sp->length) {
        case 0: case 1: { u8* p = *va; *va = p + 8; v = *(u32*)p; break; }
        case 2: { u8* p = *va; *va = p + 8; v = *(u64*)p; break; }
        }
        FormatIntegerArg(sp, c, v);
        return;
    case 'e': case 'f': case 'g':
        // A vector or matrix: a pointer to floats, printed as rows in braces
        if (sp->vectorCount != 0) {
            const char* newline = "
";
            u8* a = *va;
            const char* rowSeparator = ",
";
            const char* rowOpen = "{ ";
            *va = a + 8;
            const char* separator = ", ";
            const char* rowClose = " }";
            f32* fp = *(f32**)a;
            if (sp->matrixRows >= 2) {
                AppendToOutputBuffer(c, (void*)newline, GetStringLength(newline));
            }
            for (s32 i = 0; i < sp->matrixRows; ) {
                s32 next;
                if (i != 0) {
                    AppendToOutputBuffer(c, (void*)rowSeparator, GetStringLength(rowSeparator));
                }
                next = i + 1;
                AppendToOutputBuffer(c, (void*)rowOpen, GetStringLength(rowOpen));
                for (s32 j = 0; j < sp->vectorCount; j++) {
                    if (j != 0) {
                        AppendToOutputBuffer(c, (void*)separator, GetStringLength(separator));
                    }
                    FormatFloatArg(sp, c, ConvertFloatToDouble(*fp++));
                }
                AppendToOutputBuffer(c, (void*)rowClose, GetStringLength(rowClose));
                i = next;
            }
            if (sp->matrixRows >= 2) {
                AppendToOutputBuffer(c, (void*)newline, GetStringLength(newline));
            }
        } else {
            u8* p = *va;
            *va = p + 8;
            FormatFloatArg(sp, c, *(double*)p);
        }
        return;
    case 'n':
        switch (sp->length) {
        case 0: { u8* p = *va; *va = p + 8; **(s32**)p = c->count; break; }
        case 1: { u8* p = *va; *va = p + 8; s16* q = *(s16**)p; s32 n = c->count; *q = n; break; }
        case 2: { u8* p = *va; *va = p + 8; **(s64**)p = c->count; break; }
        }
        return;
    default:
        AppendToOutputBuffer(c, (void*)fmt, len);
        return;
    }
}

// The core of the formatted output: copies the plain text between conversions to the sink and
// handles each '%' conversion with ParseFormatSpec and FormatConversionArg, stopping if the sink
// fills; then flushes the sink and gives back the character count.
s32 FormatToOutputBuffer(OutputBuffer* ctx, const char* fmt, void* args)
{
    FormatFrame loc;
    const char* cursor = fmt;

    loc.va = args;
    if (*cursor != 0) {
        do {
            // Copy the text up to the next '%', then format that conversion
            char* percent = FindCharInString(cursor, '%');
            s32 n = (s32)percent - (s32)cursor;
            if (percent == 0) {
                n = GetStringLength(cursor);
                percent = (char*)((s32)cursor + n);
            }
            if (n != 0) {
                if (AppendToOutputBuffer(ctx, (void*)cursor, n) < n) {
                    break;
                }
                cursor = percent;
            }
            if (*cursor == '%') {
                s32 specLength = ParseFormatSpec((s8*)cursor, &loc.spec, (s32**)&loc.va);
                FormatConversionArg(&loc.spec, ctx, (u8**)&loc.va, cursor, specLength);
                cursor = cursor + specLength;
            }
        } while (*cursor != 0);
    }
    FlushOutputBuffer(ctx);
    return ctx->count;
}

// Formats to the output buffer opened with -1 as its destination and gives the character count.
s32 PrintFormattedVa(const char* fmt, void* ap)
{
    OutputBufferStorage buf;
    InitOutputBuffer((OutputBuffer*)&buf, -1);
    s32 n = FormatToOutputBuffer((OutputBuffer*)&buf, fmt, ap);
    DestroyOutputBuffer((OutputBuffer*)&buf, 2);
    return n;
}

// Prints with the arguments after fmt; rebuilds the register-saved argument list for
// PrintFormattedVa.
extern "C" s32 PrintFormatted(const char* fmt, ...)
{
    void* ap = (char*)__builtin_next_arg(fmt) - 56;
    return PrintFormattedVa(fmt, ap);
}

// Formats into dst (unbounded), terminates it and gives the length.
s32 FormatToStringVa(char* dst, const char* fmt, void* ap)
{
    OutputBufferStorage buf;
    InitStringOutputBuffer((OutputBuffer*)&buf, (u8*)dst, 0);
    s32 n = FormatToOutputBuffer((OutputBuffer*)&buf, fmt, ap);
    dst += n;
    *dst = 0;
    DestroyOutputBuffer((OutputBuffer*)&buf, 2);
    return n;
}

// Formats the arguments after fmt into dst; rebuilds the register-saved argument list for
// FormatToStringVa.
s32 FormatToString(char* dst, const char* fmt, ...)
{
    void* ap = (char*)__builtin_next_arg(fmt) - 48;
    return FormatToStringVa(dst, fmt, ap);
}

// Formats into dst at most cap bytes long, always terminated. Gives the length, or -1 when the
// output did not fit.
s32 FormatToStringBoundedVa(char* dst, s32 cap, const char* a, void* b)
{
    u8 buf[0x420];
    s32 n;

    InitStringOutputBuffer((OutputBuffer*)buf, (u8*)dst, cap);
    n = FormatToOutputBuffer((OutputBuffer*)buf, a, b);
    if (n >= cap) {
        n = -1;
        dst[cap - 1] = 0;
    } else {
        dst[n] = 0;
    }
    DestroyOutputBuffer((OutputBuffer*)buf, 2);
    return n;
}

LINKER_REMNANT(func_001E20B0);

// Formats the arguments after fmt into dst, at most cap bytes; rebuilds the register-saved argument
// list for FormatToStringBoundedVa.
s32 FormatToStringBounded(char* dst, s32 cap, const char* fmt, ...)
{
    void* ap = (char*)__builtin_next_arg(fmt) - 40;
    return FormatToStringBoundedVa(dst, cap, fmt, ap);
}

LINKER_REMNANT(func_001E20F8);

// The length of a zero-terminated string (strlen).
extern "C" s32 GetStringLength(const char* s) { s32 length = 0; while (*s) { s++; length++; } return length; }

// Copies src, including its terminator, to dst and gives dst.
void* CopyString(void* dst, const char* src)
{
    s32 n = GetStringLength(src);
    CopyMemory(dst, (void*)src, n + 1);
    return dst;
}

// Appends src to dst, including its terminator, and gives dst.
void* AppendString(void* dst, const char* src)
{
    s32 len = GetStringLength((const char*)dst);
    s32 n = GetStringLength(src);
    CopyMemory((u8*)dst + len, (void*)src, n + 1);
    return dst;
}

// Gives the first place c occurs in s, or null.
char* FindCharInString(const char* s, s32 c)
{
    while (*s != 0) {
        if ((s8)*s == c) {
            return (char*)s;
        }
        s++;
    }
    return 0;
}

LINKER_REMNANT(func_001E2210);

// Turns lower-case letters (those with bit 2 in the character class table) into upper case, in
// place.
void UppercaseString(char* p)
{
    while (*p != 0) {
        s32 c = *p;
        s32 r = c;
        if (g_charClassFlags[c] & 2) {
            r = c - 0x20;
        }
        *p = r;
        p++;
    }
}

// Creates a system semaphore with the given initial and maximum counts and gives its id.
s32 CreateLockSemaphore(s32 initCount, s32 maxCount)
{
    SemaphoreParams params;

    FillMemory(&params, 0, 0x18);
    params.initCount = initCount;
    params.maxCount = maxCount;
    return NewSemaphore(&params);
}

LINKER_REMNANT(func_001E22B8);

// Sets up a lock with no holder and a binary semaphore.
void InitRecursiveLock(RecursiveLock* self)
{
    self->last = -1;
    self->sema = CreateLockSemaphore(1, 1);
}

// Takes the lock: a thread that already holds it just counts one more entry, any other waits on the
// semaphore and becomes the holder.
void EnterRecursiveLock(RecursiveLock* self)
{
    s32 key = GetCurrentThreadId();
    if (key != self->last) {
        (void)AwaitSemaphore(self->sema);
        self->last = key;
        self->count = 1;
    } else {
        self->count++;
    }
}

// Gives up one entry; the last one clears the holder and posts the semaphore.
void LeaveRecursiveLock(RecursiveLock* self)
{
    if (--self->count == 0) {
        self->last = -1;
        PostSemaphore(self->sema);
    }
}

LINKER_REMNANT(func_001E2390);

// Raises the calling thread to priority 4, remembers it as the main thread, and creates (without
// starting) the render thread: 0x20000 bytes of stack, priority 2.
void CreateRenderThread(void)
{
    ThreadParams l;

    g_mainAndRenderThreads.main = GetCurrentThreadId();
    SetThreadPriority(g_mainAndRenderThreads.main, 4);
    (void)FillMemory(&l, 0, sizeof(l));
    l.stackSize = 0x20000;
    l.stack = g_renderThreadStack;
    l.priority = 2;
    l.gp = g_globalPointer;
    l.entry = RunRenderThread;
    g_mainAndRenderThreads.render = MakeThread(&l);
}
