//
//  main.c
//  dyldplus
//

#include <stdio.h>
#include <fcntl.h>
#include <string.h>
#include <stdlib.h>
#include <dlfcn.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <unistd.h>
#include <mach-o/nlist.h>
#include "dlopen_utils.h"
#include "misc_helpers.h"

int main(int argc, const char * argv[]) {
    
    // insert code here...
    void *mem = mmap_test_file("/tmp/libtestlib.dylib");
    
    void* out_rx_mem = 0;
    void* handle = dlopen_mmap(mem, &out_rx_mem);
    void (*func)(void) = (void*)dlsym(handle, "omgitsworking");
    if (func) {
        func();
    } else {
        printf("FAIL!\n");
    }
    
    printf("handle is %p, mem is %p\n", handle, out_rx_mem);
    printf("dlerror is: \"%s\"\n", dlerror() ? dlerror() : "none!");
    dlclose(handle);
    
    printf("main executable shutting down now\n");

    return 0;
}
