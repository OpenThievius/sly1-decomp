// SPDX-License-Identifier: CC0-1.0
// The C++ runtime's type information of the types that are not classes, and what works on types of any
// kind: their order, the match of a thrown type with a handler's, and dynamic_cast.
#include "common.h"
#include "new.h"
#include "typeinfo.h"
#include "functions/string_compare.h"
#include "functions/type_info_kinds.h"

class __pointer_type_info : public type_info {
public:
    const type_info& type;

    __pointer_type_info(const char* name, const type_info& target) : type_info(name), type(target) {}
};

// A const or volatile type.
class __attr_type_info : public type_info {
public:
    enum Qualifiers { NONE = 0, CONST = 1, VOLATILE = 2, CONST_VOLATILE = 3 };

    const type_info& type;
    Qualifiers attr;

    __attr_type_info(const char* name, Qualifiers qualifiers, const type_info& target)
        : type_info(name), type(target), attr(qualifiers) {}
};

class __builtin_type_info : public type_info {
public:
    __builtin_type_info(const char* name) : type_info(name) {}
};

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

class __array_type_info : public type_info {
public:
    __array_type_info(const char* name) : type_info(name) {}
};

// An order of types, by name.
bool type_info::before(const type_info& other) const
{
    return CompareStrings(name_, other.name_) < 0;
}

// Whether a pointer to a type with the qualifiers `from`, converted to one with `to`, loses one, and
// whether it gains one.
#define QUALIFIERS_DROPPED(from, to) \
    (((from) & __attr_type_info::CONST) > ((to) & __attr_type_info::CONST) \
     || ((from) & __attr_type_info::VOLATILE) > ((to) & __attr_type_info::VOLATILE))
#define QUALIFIERS_ADDED(from, to) \
    (((from) & __attr_type_info::CONST) < ((to) & __attr_type_info::CONST) \
     || ((from) & __attr_type_info::VOLATILE) < ((to) & __attr_type_info::VOLATILE))

