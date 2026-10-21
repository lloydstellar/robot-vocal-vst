/*
 * Flite can map voice data from files; Robot Vocal compiles its one voice in,
 * so on Windows these stand in for the POSIX versions and map nothing.
 */
#include "cst_file.h"

cst_filemap *cst_mmap_file(const char *path)
{
    (void) path;
    return NULL;
}

int cst_munmap_file(cst_filemap *map)
{
    (void) map;
    return -1;
}

cst_filemap *cst_read_whole_file(const char *path)
{
    (void) path;
    return NULL;
}

int cst_free_whole_file(cst_filemap *map)
{
    (void) map;
    return -1;
}

cst_filemap *cst_read_part_file(const char *path)
{
    (void) path;
    return NULL;
}

int cst_free_part_file(cst_filemap *map)
{
    (void) map;
    return -1;
}
