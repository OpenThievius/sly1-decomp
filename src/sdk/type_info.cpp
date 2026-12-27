// SPDX-License-Identifier: CC0-1.0
// The C++ runtime's type information of classes: their comparison, the search for a base in an object,
// and the making of each class's information, on first use.
#include "common.h"
#include "placement.h"
#include "new.h"
#pragma implementation "typeinfo.h"
#include "typeinfo.h"
#include "functions/string_compare.h"

type_info::~type_info()
{
}

// By name, as each object file has type information of its own for the same type.
bool type_info::operator==(const type_info& other) const
{
    return &other == this || CompareStrings(name_, other.name_) == 0;
}

// Makes the information, at `at`, of a class with several bases, or a virtual or a non-public one.
extern "C" void __rtti_class(void* at, const char* name, const __class_type_info::Base* bases, size_t count)
{
    new (at) __class_type_info(name, bases, count);
}

// Makes the information of a class with one public, non-virtual base.
extern "C" void __rtti_si(void* at, const char* name, const type_info* base)
{
    new (at) __si_type_info(name, static_cast<const __user_type_info&>(*base));
}

// Makes the information of a class without bases.
extern "C" void __rtti_user(void* at, const char* name)
{
    new (at) __user_type_info(name);
}

void* __user_type_info::findBase(const type_info& target, int, void* object, const type_info*, void*) const
{
    return *this == target ? object : NULL;
}

void* __si_type_info::findBase(const type_info& target, int publicOnly, void* object, const type_info* sub,
                               void* subObject) const
{
    if (*this == target) {
        return object;
    }
    return base_.findBase(target, publicOnly, object, sub, subObject);
}

void* __class_type_info::findBase(const type_info& target, int publicOnly, void* object, const type_info* sub,
                                  void* subObject) const
{
    if (*this == target) {
        return object;
    }
    void* found = NULL;
    for (size_t i = 0; i < count_; i++) {
        if (publicOnly && bases_[i].access != PUBLIC) {
            continue;
        }
        void* inBase = (char*)object + bases_[i].offset;
        if (bases_[i].isVirtual) {
            inBase = *(void**)inBase;
        }
        inBase = bases_[i].type->findBase(target, publicOnly, inBase, sub, subObject);
        if (inBase) {
            if (!found) {
                found = inBase;
            } else if (found != inBase) {
                // Found twice: only the one that holds subObject counts, if just one does.
                if (sub) {
                    const __user_type_info& targetInfo = static_cast<const __user_type_info&>(target);
                    void* subInFound = targetInfo.findBase(*sub, 1, found);
                    void* subInBase = targetInfo.findBase(*sub, 1, inBase);
                    if (subInFound == subInBase) {
                        // Both, or neither.
                    } else if (subInFound == subObject) {
                        continue;
                    } else if (subInBase == subObject) {
                        found = inBase;
                        continue;
                    }
                }
                return NULL;
            }
        }
    }
    return found;
}
