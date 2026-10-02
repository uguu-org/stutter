// Common definitions.

#ifndef COMMON_H_
#define COMMON_H_

// UNREACHABLE: Mark branches of code as unreachable.
#ifndef NDEBUG
   // Use assertion failure in debug builds, on the off chance where we
   // reached somewhere we thought was unreachable but actually wasn't.
   #include<assert.h>
   #define UNREACHABLE()   assert(false)
#else
   // Try the standardized unreachable function.
   #if defined(__cplusplus) && __cplusplus >= 202202L
      #include<utility>
      #if __cpp_lib_unreachable
         #define UNREACHABLE()   std::unreachable()
      #endif
   #endif

   // Try GCC/Clang builtin.
   #ifndef UNREACHABLE
      #if defined(__has_builtin) && __has_builtin(__builtin_unreachable)
         #define UNREACHABLE()   __builtin_unreachable()
      #endif
   #endif

   // Fallback on abort.
   #ifndef UNREACHABLE
      #include<cstdlib>
      #define UNREACHABLE()   std::abort()
   #endif
#endif

// FALLTHROUGH: Annotate switch cases that intentionally fall through.
#if defined(__cplusplus) && __cplusplus >= 201703L
   #define FALLTHROUGH()   [[fallthrough]]
#else
   #define FALLTHROUGH()
#endif

#endif  // COMMON_H_
