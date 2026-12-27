// SPDX-License-Identifier: CC0-1.0
// The C++ runtime's type information, for dynamic_cast, typeid and the match of thrown types.
// src/sdk/type_info.cpp holds the vtables and the inline members' out-of-line copies. The kinds of types
// that are not classes are in type_info_kinds.cpp.
#ifndef TYPEINFO_H
#define TYPEINFO_H
#pragma interface

#include "common.h"
#include "exception.h"
#include "placement.h"

class type_info {
    const char* name_;

protected:
    type_info(const char* name) : name_(name) {}

public:
    virtual ~type_info();
    const char* name() const { return name_; }
    bool before(const type_info& other) const;
    bool operator==(const type_info& other) const;
    bool operator!=(const type_info& other) const { return !operator==(other); }
};

// What a failed cast to a reference throws.
class bad_cast : public exception {
public:
    bad_cast() {}
    virtual ~bad_cast() {}
};

// What typeid of a null pointer throws.
class bad_typeid : public exception {
public:
    bad_typeid() {}
    virtual ~bad_typeid() {}
};

// A class's type information, which can find a base inside an object of the class.
class __user_type_info : public type_info {
public:
    __user_type_info(const char* name) : type_info(name) {}
    // The base of type `target` in the object at `object`, or null when there is none or more than one.
    // With `sub`, of two bases the one that holds the `sub` at subObject counts.
    virtual void* findBase(const type_info& target, int publicOnly, void* object,
                           const type_info* sub = NULL, void* subObject = NULL) const;
};

// A class with one public, non-virtual base at offset 0.
class __si_type_info : public __user_type_info {
    const __user_type_info& base_;

public:
    __si_type_info(const char* name, const __user_type_info& base)
        : __user_type_info(name), base_(base) {}
    virtual void* findBase(const type_info& target, int publicOnly, void* object,
                           const type_info* sub = NULL, void* subObject = NULL) const;
};

// Any other class: its list of bases.
class __class_type_info : public __user_type_info {
public:
    enum Access { PUBLIC = 1, PROTECTED = 2, PRIVATE = 3 };
    struct Base {
        const __user_type_info* type;
        unsigned int offset : 29;
        bool isVirtual : 1;
        Access access : 2;
    };

private:
    const Base* bases_;
    size_t count_;

public:
    __class_type_info(const char* name, const Base* bases, size_t count)
        : __user_type_info(name), bases_(bases), count_(count) {}
    virtual void* findBase(const type_info& target, int publicOnly, void* object,
                           const type_info* sub = NULL, void* subObject = NULL) const;
};

#endif
