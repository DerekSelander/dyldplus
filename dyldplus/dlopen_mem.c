//
//  dlopen_mem.c
//
//


#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <mach-o/loader.h>
#include <dispatch/dispatch.h>
#include <sys/sysctl.h>
#include <sys/stat.h>
#include <mach-o/dyld.h>
#include <mach-o/fat.h> // FAT_MAGIC
#include <fcntl.h> // open
#include <sys/mman.h> // mmap
#include <mach-o/nlist.h> // nlist
#include <mach-o/getsect.h>
#include <mach-o/dyld_images.h> // all load address
#include <mach/mach.h> // task_info
#include <pthread/pthread.h>
#include <stdio.h>

#include "dlopen_utils.h"
#include "misc_helpers.h"

#pragma mark - dyld internals


// diag is just a big buffer for an error message with some stuff after
#define DIAG_ERROR(X) ((X).space[0])
#define GET_DIAG_MSG(X) ((X).space[0] ? (const char*)((X).space[0]) : NULL)

// a lot of c++ classes we'll just bzero the contents. Use a "safe" amount of space for dyld's c++ objects
struct safely_padded_space {
    uintptr_t space[300];
};

// dyld4::FileID.none(), used for stat'ing any files, since we are mmap'ing it's not relevant
typedef struct safely_padded_space Dyld4FileID;
// TODO: document me
typedef struct safely_padded_space Dyld4CacheDataConstLazyScopedWriter;
// error context that's passed into pretty much everything in dyld
typedef struct safely_padded_space DyldDiagnostics;

// JustinTimeLoader.cpp derives from Loader.cpp, Loader is the class we care about JitLoader is for dlopen's
// which are not done for the shared cache
typedef uintptr_t Dyld4JustInTimeLoader;

// dunno, nil is passed for JustInTimeLoader::make
typedef uintptr_t MachoLayout;
typedef uintptr_t RunTimeAPIs;
typedef uintptr_t PseudoDylibSymbolToMaterialize;
//typedef uintptr_t DyldCacheDataConstLazyScopedWriter;

struct LoadChain
{
    struct LoadChain*   previous;
    struct Dyld4JustInTimeLoader**      image;
};

// need to pre declare for typedef
struct LoadOptions;
typedef  Dyld4JustInTimeLoader* (^Finder)(DyldDiagnostics* diag, void* platform, const char* loadPath, struct LoadOptions* options);
typedef void          (^Missing)(const char* pathNotFound);

struct LoadOptions
{
    
    bool        launching;
    bool        staticLinkage;    // did this path come from an LC_LOAD_DYLIB (as opposed to top level dlopen)
    bool        canBeMissing;
    bool        rtldLocal;
    bool        rtldNoDelete;
    bool        rtldNoLoad;
    bool        insertedDylib;
    bool        canBeDylib;
    bool        canBeBundle;
    bool        canBeExecutable;
    bool        forceUnloadable;
    bool        requestorNeedsFallbacks;
    struct LoadChain*  rpathStack;
    Finder      finder;
    Missing     pathNotFoundHandler;
};

typedef Dyld4JustInTimeLoader* (*MakeJitLoaderFuncPtr)(RunTimeAPIs* runtimestate, struct mach_header_64* mh /* actually dyld4::MachOFile here*/,
                                                       const char* path, Dyld4FileID* fileID, uint64_t sliceOffset, bool willNeverUnload,
                                                       bool leaveMapped, bool overridesCache, uint16_t dylibIndex, MachoLayout* layout, bool isPremapped);


// not totally matching the for the return value, it's just a Loader but whatever
typedef Dyld4JustInTimeLoader* (*GetPrebuiltLoaderFuncPtr)(DyldDiagnostics* diag, RunTimeAPIs* apis,   char const* path,  struct LoadOptions *LoadOptions  );

typedef void (*NotifyDebuggerTypeFunc)(RunTimeAPIs* apis, Dyld4JustInTimeLoader *loader);

