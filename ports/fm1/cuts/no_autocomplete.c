// Cut: Tab completion in the REPL (py/repl.c's mp_repl_autocomplete, ~0.7 KB).
// readline.c is compiled with -Dmp_repl_autocomplete=fm1_no_autocomplete, so
// the real one is never referenced and the linker drops it.
#include <stddef.h>
size_t fm1_no_autocomplete(const char *str, size_t len, const void *print, const char **compl_str) {
    (void)str; (void)len; (void)print; (void)compl_str;
    return 0;
}
