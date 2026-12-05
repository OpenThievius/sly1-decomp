// SPDX-License-Identifier: CC0-1.0
// The C++ runtime's type information, second part, the whole object 0x200750-0x2014D0: the
// ordering of two types, the match of a thrown type against a handler's, the routines the compiler
// calls to fill in the type information of pointers, qualified types, functions, members and
// arrays, the dynamic cast, and the type information of the builtin types; the compiler writes
// out the classes of those kinds (defined here, so their constructors stay inline), their
// vtables and type information. C++, built by the Linux cc1plus of 2.9-ee-991111
// (config/cflags.tsv, docs/TOOLCHAIN.md); the classes are named as retail's type-name strings
// spell them (docs/NAMING.md). Written for this project from retail's code.
#include "common.h"
#include "placement.h"
#include "new.h"
#include "typeinfo.h"

extern "C" int CompareStrings(const char* first, const char* second);

// A pointer type: what it points to.
class __pointer_type_info : public type_info {
public:
    const type_info& type;

    __pointer_type_info(const char* name, const type_info& target) : type_info(name), type(target) {}
};

// A qualified type: its qualifiers (1 const, 2 volatile) and the type they qualify.
class __attr_type_info : public type_info {
public:
    enum Qualifiers { NONE = 0, CONST = 1, VOLATILE = 2, CONST_VOLATILE = 3 };

    const type_info& type;
    Qualifiers attr;

    __attr_type_info(const char* name, Qualifiers qualifiers, const type_info& target)
        : type_info(name), type(target), attr(qualifiers) {}
};

// A builtin type.
class __builtin_type_info : public type_info {
public:
    __builtin_type_info(const char* name) : type_info(name) {}
};

// A function type.
class __func_type_info : public type_info {
public:
    __func_type_info(const char* name) : type_info(name) {}
};

// A pointer to member function.
class __ptmf_type_info : public type_info {
public:
    __ptmf_type_info(const char* name) : type_info(name) {}
};

// A pointer to data member.
class __ptmd_type_info : public type_info {
public:
    __ptmd_type_info(const char* name) : type_info(name) {}
};

// An array type.
class __array_type_info : public type_info {
public:
    __array_type_info(const char* name) : type_info(name) {}
};

// The type information of void (defined below with the other builtin types).
extern "C" const type_info& GetTypeInfoOfVoid(void);

// Orders type informations by comparing their names as strings (the sort order of typeid's before).
bool type_info::before(const type_info& other) const
{
    return CompareStrings(name_, other.name_) < 0;
}

// Whether a conversion from qualifiers `from` to `to` (__attr_type_info's CONST and VOLATILE bits)
// drops const or volatile, or adds one. (Macros: as inline functions they compile differently.)
#define QUALIFIERS_DROPPED(from, to) \
    (((from) & __attr_type_info::CONST) > ((to) & __attr_type_info::CONST) \
     || ((from) & __attr_type_info::VOLATILE) > ((to) & __attr_type_info::VOLATILE))
#define QUALIFIERS_ADDED(from, to) \
    (((from) & __attr_type_info::CONST) < ((to) & __attr_type_info::CONST) \
     || ((from) & __attr_type_info::VOLATILE) < ((to) & __attr_type_info::VOLATILE))

