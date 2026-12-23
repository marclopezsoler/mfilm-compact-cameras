#ifndef MFML_STDIO_H
#define MFML_STDIO_H
/* The few stdio calls M-Film's core makes, on Magic Lantern's file functions (mfilm.c). Reading only:
 * the one file the core writes, the print, goes through mf_write_file(). */
#include <stddef.h>

typedef struct mfml_file FILE;
#define SEEK_SET 0

#define fopen  mfml_fopen
#define fclose mfml_fclose
#define fread  mfml_fread
#define fwrite mfml_fwrite
#define fseek  mfml_fseek
#define fgets  mfml_fgets
FILE *mfml_fopen(const char *path, const char *mode);
int mfml_fclose(FILE *f);
size_t mfml_fread(void *p, size_t size, size_t n, FILE *f);
size_t mfml_fwrite(const void *p, size_t size, size_t n, FILE *f);
int mfml_fseek(FILE *f, long off, int whence);

#endif
