/* Stub of SDK components/libraries/fs/fs.h (verified declarations only). */
#ifndef STUB_FS_H
#define STUB_FS_H
#include "types.h"
/* Free flash-FS space in bytes (SDK fs.h:214, verified). The app
 * queries it before every SNV save so a write that would trigger
 * inline GC (osal_snv.c: free_size < len+32) is deferred instead. */
int hal_fs_get_free_size(uint32_t *free_size);
int hal_fs_garbage_collect(void);
#endif
