// SPDX-License-Identifier: CC0-1.0
// PAL reads the format string as unsigned bytes (lbu).
// The core of the formatted output: copies the plain text between conversions to the sink and
// handles each '%' conversion with ParseFormatSpec and FormatConversionArg, stopping if the sink
// fills; then flushes the sink and gives back the character count.
s32 FormatToOutputBuffer(OutputBuffer* ctx, const char* fmt, void* a2)
{
    FormatFrame loc;
    const u8* s1 = (const u8*)fmt;

    loc.va = a2;
    if (*s1 != 0) {
        do {
            // Copy the text up to the next '%', then format that conversion
            char* s2 = FindCharInString((const char*)s1, '%');
            s32 n = (s32)s2 - (s32)s1;
            if (s2 == 0) {
                n = GetStringLength((const char*)s1);
                s2 = (char*)((s32)s1 + n);
            }
            if (n != 0) {
                if (AppendToOutputBuffer(ctx, (void*)s1, n) < n) {
                    break;
                }
                s1 = (const u8*)s2;
            }
            if (*s1 == '%') {
                s32 n2 = ParseFormatSpec((s8*)s1, &loc.spec, (s32**)&loc.va);
                FormatConversionArg(&loc.spec, ctx, (u8**)&loc.va, (const char*)s1, n2);
                s1 = s1 + n2;
            }
        } while (*s1 != 0);
    }
    FlushOutputBuffer(ctx);
    return ctx->count;
}
