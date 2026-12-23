#ifndef MFML_STDLIB_H
#define MFML_STDLIB_H
#include <stddef.h>

#define malloc mfml_malloc
#define free   mfml_free
#define rename mfml_rename
#define remove mfml_remove
void *mfml_malloc(size_t n);
void mfml_free(void *p);
/* Never reached: prints are written once, straight to their file (jpg_ram). Both report failure. */
int mfml_rename(const char *from, const char *to);
int mfml_remove(const char *path);

#endif