/// cheating for loader which is actually a span<dyld4::Loader const*>
struct FakeCPPSpanGenericLoader {
    Dyld4JustInTimeLoader** next;
    size_t size;
};

typedef Dyld4CacheDataConstLazyScopedWriter (*CreateDyld4CacheDataConstLazyScopedWriter)(RunTimeAPIs*);

typedef void (*NotifyLoadFunc)(RunTimeAPIs* apis, struct FakeCPPSpanGenericLoader *loader);
typedef void (*NotifyObjCFunc)(RunTimeAPIs* apis);
typedef void (*DLIncrementLoader)(RunTimeAPIs* apis, Dyld4JustInTimeLoader *loader);

typedef bool (*JustInTimeLoaderBeginInitializers)(Dyld4JustInTimeLoader*,  RunTimeAPIs*);
typedef bool (*JustInTimeLoaderRunInitializersBottomUp)(Dyld4JustInTimeLoader*,  RunTimeAPIs*);
typedef void (*JustInTimeLoaderApplyFixups)(Dyld4JustInTimeLoader*, DyldDiagnostics*, RunTimeAPIs*, Dyld4CacheDataConstLazyScopedWriter*, bool allowLazyBinds, PseudoDylibSymbolToMaterialize *materializingSymbols);
typedef void (*JustInTimeLoaderLoadDependents)(Dyld4JustInTimeLoader*, DyldDiagnostics*, RunTimeAPIs *, struct LoadOptions *options);

static RunTimeAPIs *gAPIs = NULL;
static MakeJitLoaderFuncPtr makeJITLoaderFunc = NULL;
static GetPrebuiltLoaderFuncPtr getLoaderFunc = NULL;
static NotifyDebuggerTypeFunc notifyDebuggerFunc = NULL;
static NotifyLoadFunc notifyLoadFunc = NULL;
static NotifyObjCFunc notifyObjcPatchingFunc = NULL;
static DLIncrementLoader incrementLoaderFunc = NULL;
static JustInTimeLoaderRunInitializersBottomUp runtInitializersBottomUpFunc = NULL;
static JustInTimeLoaderApplyFixups applyFixupsFunc = NULL;
static JustInTimeLoaderApplyFixups applyFixupsFuncBackup = NULL;

static JustInTimeLoaderLoadDependents loadDependentsFunc = NULL;

#pragma mark - globals

static struct mach_header_64* gDyldMH = 0;
static struct mach_header_64* gDyldDylib = 0;
static struct dyld_all_image_infos *gAllImageInfos = NULL;

#if !(defined(DEBUG) && DEBUG)
static
#endif
void* mmap_test_file(const char *filename) {
    int fd = open(filename, O_RDONLY);
    if (fd == -1) {
        log_error("open");
        return NULL;
    }
    
    struct stat st;
    if (fstat(fd, &st) == -1) {
        log_error("fstat");
        close(fd);
        return NULL;
    }
    
    size_t filesize = st.st_size;
    if (filesize == 0) {
        log_error("File is empty\n");
        close(fd);
        return NULL;
    }
    
    void *mapped = mmap(NULL, filesize, PROT_READ|PROT_WRITE, MAP_PRIVATE, fd, 0);
    if (mapped == MAP_FAILED) {
        perror("mmap");
        close(fd);
        return NULL;
    }
    return mapped;
}


