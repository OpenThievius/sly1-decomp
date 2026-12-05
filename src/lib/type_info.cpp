// SPDX-License-Identifier: CC0-1.0
// The C++ runtime's type information, the whole object, 0x200080-0x200750: type_info's destructor
// and comparison, the three routines the compiler calls to fill in a class's type information,
// and the three casts that find a base inside an object; the compiler writes out here
// (`#pragma implementation`) the inline members of include/typeinfo.h, the classes' vtables and
// their type information. C++, built by the Linux cc1plus of 2.9-ee-991111 (config/cflags.tsv,
// docs/TOOLCHAIN.md); the functions keep retail's names (config/us/generated.tsv). Written for
// this project from retail's code.
#include "common.h"
#include "placement.h"
#include "new.h"
#pragma implementation "typeinfo.h"
#include "typeinfo.h"

extern "C" int CompareStrings(const char* a, const char* b);

// The destructor of the C++ runtime's type information record; it has no work of its own.
type_info::~type_info()
{
}

// Two type informations are equal when they are the same object or their names compare equal as
// strings.
bool type_info::operator==(const type_info& other) const
{
    return &other == this || CompareStrings(name_, other.name_) == 0;
}

// Builds, at `at`, the type information of a class with several bases (or a non-public one);
// the compiler's type-information function of each such class calls it on first use.
extern "C" void __rtti_class(void* at, const char* name, const __class_type_info::Base* bases, size_t count)
{
    new (at) __class_type_info(name, bases, count);
}

// Builds, at `at`, the type information of a class with one public, non-virtual base.
extern "C" void __rtti_si(void* at, const char* name, const type_info* base)
{
    new (at) __si_type_info(name, static_cast<const __user_type_info&>(*base));
}

// Builds, at `at`, the type information of a class with no bases.
extern "C" void __rtti_user(void* at, const char* name)
{
    new (at) __user_type_info(name);
}

// The pointer to the target type inside an object of this class: the object itself when this is the
// target, else 0 (a class with no bases).
void* __user_type_info::findBase(const type_info& target, int, void* object, const type_info*, void*) const
{
    return *this == target ? object : 0;
}

// The pointer to the target type inside an object of this single-inheritance class: the object when
// this is the target, else the answer of its one base class.
void* __si_type_info::findBase(const type_info& target, int publicOnly, void* object, const type_info* sub,
                            void* subObject) const
{
    if (*this == target)
        return object;
    return base_.findBase(target, publicOnly, object, sub, subObject);
}

// The pointer to the target type inside an object of this class with several bases: the object when
// this is the target, else the answer of each base (skipping non-public bases when publicOnly and
// following a virtual base through its pointer); 0 when two bases find it at different places that
// the sub-object test cannot settle.
void* __class_type_info::findBase(const type_info& target, int publicOnly, void* object, const type_info* sub,
                               void* subObject) const
{
    void* found;
    size_t i;

    if (*this == target)
        return object;
    found = 0;
    // Ask each base in turn, at its place in the object.
    for (i = 0; i < count_; i++) {
        void* inBase;
        if (publicOnly && bases_[i].access != PUBLIC)
            continue;
        inBase = (char*)object + bases_[i].offset;
        if (bases_[i].isVirtual)
            inBase = *(void**)inBase;
        inBase = bases_[i].type->findBase(target, publicOnly, inBase, sub, subObject);
        if (inBase != 0) {
            if (found == 0) {
                found = inBase;
            } else if (found != inBase) {
                // Found at two places: the cast is ambiguous unless the sub-object test shows
                // which of the two holds subObject.
                if (sub != 0) {
                    const __user_type_info& targetInfo = static_cast<const __user_type_info&>(target);
                    void* subInFound = targetInfo.findBase(*sub, 1, found);
                    void* subInBase = targetInfo.findBase(*sub, 1, inBase);
                    if (subInFound == subInBase) {
                        // Both places hold the same sub-object: still ambiguous.
                    } else if (subInFound == subObject) {
                        continue;
                    } else if (subInBase == subObject) {
                        found = inBase;
                        continue;
                    }
                }
                return 0;
            }
        }
    }
    return found;
}
