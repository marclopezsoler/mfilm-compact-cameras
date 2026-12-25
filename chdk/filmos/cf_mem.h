/* In front of every file of the module: all it takes is on one list, and given back when it closes, since
 * CHDK does not do that for a module and needs the memory for its DNG files. */
#ifndef CF_MEM_H
#define CF_MEM_H
void *cf_malloc(unsigned long size);
void cf_free(void *p);
void cf_free_all(void);
#ifndef CF_MEM_OWN
#include <stdlib.h>
#define malloc cf_malloc
#define free cf_free
#endif
#endif
