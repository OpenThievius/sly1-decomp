// SPDX-License-Identifier: CC0-1.0
// PAL: the path's characters are read as unsigned bytes.
s32 NormalizeDiscPath(s8* path)
{
    u8* p = (u8*)path;
    // Upper-case the path and give a file name the version suffix ";1"
    UppercaseString((char*)path);
    s32 len = GetStringLength((const char*)path);
    if (len != 0) {
        u8 last = p[len - 1];
        if (last != '\\' && last != '/') {
            AppendString(path, ";1");
            len = GetStringLength((const char*)path);
        }
    }
    u8* end = p + len;
    u8* out = p;
    u8* in = p;
    s32 count = 0;
    s32 componentLength = 0;
    s32 componentLimit = 8;
    // Copy each component back in place, cut to 8 characters before its dot and 3 after it
    while (in < end) {
        switch (*in) {
        // A separator ends a component that has characters
        case '/':
        case '\\':
            if (componentLength != 0) {
                *out++ = 0;
                componentLength = 0;
                componentLimit = 8;
                count++;
            }
            break;
        // The first dot of a component starts its extension
        case '.':
            if (componentLength != 0 && componentLimit == 8) {
                *out++ = *in;
                componentLength = 0;
                componentLimit = 3;
            }
            break;
        // The ";1" at the very end is copied whole; any other ';' falls through to be replaced
        case ';':
            if (componentLength != 0 && in == end - 2 && in[1] == '1') {
                *out++ = *in++;
                *out++ = *in;
                componentLength += 2;
                break;
            }
        // Any other character counts toward the limit, as '_' when not a letter or a digit
        default:
            if (componentLength < componentLimit) {
                if ((*in >= 'A' && *in <= 'Z') || (*in >= '0' && *in <= '9')) {
                    *out++ = *in;
                } else {
                    *out++ = '_';
                }
                componentLength++;
            }
            break;
        }
        in++;
    }
    // End the last component
    if (componentLength != 0) {
        *out = 0;
        count++;
    }
    return count;
}
