#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Clang as a function. A PS5 app can start no other program, so the compiler runs on the app's own threads. */

/* Once, before any other thread uses the compiler. args: the options of `clang -cc1`, without the input and the output.
   LLVM's own options (those after -mllvm) belong to the whole program, so they are read here. fatal is told why LLVM gives up;
   the program ends when it returns. */
void compiler_begin(const char *const *args, int count, void (*fatal)(const char *why));

/* A file the compiler may read; data[size] has to be 0 and stay there. Before any thread compiles. */
void compiler_hold(const char *name, const char *data, size_t size);
/* Compiles source, the name of a held file, into an object that the caller frees with compiler_free. Several threads may do this at once;
   each needs a stack of 16 MB. 1, or 0 with the compiler's messages in why. */
int compiler_run(const char *const *args, int count, const char *source, char **object, size_t *size, char *why, size_t why_size);
void compiler_free(char *object);

#ifdef __cplusplus
}
#endif
