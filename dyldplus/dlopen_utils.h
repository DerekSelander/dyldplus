//
//  dyldplus.h
//
//

#ifndef dyldplus_h
#define dyldplus_h

#include <dlfcn.h>
/**
 
 This will dlopen memory that started from memory instead of being in the dyld shared cache
 or on disk
 
 This means you need a have get-task-allow ent or a debuggable process to patch memory
 
 Given the security restrictions on newer iOS versions (ios 26), changing RW memory to RX is not possible
 So new memory has to be created for the image. If the version of iOS allows mapped mem RW to RX,
 `*out_memory == mmap_mem` upon success
 */
void* dlopen_mmap(void *mmap_mem, void** out_memory);

/**
 
 This will register memory into the dyld subsystem which will return a handle that can be used for
 dlsym and dlclose commands
 
 */
void* dlopen_register_memory(void *mmap_mem);

/**
 ATM of writitng (dyld 1285.XX.YY) dlopen allows macOS only platforms to dlopen main
 executables. This creates a breakpoint during creation and patches a param to enable dlopen's
 to occur for any platform

 This means you need a have get-task-allow ent or a debuggable process to patch memory
 */
void* dlopen_exe(const char* path, int mode);

// self testing
#if defined(DEBUG) && DEBUG
void* mmap_test_file(const char * filename);
#endif

void dlopen_dump_handle(void* handle);

#endif /* dyldplus_h */