// The object a handler for `want` receives when `have` is thrown at `object`, or 0 (the exception
// runtime asks it of each catch clause).
extern "C" void* MatchThrownType(const type_info* want, const type_info* have, void* object)
{
    void* found;
    const __user_type_info* user;

    if (*want == *have)
        return object;
    found = 0;
    // A class: the handler's type must be a public base of the thrown one.
    user = dynamic_cast<const __user_type_info*>(have);
    if (user != 0) {
        found = user->findBase(*want, 1, object, 0, 0);
    } else {
        // A pointer: strip one level of const/volatile from each side; the handler may add
        // qualifiers but not drop them.
        const __pointer_type_info* from = dynamic_cast<const __pointer_type_info*>(have);
        if (from != 0) {
            const __pointer_type_info* to = dynamic_cast<const __pointer_type_info*>(want);
            if (to != 0) {
                const type_info* subFrom = &from->type;
                const type_info* subTo = &to->type;
                int cvFrom;
                int cvTo;
                const __attr_type_info* at = dynamic_cast<const __attr_type_info*>(subFrom);
                if (at != 0) {
                    cvFrom = at->attr;
                    subFrom = &at->type;
                } else {
                    cvFrom = 0;
                }
                at = dynamic_cast<const __attr_type_info*>(subTo);
                if (at != 0) {
                    cvTo = at->attr;
                    subTo = &at->type;
                } else {
                    cvTo = 0;
                }
                if (!QUALIFIERS_DROPPED(cvFrom, cvTo)) {
                    // The same type, a handler for void* (not a function), a base class, or
                    // a multi-level pointer conversion.
                    if (*subTo == *subFrom) {
                        found = object;
                    } else if (*subTo == GetTypeInfoOfVoid()
                               && dynamic_cast<const __func_type_info*>(subFrom) == 0) {
                        found = object;
                    } else if ((user = dynamic_cast<const __user_type_info*>(subFrom)) != 0) {
                        found = user->findBase(*subTo, 1, object, 0, 0);
                    } else {
                        const __pointer_type_info* pointerFrom = dynamic_cast<const __pointer_type_info*>(subFrom);
                        if (pointerFrom != 0) {
                            const __pointer_type_info* pointerTo = dynamic_cast<const __pointer_type_info*>(subTo);
                            if (pointerTo != 0) {
                                int allConst = cvTo & __attr_type_info::CONST;
                                subTo = &pointerTo->type;
                                subFrom = &pointerFrom->type;
                                // Each further level: qualifiers only added, and only where
                                // every level above is const (the qualification rules). A
                                // mismatch leaves found 0: goto, as break compiles 12 bytes longer;
                                // the qualifier strips stay spelled out, as an inline helper for
                                // them compiles longer too.
                                for (;;) {
                                    at = dynamic_cast<const __attr_type_info*>(subFrom);
                                    if (at != 0) {
                                        cvFrom = at->attr;
                                        subFrom = &at->type;
                                    } else {
                                        cvFrom = 0;
                                    }
                                    at = dynamic_cast<const __attr_type_info*>(subTo);
                                    if (at != 0) {
                                        cvTo = at->attr;
                                        subTo = &at->type;
                                    } else {
                                        cvTo = 0;
                                    }
                                    if (QUALIFIERS_DROPPED(cvFrom, cvTo))
                                        goto done;
                                    if (!allConst && QUALIFIERS_ADDED(cvFrom, cvTo))
                                        goto done;
                                    if (*subTo == *subFrom) {
                                        found = object;
                                        break;
                                    }
                                    pointerTo = dynamic_cast<const __pointer_type_info*>(subTo);
                                    pointerFrom = dynamic_cast<const __pointer_type_info*>(subFrom);
                                    if (pointerTo == 0 || pointerFrom == 0)
                                        goto done;
                                    if (!(cvTo & __attr_type_info::CONST))
                                        allConst = 0;
                                    subTo = &pointerTo->type;
                                    subFrom = &pointerFrom->type;
                                }
                            }
                        }
                    }
                }
            }
        }
    }
done:
    return found;
}

// Whether a type is a pointer type.
extern "C" bool IsPointerType(const type_info* type)
{
    const __pointer_type_info* pointer = dynamic_cast<const __pointer_type_info*>(type);
    return pointer != 0;
}

// Builds the type information of a pointer type in place.
extern "C" void FillPointerTypeInfo(void* at, const char* name, const type_info* target)
{
    new (at) __pointer_type_info(name, *target);
}