static bool find_private_dyld_functions(void) {
    
    task_dyld_info_data_t info = {0};
    mach_msg_type_number_t info_sz = TASK_DYLD_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_DYLD_INFO, (task_info_t)&info, &info_sz)) {
        return false;
    }
    gAllImageInfos = (void*)info.all_image_info_addr;
    gDyldMH = (struct mach_header_64*)gAllImageInfos->dyldImageLoadAddress;
    
    struct dyld_image_info *infos = (void*)gAllImageInfos->infoArray;
    for (int i = 0; i < gAllImageInfos->infoArrayCount; i++) {
        if (strstr(infos[i].imageFilePath, "/libdyld.dylib")) {
            gDyldDylib = (void*)infos[i].imageLoadAddress;
        }
    }
    
    __block uintptr_t dyldRuntimeStateVTable = 0;
    
    mh_for_each_symbol(gDyldMH,  ^(const char *symbolName, uint64_t n_value, uint8_t n_type, uint8_t n_sect, uint16_t n_desc, bool *stop) {
        
        //        printf("%p, %s\n", n_value, symbolName);
        void* addr = (void*)(n_value);
        
        // dyld4::JustInTimeLoader::make(dyld4::RuntimeState&, dyld3::MachOFile const*, char const*, dyld4::FileID const&, unsigned long long, bool, bool, bool, unsigned short, mach_o::Layout const*)
        // creates the main structure of interest to handle and coordinate with the Runtime global instance
        if (strcmp(symbolName, "__ZN5dyld416JustInTimeLoader4makeERNS_12RuntimeStateEPKN5dyld39MachOFileEPKcRKNS_6FileIDEybbbtPKN6mach_o6LayoutE") == 0) {
            makeJITLoaderFunc = DO_SIGN(addr);
        }
        
        // dyld4::Loader::getLoader(Diagnostics&, dyld4::RuntimeState&, char const*, dyld4::Loader::LoadOptions const&)
        // I'll use this for the simulator's wonky search paths
        if (strcmp(symbolName, "__ZN5dyld46Loader9getLoaderER11DiagnosticsRNS_12RuntimeStateEPKcRKNS0_11LoadOptionsE") == 0) {
            getLoaderFunc = DO_SIGN(addr);
        }
        
        // dyld4::RuntimeState::notifyDebuggerLoad(dyld4::Loader const*)
        // tells lldb about the loaded library
        else if (strcmp(symbolName, "__ZN5dyld412RuntimeState18notifyDebuggerLoadEPKNS_6LoaderE") == 0) {
            notifyDebuggerFunc = DO_SIGN(addr);
        }
        
        // vtable for dyld4::APIs
        // There's a global instance of this class (see gAPIs in dyld source) that is passed around to libdyld.dylib and coordinates
        // loading and internal state for a Loader
        else if (strcmp(symbolName, "__ZTVN5dyld44APIsE") == 0) {
            dyldRuntimeStateVTable = (uintptr_t)addr;
        }
        
        // dyld4::Loader::runInitializersBottomUpPlusUpwardLinks(dyld4::RuntimeState&) const
        //
        else if (strcmp(symbolName, "__ZNK5dyld46Loader38runInitializersBottomUpPlusUpwardLinksERNS_12RuntimeStateE") == 0) {
            runtInitializersBottomUpFunc = DO_SIGN(addr);
        }
        
        // dyld4::JustInTimeLoader::applyFixups(Diagnostics&, dyld4::RuntimeState&, dyld4::DyldCacheDataConstLazyScopedWriter&, bool, lsl::Vector<std::__1::pair<dyld4::Loader const*, char const*>>*) const
        // This gathers the data created inside the Loader instance and patches the bindings needed for external symbols
        else if (strcmp(symbolName, "__ZNK5dyld416JustInTimeLoader11applyFixupsER11DiagnosticsRNS_12RuntimeStateERNS_34DyldCacheDataConstLazyScopedWriterEbPN3lsl6VectorINSt3__14pairIPKNS_6LoaderEPKcEEEE") == 0) {
            applyFixupsFunc = DO_SIGN(addr);
        }
        
        else if (strcmp(symbolName, "__ZNK5dyld416JustInTimeLoader11applyFixupsER11DiagnosticsRNS_12RuntimeStateERNS_34DyldCacheDataConstLazyScopedWriterEb") == 0) {
            applyFixupsFuncBackup = DO_SIGN(addr);
        }
        
        // dyld4::JustInTimeLoader::loadDependents(Diagnostics&, dyld4::RuntimeState&, dyld4::Loader::LoadOptions const&)
        // This loads dylib dependents and generates the info needed for the applyFixups function to work
        else if (strcmp(symbolName, "__ZN5dyld416JustInTimeLoader14loadDependentsER11DiagnosticsRNS_12RuntimeStateERKNS_6Loader11LoadOptionsE") == 0) {
            loadDependentsFunc = DO_SIGN(addr);
        }
        
        // void RuntimeState::notifyLoad(const std::span<const Loader*>& newLoaders)
        // This does a lot of the grunt work for setting up the objc code
        else if (strcmp(symbolName, "__ZN5dyld412RuntimeState10notifyLoadERKNSt3__14spanIPKNS_6LoaderELm18446744073709551615EEE") == 0) {
            notifyLoadFunc = DO_SIGN(addr);
        }
        //        // void RuntimeState::notifyUnload(const std::span<const Loader*>& newLoaders)
        //        // This does a lot of the grunt work for setting up the objc code
        //        else if (strcmp(symbolName, "__ZN5dyld412RuntimeState12notifyUnloadERKNSt3__14spanIPKNS_6LoaderELm18446744073709551615EEE") == 0) {
        //            notifyUnloadFunc = addr;
        //        }
        
        // dyld4::RuntimeState::notifyObjCPatching()
        //
        else if (strcmp(symbolName, "__ZN5dyld412RuntimeState18notifyObjCPatchingEv") == 0) {
            notifyObjcPatchingFunc = DO_SIGN(addr);
        }
        
        // dyld4::RuntimeState::incDlRefCount(dyld4::Loader const*)"
        else if (strcmp(symbolName, "__ZN5dyld412RuntimeState13incDlRefCountEPKNS_6LoaderE") == 0) {
            incrementLoaderFunc = DO_SIGN(addr);
        }
        
    });
    
    
    if (!notifyDebuggerFunc) {
        log_error("couldn't find dyld4::RuntimeState::notifyDebuggerLoad(dyld4::Loader const*)\n");
        return false;
    }
    
    if (!makeJITLoaderFunc) {
        log_error("couldn't find dyld4::JustInTimeLoader::make(dyld4::RuntimeState&, dyld3::MachOFile const*, char const*, dyld4::FileID const&, unsigned long long, bool, bool, bool, unsigned short, mach_o::Layout const*)\n");
        return false;
    }
    
    if (!dyldRuntimeStateVTable) {
        log_error("couldn't find dyld::RuntimeState c++ vtable\n");
        return false;
    }
    
    if (!runtInitializersBottomUpFunc) {
        log_error("couldn't find dyld4::JustInTimeLoader::runInitializers(dyld4::RuntimeState&) const\n");
        return false;
    }
    
    if (!applyFixupsFunc && !applyFixupsFuncBackup) {
        log_error("couldn't find dyld4::JustInTimeLoader::applyFixups(Diagnostics&, dyld4::RuntimeState&, dyld4::DyldCacheDataConstLazyScopedWriter&, bool, lsl::Vector<std::__1::pair<dyld4::Loader const*, char const*>>*) const\n");
        return false;
    }
    
    if (!loadDependentsFunc) {
        log_error("couldn't find dyld4::JustInTimeLoader::loadDependents(Diagnostics&, dyld4::RuntimeState&, dyld4::Loader::LoadOptions const&) const\n");
        return false;
    }
    
    if (!notifyLoadFunc) {
        log_error("couldn't find dyld4::JustInTimeLoader::loadDependents(Diagnostics&, dyld4::RuntimeState&, dyld4::Loader::LoadOptions const&) const\n");
        return false;
    }
    
    if (!notifyObjcPatchingFunc) {
        log_error("couldn't find dyld4::RuntimeState::notifyObjCPatching()\n");
        return false;
    }
    
    if (!incrementLoaderFunc) {
        log_error("couldn't find dyld4::RuntimeState::incDlRefCount(dyld4::Loader const*)\n");
        return false;
    }
    
    if (!getLoaderFunc) {
        log_error("couldn't find dyld4::Loader::getLoader(Diagnostics&, dyld4::RuntimeState&, char const*, dyld4::Loader::LoadOptions const&)\n");
        return false;
    }

    // now to find that global Runtime instance, we are searching for it by the RunTime C++ vtable
    const char* segments[] = {
        "__TPRO_CONST",
        "__DATA_CONST",
        "__DATA_DIRTY",
        "__DATA"
    };
    for (int z = 0; z < sizeof(segments)/sizeof(segments[0]); z++) {
        size_t sz = 0;
        uintptr_t *ptr = (uintptr_t*)getsegmentdata((const struct mach_header_64 *)gDyldMH, segments[z],  &sz);
        for (int i = 0; i < sz/sizeof(uintptr_t); i++) {
            // RuntimeState is offset by 0x10 due to inheritance of C++ cls, so the vtable start
            // isn't the vtable start that is referenced, we are
            uintptr_t potential = (uintptr_t)strip_pac((void*)ptr[i]);
            if (potential >= (uintptr_t)dyldRuntimeStateVTable && potential < (uintptr_t)(dyldRuntimeStateVTable + 64)) {
                gAPIs = (__typeof(gAPIs))&ptr[i];
                break;
            }
        }
        if (gAPIs) {
            break;
        }
    }
    
    // earlier iOS version (~16 store the APIs of interest in the following location
    if (!gAPIs) {
        size_t sz = 0;
        struct LibdyldDyld4Section {
            void*               apis;
            void*               allImageInfos;  // set by dyld to point to the dyld_all_image_infos struct
            //dyld4::ProgramVars  defaultVars;    // set by libdyld to have addresses of default crt globals in libdyld.dylib
            //dyld3::DyldLookFunc dyldLookupFuncAddr;
            //void* (*tlv_get_addrAddr)(dyld3::MachOAnalyzer::TLV_Thunk*);
        };
        struct LibdyldDyld4Section *ptr = getsectiondata(gDyldDylib, "__DATA_DIRTY", "__dyld4", &sz);
        if (ptr) {
            gAPIs = ptr->apis;
        }
        
    }
    
    if (!gAPIs) {
        log_error("couldn't find global instance of the runtime APIs\n");
        return false;
    }
    
    return true;
}

