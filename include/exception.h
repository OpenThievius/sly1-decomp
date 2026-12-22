// SPDX-License-Identifier: CC0-1.0
// The base class of the exceptions the C++ runtime and its library throw, and the exception that takes
// the place of one a function may not throw. src/sdk/exception.cpp holds the vtables and the inline
// members' out-of-line copies.
#ifndef EXCEPTION_H
#define EXCEPTION_H
#pragma interface

class exception {
public:
    exception() {}
    virtual ~exception() {}
    virtual const char* what() const;
};

class bad_exception : public exception {
public:
    bad_exception() {}
    virtual ~bad_exception() {}
};

#endif