// What a handler for the type `want` gets of an object of the type `have` thrown, or NULL when the
// handler does not take it. A handler takes the type itself, a public base, and for a pointer what the
// language converts it to: more qualifiers, void*, and a public base.
extern "C" void* MatchThrownType(const type_info* want, const type_info* have, void* object)
{
    if (*want == *have) {
        return object;
    }
    void* found = NULL;
    const __user_type_info* user = dynamic_cast<const __user_type_info*>(have);
    if (user) {
        found = user->findBase(*want, 1, object, NULL, NULL);
    } else {
        const __pointer_type_info* from = dynamic_cast<const __pointer_type_info*>(have);
        if (from) {
            const __pointer_type_info* to = dynamic_cast<const __pointer_type_info*>(want);
            if (to) {
                const type_info* subFrom = &from->type;
                const type_info* subTo = &to->type;
                int cvFrom;
                int cvTo;
                const __attr_type_info* qualified = dynamic_cast<const __attr_type_info*>(subFrom);
                if (qualified) {
                    cvFrom = qualified->attr;
                    subFrom = &qualified->type;
                } else {
                    cvFrom = __attr_type_info::NONE;
                }
                qualified = dynamic_cast<const __attr_type_info*>(subTo);
                if (qualified) {
                    cvTo = qualified->attr;
                    subTo = &qualified->type;
                } else {
                    cvTo = __attr_type_info::NONE;
                }
                if (!QUALIFIERS_DROPPED(cvFrom, cvTo)) {
                    if (*subTo == *subFrom) {
                        found = object;
                    } else if (*subTo == GetTypeInfoOfVoid() && !dynamic_cast<const __func_type_info*>(subFrom)) {
                        found = object;
                    } else if ((user = dynamic_cast<const __user_type_info*>(subFrom))) {
                        found = user->findBase(*subTo, 1, object, NULL, NULL);
                    } else {
                        const __pointer_type_info* pointerFrom = dynamic_cast<const __pointer_type_info*>(subFrom);
                        if (pointerFrom) {
                            const __pointer_type_info* pointerTo = dynamic_cast<const __pointer_type_info*>(subTo);
                            if (pointerTo) {
                                // Pointers to pointers: a level may add qualifiers only when every
                                // level above it is const.
                                int allConst = cvTo & __attr_type_info::CONST;
                                subTo = &pointerTo->type;
                                subFrom = &pointerFrom->type;
                                for (;;) {
                                    qualified = dynamic_cast<const __attr_type_info*>(subFrom);
                                    if (qualified) {
                                        cvFrom = qualified->attr;
                                        subFrom = &qualified->type;
                                    } else {
                                        cvFrom = __attr_type_info::NONE;
                                    }
                                    qualified = dynamic_cast<const __attr_type_info*>(subTo);
                                    if (qualified) {
                                        cvTo = qualified->attr;
                                        subTo = &qualified->type;
                                    } else {
                                        cvTo = __attr_type_info::NONE;
                                    }
                                    if (QUALIFIERS_DROPPED(cvFrom, cvTo)) {
                                        goto done;
                                    }
                                    if (!allConst && QUALIFIERS_ADDED(cvFrom, cvTo)) {
                                        goto done;
                                    }
                                    if (*subTo == *subFrom) {
                                        found = object;
                                        break;
                                    }
                                    pointerTo = dynamic_cast<const __pointer_type_info*>(subTo);
                                    pointerFrom = dynamic_cast<const __pointer_type_info*>(subFrom);
                                    if (!pointerTo || !pointerFrom) {
                                        goto done;
                                    }
                                    if (!(cvTo & __attr_type_info::CONST)) {
                                        allConst = 0;
                                    }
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
    return pointer != NULL;
}

// The makers of the information of each kind of type, on first use, in storage of its own.
extern "C" void FillPointerTypeInfo(void* at, const char* name, const type_info* target)
{
    new (at) __pointer_type_info(name, *target);
}

extern "C" void FillQualifiedTypeInfo(void* at, const char* name, int qualifiers, const type_info* target)
{
    new (at) __attr_type_info(name, (__attr_type_info::Qualifiers)qualifiers, *target);
}

extern "C" void FillFunctionTypeInfo(void* at, const char* name)
{
    new (at) __func_type_info(name);
}

extern "C" void FillMemberFunctionPointerTypeInfo(void* at, const char* name)
{
    new (at) __ptmf_type_info(name);
}

extern "C" void FillMemberDataPointerTypeInfo(void* at, const char* name)
{
    new (at) __ptmd_type_info(name);
}

extern "C" void FillArrayTypeInfo(void* at, const char* name)
{
    new (at) __array_type_info(name);
}

// A dynamic_cast to a class: the `to` in the object at `address`, whose class `from` gives, or NULL.
// `sub` and `subObject` are what the cast is from.
extern "C" void* __dynamic_cast(const type_info& (*from)(void), const type_info& (*to)(void), int publicOnly,
                                void* address, const type_info& (*sub)(void), void* subObject)
{
    return static_cast<const __user_type_info&>(from()).findBase(to(), publicOnly, address, &sub(), subObject);
}

// The storage of the information of the builtin types, a __builtin_type_info each.
void* g_voidTypeInfo[] = { NULL, NULL };
void* g_longLongTypeInfo[] = { NULL, NULL };
void* g_longTypeInfo[] = { NULL, NULL };
void* g_intTypeInfo[] = { NULL, NULL };
void* g_shortTypeInfo[] = { NULL, NULL };
void* g_boolTypeInfo[] = { NULL, NULL };
void* g_charTypeInfo[] = { NULL, NULL };
void* g_wcharTypeInfo[] = { NULL, NULL };
void* g_longDoubleTypeInfo[] = { NULL, NULL };
void* g_doubleTypeInfo[] = { NULL, NULL };
void* g_floatTypeInfo[] = { NULL, NULL };
void* g_unsignedIntTypeInfo[] = { NULL, NULL };
void* g_unsignedLongTypeInfo[] = { NULL, NULL };
void* g_unsignedLongLongTypeInfo[] = { NULL, NULL };
void* g_unsignedShortTypeInfo[] = { NULL, NULL };
void* g_unsignedCharTypeInfo[] = { NULL, NULL };
void* g_signedCharTypeInfo[] = { NULL, NULL };

// The information of each builtin type, made on first use.
extern "C" const type_info& GetTypeInfoOfVoid(void)
{
    if (!g_voidTypeInfo[0]) {
        new (g_voidTypeInfo) __builtin_type_info("v");
    }
    return *(const type_info*)g_voidTypeInfo;
}

extern "C" const type_info& GetTypeInfoOfLongLong(void)
{
    if (!g_longLongTypeInfo[0]) {
        new (g_longLongTypeInfo) __builtin_type_info("x");
    }
    return *(const type_info*)g_longLongTypeInfo;
}

extern "C" const type_info& GetTypeInfoOfLong(void)
{
    if (!g_longTypeInfo[0]) {
        new (g_longTypeInfo) __builtin_type_info("l");
    }
    return *(const type_info*)g_longTypeInfo;
}

extern "C" const type_info& GetTypeInfoOfInt(void)
{
    if (!g_intTypeInfo[0]) {
        new (g_intTypeInfo) __builtin_type_info("i");
    }
    return *(const type_info*)g_intTypeInfo;
}

extern "C" const type_info& GetTypeInfoOfShort(void)
{
    if (!g_shortTypeInfo[0]) {
        new (g_shortTypeInfo) __builtin_type_info("s");
    }
    return *(const type_info*)g_shortTypeInfo;
}

extern "C" const type_info& GetTypeInfoOfBool(void)
{
    if (!g_boolTypeInfo[0]) {
        new (g_boolTypeInfo) __builtin_type_info("b");
    }
    return *(const type_info*)g_boolTypeInfo;
}

extern "C" const type_info& GetTypeInfoOfChar(void)
{
    if (!g_charTypeInfo[0]) {
        new (g_charTypeInfo) __builtin_type_info("c");
    }
    return *(const type_info*)g_charTypeInfo;
}

extern "C" const type_info& GetTypeInfoOfWideChar(void)
{
    if (!g_wcharTypeInfo[0]) {
        new (g_wcharTypeInfo) __builtin_type_info("w");
    }
    return *(const type_info*)g_wcharTypeInfo;
}

extern "C" const type_info& GetTypeInfoOfLongDouble(void)
{
    if (!g_longDoubleTypeInfo[0]) {
        new (g_longDoubleTypeInfo) __builtin_type_info("r");
    }
    return *(const type_info*)g_longDoubleTypeInfo;
}

extern "C" const type_info& GetTypeInfoOfDouble(void)
{
    if (!g_doubleTypeInfo[0]) {
        new (g_doubleTypeInfo) __builtin_type_info("d");
    }
    return *(const type_info*)g_doubleTypeInfo;
}

extern "C" const type_info& GetTypeInfoOfFloat(void)
{
    if (!g_floatTypeInfo[0]) {
        new (g_floatTypeInfo) __builtin_type_info("f");
    }
    return *(const type_info*)g_floatTypeInfo;
}

extern "C" const type_info& GetTypeInfoOfUnsignedInt(void)
{
    if (!g_unsignedIntTypeInfo[0]) {
        new (g_unsignedIntTypeInfo) __builtin_type_info("Ui");
    }
    return *(const type_info*)g_unsignedIntTypeInfo;
}

extern "C" const type_info& GetTypeInfoOfUnsignedLong(void)
{
    if (!g_unsignedLongTypeInfo[0]) {
        new (g_unsignedLongTypeInfo) __builtin_type_info("Ul");
    }
    return *(const type_info*)g_unsignedLongTypeInfo;
}

extern "C" const type_info& GetTypeInfoOfUnsignedLongLong(void)
{
    if (!g_unsignedLongLongTypeInfo[0]) {
        new (g_unsignedLongLongTypeInfo) __builtin_type_info("Ux");
    }
    return *(const type_info*)g_unsignedLongLongTypeInfo;
}

extern "C" const type_info& GetTypeInfoOfUnsignedShort(void)
{
    if (!g_unsignedShortTypeInfo[0]) {
        new (g_unsignedShortTypeInfo) __builtin_type_info("Us");
    }
    return *(const type_info*)g_unsignedShortTypeInfo;
}

extern "C" const type_info& GetTypeInfoOfUnsignedChar(void)
{
    if (!g_unsignedCharTypeInfo[0]) {
        new (g_unsignedCharTypeInfo) __builtin_type_info("Uc");
    }
    return *(const type_info*)g_unsignedCharTypeInfo;
}

extern "C" const type_info& GetTypeInfoOfSignedChar(void)
{
    if (!g_signedCharTypeInfo[0]) {
        new (g_signedCharTypeInfo) __builtin_type_info("Sc");
    }
    return *(const type_info*)g_signedCharTypeInfo;
}
