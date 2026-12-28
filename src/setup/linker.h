#pragma once
/* LLD for ELF as a function. */
#ifdef __cplusplus
extern "C" {
#endif
/* Links with ld.lld's own arguments (without the program's name). say gets every message as LLD makes it. 1 if the file was made.
   One link at a time. A broken input can make LLD end the whole process; its reason was said before. */
int linker_run(const char *const *args, int count, void (*say)(const char *text));
#ifdef __cplusplus
}
#endif