static bool find_symbols_if_needed(void) {
    static dispatch_once_t onceToken;
    static bool success = false;
    dispatch_once(&onceToken, ^{
        success = find_private_dyld_functions();
    });
    return success;
}

static void* handleFromLoader(const Dyld4JustInTimeLoader* ldr, bool firstOnly)
{
    uintptr_t dyldStart  = (uintptr_t)gDyldMH;
    
    // We need the low bit to store the "firstOnly" flag.  Loaders should be
    // at least 4-byte aligned though, so this is ok
    assert((((uintptr_t)ldr) & 1) == 0);
    uintptr_t flags = (firstOnly ? 1 : 0);
    void* handle = (void*)(((uintptr_t)ldr ^ dyldStart) | flags);
    
#if __has_feature(ptrauth_calls)
    if ( handle != NULL )
        handle = ptrauth_sign_unauthenticated(handle, ptrauth_key_process_dependent_data, ptrauth_string_discriminator("dlopen"));
#endif
    
    return handle;
}


#pragma mark - public

static void* _internal_dlopen_mmap(void *mmap_mem, void** out_memory, bool skip_load) {
    if (out_memory) {
        *out_memory = NULL;
    }
    
    void* resolved_memory = mmap_mem;
    if (find_symbols_if_needed() == false) {
        log_error("failed to find the needed symbols\n");
        return NULL;
    }
    
    // can we even read this memory?
    vm_size_t sz = sizeof(struct mach_header_64);
    struct mach_header_64 header = {0};
    if (vm_read_overwrite(mach_task_self(), (vm_address_t)mmap_mem, sz, (vm_offset_t)&header, (vm_size_t*)&sz) != KERN_SUCCESS) {
        log_error("failed to read memory\n");
        return NULL;
    }
    
    // is it a mach-o? is it a fat file?
    if (header.magic != MH_MAGIC_64 && header.magic != FAT_MAGIC) {
        log_error("invalid memory format\n");
        return NULL;
    }
    // TODO: handle fat logic
    
    __block bool success = true;
    uintptr_t slide = mh_get_slide(mmap_mem);
    DyldDiagnostics diag = {0};
    Dyld4FileID fileID = {0};
    
    // ios 26, we need vm alloc -> vm prot and use lldb to write to the existing RX memory
    // so we will need to create a new out address. This will map that rx and all other sections
    // to the newly created memory
    if (vm_needs_ios26_memory_prot_mitigation()) {
        vm_address_t addr = 0;
        if (vm_allocate(mach_task_self(), &addr, mh_get_size(mmap_mem), VM_FLAGS_ANYWHERE)) {
            log_error("vm allocate\n");
            return NULL;
        }
        
        if (vm_write(mach_task_self(), addr, (vm_offset_t)mmap_mem, (mach_msg_type_number_t)mh_get_size(mmap_mem))) {
            return NULL;
        }
        
        resolved_memory = (void*)addr;
        __block off_t map_offset = 0;
        mh_for_each_lc(mmap_mem, ^(struct load_command *cmd, bool *stop) {
            if ( cmd->cmd == LC_SEGMENT_64 ) {
                struct segment_command_64* seg = (struct segment_command_64*)cmd;
                int32_t protections = seg->initprot;
                
                // ignore the data const
                if (protections == PROT_READ) {
                    protections = PROT_READ|PROT_WRITE;
                }
                
                if (strcmp(seg->segname, "__PAGEZERO") == 0) {
                    return;
                }
                
       
                
                // special case we we have to mark RX memory fist and then use LLDB to to actually patch
                if (strcmp(seg->segname, "__TEXT") == 0) {
                    if (vm_protect(mach_task_self(), addr, seg->vmsize, false, protections)) {
                        *stop = true;
                        success = false;
                        log_err("Couldn't change memory to rx. TODO: implement iOS 26 backup\n");
                        return;
                        //                    if (vm_handle_ios26_make_mem_rx((vm_address_t)resolved_memory, mmap_mem, seg->vmsize) == false) {
                        //                        *stop = true;
                        //                        success = false;
                        //                    }
                    }
                } 
                
                map_offset += seg->vmsize;
                
            }
        });
        if (!success) {
            return NULL;
        }
        
    } else { // < ios 26
        resolved_memory = mmap_mem;
        mh_for_each_lc((struct mach_header_64*)resolved_memory, ^(struct load_command *cmd, bool *stop) {
            if (cmd->cmd == LC_SEGMENT_64) {
                struct segment_command_64* seg = (struct segment_command_64*)cmd;
                
                if (strcmp(seg->segname, "__PAGEZERO") == 0) {
                    return;
                }
                
                
                if (strcmp(seg->segname, "__TEXT") == 0) {
                    if (vm_protect(mach_task_self(), (vm_address_t)(slide + seg->vmaddr), seg->vmsize, false, seg->initprot) != KERN_SUCCESS) {
                        log_error("can't change segment %s 0x%llx to protections: %d\n", seg->segname, (slide + seg->vmaddr), seg->initprot);
                        success = false;
                        *stop = true;
                    }
                }
            }
        });
    }
    
    if (!success) {
        return NULL;
    }
    //    }
// TODO: move this somewhere else, we need to check if we are being debugged
    // changing to a bundle as it helps for dlclose
//    ((struct mach_header_64*)resolved_memory)->filetype = MH_BUNDLE;
    
    char dylibname[1024] = {0};
    static int counter = 0;
    __block const char* dylibID = NULL;
    mh_for_each_lc(resolved_memory, ^(struct load_command *cmd, bool *stop) {
        if (cmd->cmd == LC_ID_DYLIB) {
            struct dylib_command* dyldcmd = (struct dylib_command*)cmd;
            dylibID = (void*)((uintptr_t)dyldcmd + dyldcmd->dylib.name.offset);
            *stop = true;
        }
    });
    snprintf(dylibname, 1024, "[MEMORY]/%p/%s", resolved_memory, dylibID ? dylibID : "fuck_yeah");
    
    if (strlen(dylibname) == 0) {
        snprintf(dylibname, 1024, "[MEMORY] fuck yeah motherfucker %d", ++counter);
    }
    if (os_thread_self_unrestrict_tpro_to_rw(gDyldMH) == false) {
        return NULL;
    }
    Dyld4JustInTimeLoader* loader = makeJITLoaderFunc(gAPIs,
                                                      (struct mach_header_64*)resolved_memory,
                                                      strdup(dylibname), // TODO: dup needed?
                                                      &fileID,
                                                      0     /* sliceOffset     */,
                                                      false /* willNeverUnload */,
                                                      false /* leavedMapped    */,
                                                      false /* overridesCache  */,
                                                      0     /* dylibIndex      */,
                                                      (void*)NULL  /* layout          */,
                                                      false /* premapped*/);
    
    
    if (!skip_load) {
        
        
        Finder loaderFinder = ^(DyldDiagnostics* loadDiag, void* Platform, const char* loadPath, struct LoadOptions* options) {
            char resolvedPath[1024];
            snprintf(resolvedPath, 1024, "/Library/Developer/CoreSimulator/Volumes/iOS_23C54/Library/Developer/CoreSimulator/Profiles/Runtimes/iOS 26.2.simruntime/Contents/Resources/RuntimeRoot%s", loadPath);
//            options->rtldLocal = true;
//            options->canBeMissing = true;
            options->staticLinkage = true;
            Dyld4JustInTimeLoader* loader = getLoaderFunc(loadDiag, gAPIs, resolvedPath, options);
            if (loader) {
                return loader;
            }
            loader = getLoaderFunc(loadDiag, gAPIs, loadPath, options);
            if (loader) {
                return loader;
            }
            log_warn("couldn't find library location for %s\n", loadPath);
//            return getLoaderFunc(loadDiag, gAPIs, "/Library/Developer/CoreSimulator/Volumes/iOS_23C54/Library/Developer/CoreSimulator/Profiles/Runtimes/iOS 26.2.simruntime/Contents/Resources/RuntimeRoot//usr/lib/libSystem.B.dylib", options);
//            
//            return loader;
//            auto pos = loadersMap.find(loadPath);
//            if ( pos != loadersMap.end() ) {
//                return (const Loader*)pos->second;
//            }
//
//            // Handle symlinks containing relative paths.  Unfortunately the only way to do this right now is with the fake file system
//            char buffer[PATH_MAX];
//            if ( fileSystem.getRealPath(loadPath, buffer) ) {
//                pos = loadersMap.find(buffer);
//                if ( pos != loadersMap.end() ) {
//                    return (const Loader*)pos->second;
//                }
//            }
//
//            if ( !options.canBeMissing )
//                loadDiag.error("dependent dylib '%s' not found", loadPath);
            return ( Dyld4JustInTimeLoader*)NULL;
        };
        
//        Missing notFound = ^(const char*path) {
//            log_err("can't find \"%s\"\n", path);
//            printf("");
//        };
        
        // TODO: make sure these don't ever change in future/past dyld versions
        struct LoadOptions options = {
            .canBeDylib = true,
            .canBeBundle = true,
            .canBeMissing = true,
            .canBeExecutable = true,
            .forceUnloadable = false,
#if TARGET_OS_SIMULATOR
            .rtldLocal = true,
            .finder = loaderFinder,
//            .pathNotFoundHandler = notFound,
#endif
        };
        loadDependentsFunc(loader, &diag, gAPIs, &options);
#if !TARGET_OS_SIMULATOR
        // TODO: the path is all jacked up for simulator, you might need to impelement a finder
#if 0
        ERR: /Users/feet/code/dyldplus/dyldplus/dlopen_mem.c:  535: load depents failure Library not loaded: /usr/lib/libSystem.B.dylib
          Referenced from: <910425B7-E53A-3E85-AA90-0D409E047A8C> [MEMORY]/0x400010000/fuck_yeah
          Reason: tried: '/Users/feet/Library/Developer/Xcode/DerivedData/dyldplus-frdkvakfgvrcdjajztsfrvspwobt/Build/Products/Debug-iphonesimulator/libSystem.B.dylib' (no such file), '/Library/Developer/CoreSimulator/Volumes/iOS_23C54/Library/Developer/CoreSimulator/Profiles/Runtimes/iOS 26.2.simruntime/Contents/Resources/RuntimeRoot/usr/lib/system/introspection/libSystem.B.dylib' (no such file), '/usr/lib/libSystem.B.dylib' (no such file), '/System/Volumes/Preboot/Cryptexes/OS/usr/lib/libSystem.B.dylib' (no such file), '/usr/lib/libSystem.B.dylib' (no such file, no dyld cache)
#endif
        if (DIAG_ERROR(diag)) {
            log_error("load depents failure %s\n", GET_DIAG_MSG(diag));
            return NULL;
        }
#endif 
        
        // layout shows that the gAPIs is passed in at space[0] which then has a bool usually false following it.
        // This param is not used as the logic only kicks in when the dylib is in the shared cache, but still...
        Dyld4CacheDataConstLazyScopedWriter scoped = {0};
        scoped.space[0] = (uintptr_t)gAPIs;
        if (applyFixupsFunc) {
            applyFixupsFunc(loader, &diag,  gAPIs, &scoped, true /*allowLazyBinds*/, NULL /*materializingSymbols*/);
        } else {
            applyFixupsFuncBackup(loader, &diag, gAPIs, &scoped, true, NULL);
        }
        
        if (DIAG_ERROR(diag)) {
            log_error("applyFixups failure %s %p\n", GET_DIAG_MSG(diag), (void*)resolved_memory);
            return NULL;
        }
        // TODO: TLVs and other stuff your forgot to implement
        
        // we're done changing up the dylib, change to readonly now
        if (success == false) {
            log_error("couldn't change memory to correct permissions\n");
            return NULL;
        }
        
        struct FakeCPPSpanGenericLoader spanLoader = {0};
        // rememeber we're mimicking a std::span<G> here
        Dyld4JustInTimeLoader **loaders = calloc(20, sizeof(Dyld4JustInTimeLoader*));
        loaders[0] = loader;
        spanLoader.size = 1;
        spanLoader.next = loaders;
        notifyLoadFunc(gAPIs, &spanLoader);
        
        // TODO: is this ok?
//        free(loaders);
    }
    
    // by incrementing it, it puts it in the system for dlclose's
    incrementLoaderFunc(gAPIs, loader);
    
    // used for objc patching
    notifyObjcPatchingFunc(gAPIs);
    
    // at this point we should be good on setup, notify lldb and update the RuntimeState
    // it seems to freeze here on debugging so just remove this
#if !TARGET_OS_SIMULATOR
    notifyDebuggerFunc(gAPIs, loader);
#endif
    
    // change TPRO stuff back to read only
    os_thread_self_enforce_tpro_to_ronly(gDyldMH);
    
    if (!skip_load) {
        // call all the contstructors and +load's
        runtInitializersBottomUpFunc(loader, gAPIs);
    }
    
    *out_memory = resolved_memory;
    
    // return the handle for nornal dlopen, dlsym, dlclose
    return handleFromLoader(loader, false);
}


void* dlopen_mmap(void *mmap_mem, void** out_memory) {
    return _internal_dlopen_mmap(mmap_mem, out_memory, false);
}

void* dlopen_register_memory(void *mmap_mem) {
    return _internal_dlopen_mmap(mmap_mem, NULL, true);
}