// Builds the type information of a const or volatile type in place.
extern "C" void FillQualifiedTypeInfo(void* at, const char* name, int qualifiers, const type_info* target)
{
    new (at) __attr_type_info(name, (__attr_type_info::Qualifiers)qualifiers, *target);
}

// Builds the type information of a function type in place.
extern "C" void FillFunctionTypeInfo(void* at, const char* name)
{
    new (at) __func_type_info(name);
}

// Builds the type information of a pointer to member function in place.
extern "C" void FillMemberFunctionPointerTypeInfo(void* at, const char* name)
{
    new (at) __ptmf_type_info(name);
}

// Builds the type information of a pointer to data member in place.
extern "C" void FillMemberDataPointerTypeInfo(void* at, const char* name)
{
    new (at) __ptmd_type_info(name);
}

// Builds the type information of an array type in place.
extern "C" void FillArrayTypeInfo(void* at, const char* name)
{
    new (at) __array_type_info(name);
}

// The compiler's dynamic cast: the `to` subobject of the object at `address`, whose type
// `from` gives, or 0.
extern "C" void* __dynamic_cast(const type_info& (*from)(void), const type_info& (*to)(void), int publicOnly,
                                void* address, const type_info& (*sub)(void), void* subObject)
{
    return static_cast<const __user_type_info&>(from()).findBase(to(), publicOnly, address, &sub(), subObject);
}

// The type information of the builtin types, each built in its own storage when first asked for.
void* g_voidTypeInfo[2] = { 0, 0 };
void* g_longLongTypeInfo[2] = { 0, 0 };
void* g_longTypeInfo[2] = { 0, 0 };
void* g_intTypeInfo[2] = { 0, 0 };
void* g_shortTypeInfo[2] = { 0, 0 };
void* g_boolTypeInfo[2] = { 0, 0 };
void* g_charTypeInfo[2] = { 0, 0 };
void* g_wcharTypeInfo[2] = { 0, 0 };
void* g_longDoubleTypeInfo[2] = { 0, 0 };
void* g_doubleTypeInfo[2] = { 0, 0 };
void* g_floatTypeInfo[2] = { 0, 0 };
void* g_unsignedIntTypeInfo[2] = { 0, 0 };
void* g_unsignedLongTypeInfo[2] = { 0, 0 };
void* g_unsignedLongLongTypeInfo[2] = { 0, 0 };
void* g_unsignedShortTypeInfo[2] = { 0, 0 };
void* g_unsignedCharTypeInfo[2] = { 0, 0 };
void* g_signedCharTypeInfo[2] = { 0, 0 };

// The type information of void, built on first use.
extern "C" const type_info& GetTypeInfoOfVoid(void)
{
    if (g_voidTypeInfo[0] == 0)
        new (g_voidTypeInfo) __builtin_type_info("v");
    return *(const type_info*)g_voidTypeInfo;
}

// The type information of long long, built on first use.
extern "C" const type_info& GetTypeInfoOfLongLong(void)
{
    if (g_longLongTypeInfo[0] == 0)
        new (g_longLongTypeInfo) __builtin_type_info("x");
    return *(const type_info*)g_longLongTypeInfo;
}

// The type information of long, built on first use.
extern "C" const type_info& GetTypeInfoOfLong(void)
{
    if (g_longTypeInfo[0] == 0)
        new (g_longTypeInfo) __builtin_type_info("l");
    return *(const type_info*)g_longTypeInfo;
}

// The type information of int, built on first use.
extern "C" const type_info& GetTypeInfoOfInt(void)
{
    if (g_intTypeInfo[0] == 0)
        new (g_intTypeInfo) __builtin_type_info("i");
    return *(const type_info*)g_intTypeInfo;
}

// The type information of short, built on first use.
extern "C" const type_info& GetTypeInfoOfShort(void)
{
    if (g_shortTypeInfo[0] == 0)
        new (g_shortTypeInfo) __builtin_type_info("s");
    return *(const type_info*)g_shortTypeInfo;
}

