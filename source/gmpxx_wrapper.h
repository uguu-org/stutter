// This is a wrapper around gmpxx.h.
//
// - If we are not compiling with MingW, including this header file is
//   identical to "#include<gmpxx.h>".
//
// - With MingW, including this file causes all the __declspec annotations
//   inside gmpxx.h to be ignored, which allows us to statically link
//   binaries.
//
// Details:
//
// Half of the reason for preferring MingW over Cygwin is to avoid DLL
// dependencies, since we can statically link most MingW binaries without
// needing to package something like cygwin1.dll.  Indeed, we must statically
// link all C++ binaries on MingW, otherwise we would get a DLL dependency on
// libstd++-6.dll.
//
// Unfortunately, attempting to link against libgmp.a and libgmpxx.a doesn't
// work, and we would get link time errors that look like this:
//
//   undefined reference to `__imp___gmp_get_memory_functions'
//
// This is because gmp.h and gmpxx.h declares their functions with
// __declspec(__dllimport__).  The intent was probably to link with
// libgmp.dll.a and libgmpxx.dll.a, but that adds a DLL dependency on
// libgmp-10.dll, which is what we were trying to avoid with static linking.
//
// It's hard to say whether the mismatched __declspec in gmp.h is a bug or
// not.  gmp.h had to choose between the two incompatible choices of static or
// dynamic linking, and the signal that the user wants a statically linked
// binary might not be available at compile time (e.g. if user compile and
// link in separate steps, and only passed "-static" flag at link time).
//
// Anyways, since we know we want static linking, we can hack around the
// mismatched function declaration by making __declspec no-op, which is what
// is done inside this header.

#ifndef GMPXX_WRAPPER_H_
#define GMPXX_WRAPPER_H_

#if defined(__MINGW32__) || defined(__MINGW64__)
   #pragma push_macro("__declspec")
   #undef __declspec
   #define __declspec(ignored)
   #include<gmpxx.h>
   #pragma pop_macro("__declspec")
#else
   #include<gmpxx.h>
#endif

#endif  // GMPXX_WRAPPER_H_
