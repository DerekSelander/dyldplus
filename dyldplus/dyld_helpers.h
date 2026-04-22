//
//  dyld_helpers.hpp
//  mach_o
//
//  Created by Derek Selander on 3/18/26.
//

#ifndef dyld_helpers_hpp
#define dyld_helpers_hpp

#include <stdio.h>
#include <mach-o/loader.h>
#include <mach/mach.h>

__BEGIN_DECLS
kern_return_t dyld_remote_load_macho_file(task_t task, const char* path, uintptr_t* remote_addr, size_t* remote_size);

kern_return_t dyld_remote_load_macho_from_local_mem(task_t task, struct mach_header_64* mh);

struct remote_bind_fixups {
    uint64_t    bindLocation;
    int64_t     addend;
    int         libOrdinal;
    uint64_t    symbolName;
    bool                    authenticated;
    bool                    weakImport;
    struct {
        uint8_t         key,
                        usesAddrDiversity;
        uint16_t        diversity;
    }  auth;
    bool                    isBind;
    bool                    isLazyBind;
    union {
        struct {
            uint32_t    bindOrdinal;   // index into BindTarget array
            int32_t     embeddedAddend;
        } bind;
        struct {
            uint64_t    targetVmOffset; // includes high8
        } rebase;
    };
};

typedef void(^FixupBindCallback)(struct remote_bind_fixups* f, int i, size_t total);
void dyld_iterate_mh_binds(struct mach_header_64 * mh, FixupBindCallback callback);
    
__END_DECLS

#endif /* dyld_helpers_hpp */