// The type information of bool, built on first use.
extern "C" const type_info& GetTypeInfoOfBool(void)
{
    if (g_boolTypeInfo[0] == 0)
        new (g_boolTypeInfo) __builtin_type_info("b");
    return *(const type_info*)g_boolTypeInfo;
}

// The type information of char, built on first use.
extern "C" const type_info& GetTypeInfoOfChar(void)
{
    if (g_charTypeInfo[0] == 0)
        new (g_charTypeInfo) __builtin_type_info("c");
    return *(const type_info*)g_charTypeInfo;
}

// The type information of wchar_t, built on first use.
extern "C" const type_info& GetTypeInfoOfWideChar(void)
{
    if (g_wcharTypeInfo[0] == 0)
        new (g_wcharTypeInfo) __builtin_type_info("w");
    return *(const type_info*)g_wcharTypeInfo;
}

// The type information of long double, built on first use.
extern "C" const type_info& GetTypeInfoOfLongDouble(void)
{
    if (g_longDoubleTypeInfo[0] == 0)
        new (g_longDoubleTypeInfo) __builtin_type_info("r");
    return *(const type_info*)g_longDoubleTypeInfo;
}

// The type information of double, built on first use.
extern "C" const type_info& GetTypeInfoOfDouble(void)
{
    if (g_doubleTypeInfo[0] == 0)
        new (g_doubleTypeInfo) __builtin_type_info("d");
    return *(const type_info*)g_doubleTypeInfo;
}

// The type information of float, built on first use.
extern "C" const type_info& GetTypeInfoOfFloat(void)
{
    if (g_floatTypeInfo[0] == 0)
        new (g_floatTypeInfo) __builtin_type_info("f");
    return *(const type_info*)g_floatTypeInfo;
}

// The type information of unsigned int, built on first use.
extern "C" const type_info& GetTypeInfoOfUnsignedInt(void)
{
    if (g_unsignedIntTypeInfo[0] == 0)
        new (g_unsignedIntTypeInfo) __builtin_type_info("Ui");
    return *(const type_info*)g_unsignedIntTypeInfo;
}

// The type information of unsigned long, built on first use.
extern "C" const type_info& GetTypeInfoOfUnsignedLong(void)
{
    if (g_unsignedLongTypeInfo[0] == 0)
        new (g_unsignedLongTypeInfo) __builtin_type_info("Ul");
    return *(const type_info*)g_unsignedLongTypeInfo;
}

// The type information of unsigned long long, built on first use.
extern "C" const type_info& GetTypeInfoOfUnsignedLongLong(void)
{
    if (g_unsignedLongLongTypeInfo[0] == 0)
        new (g_unsignedLongLongTypeInfo) __builtin_type_info("Ux");
    return *(const type_info*)g_unsignedLongLongTypeInfo;
}

// The type information of unsigned short, built on first use.
extern "C" const type_info& GetTypeInfoOfUnsignedShort(void)
{
    if (g_unsignedShortTypeInfo[0] == 0)
        new (g_unsignedShortTypeInfo) __builtin_type_info("Us");
    return *(const type_info*)g_unsignedShortTypeInfo;
}

// The type information of unsigned char, built on first use.
extern "C" const type_info& GetTypeInfoOfUnsignedChar(void)
{
    if (g_unsignedCharTypeInfo[0] == 0)
        new (g_unsignedCharTypeInfo) __builtin_type_info("Uc");
    return *(const type_info*)g_unsignedCharTypeInfo;
}

// The type information of signed char, built on first use.
extern "C" const type_info& GetTypeInfoOfSignedChar(void)
{
    if (g_signedCharTypeInfo[0] == 0)
        new (g_signedCharTypeInfo) __builtin_type_info("Sc");
    return *(const type_info*)g_signedCharTypeInfo;
}
