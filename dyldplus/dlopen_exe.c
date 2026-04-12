//
//  dlopen_exe.c
//
//

#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <pthread.h>
#include <mach-o/dyld_images.h>
#include "misc_helpers.h"

static uintptr_t constructor_addresses[10] = {0};
static uint8_t constructor_addresses_count = 0;
static uintptr_t dyld_header = 0;
static struct mach_header_64* gDyldMH = 0;
static struct dyld_all_image_infos *gAllImageInfos = NULL;
static void* todoFigureOutThisActualNameFunc = 0;

static bool setup_dyld_functions(void) {
    
    task_dyld_info_data_t info = {0};
    mach_msg_type_number_t info_sz = TASK_DYLD_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_DYLD_INFO, (task_info_t)&info, &info_sz)) {
        return false;
    }
    gAllImageInfos = (void*)info.all_image_info_addr;
    gDyldMH = (struct mach_header_64*)gAllImageInfos->dyldImageLoadAddress;
    
    uintptr_t slide = mh_get_slide(gDyldMH);
    
    mh_for_each_symbol(gDyldMH,  ^(const char* symbolName, uint64_t n_value, uint8_t n_type, uint8_t n_sect, uint16_t n_desc, bool* stop) {
        
        // dyld4::JustInTimeLoader::make(dyld4::RuntimeState&, dyld3::MachOFile const*, char const*, dyld4::FileID const&, unsigned long long, bool, bool, bool, unsigned short, mach_o::Layout const*)
        // creates the main structure of interest to handle and coordinate with the Runtime global instance
        if (strcmp(symbolName, "__ZN5dyld46Loader9getLoaderER11DiagnosticsRNS_12RuntimeStateEPKcRKNS0_11LoadOptionsE") == 0) {
            void* addr = (void*)(n_value + slide);
            todoFigureOutThisActualNameFunc = DO_SIGN(addr);
            *stop = true;
        }
    });
    
    if (!todoFigureOutThisActualNameFunc) {
        printf("couldn't find loaderFunc\n");
        return false;
    }
    
    return true;
}

static bool find_symbols_if_needed(void) {
    static dispatch_once_t onceToken;
    static bool success = false;
    dispatch_once(&onceToken, ^{
        success = setup_dyld_functions();
    });
    return success;
}

void* dlopen_exe(const char *image) {
    
#if defined(__arm64__) && defined(TARGET_OS_OSX) && TARGET_OS_OSX
    if (find_symbols_if_needed() == false) {
        return NULL;
    }
    
    // make an address to jump to after being caught by the exception
    uintptr_t branch_address = 0;
    kern_return_t kr = vm_make_executable_branch_island(mach_task_self(), strip_pac(todoFigureOutThisActualNameFunc), NULL, 0, &branch_address, 16);
    
    // setup a handler in case a constructor tries to take us down
    
    mach_exception_add_breakpoint_handler(mach_task_self(), todoFigureOutThisActualNameFunc, true /* use thread */, mach_thread_self(), ^bool(BPID bpID, void* address, thread_t thread, exception_type_t exception, int64_t codes[2],  arm_thread_state64_t *s, bool *goto_island) {
        
        arm_thread_state64_t *state = (void*)s;
        
        // breakpoint coming from
        // const Loader* Loader::getLoader(Diagnostics& diag, RuntimeState& state, const char* loadPath, const LoadOptions& options)
        // taken from Loader.h 145, modify the LoadOptions to patch allow executable
        struct remote_options {
            bool        launching;
            bool        staticLinkage;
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
        } *options = (void*)state->__x[3];
        
        options->canBeExecutable = true;
        
#if __has_feature(ptrauth_calls)
         arm_thread_state64_ptrauth_strip(*state);
//        arm_thread_state64_t newstate = {0}; //(void*)s;
//        memcpy(&newstate, s, sizeof(arm_thread_state64_t));
//        arm_thread_state64_ptrauth_strip(newstate);
//        static uint32_t signing_key = 0; //(uint32_t)(0xa8000000 & 0xff000000);
//        void *func_pc = (void *)arm_thread_state64_get_pc(*state);
//        func_pc = ptrauth_strip(func_pc, ptrauth_key_function_pointer);
//        func_pc += 4;
//        uint64_t pc_discriminator = ptrauth_blend_discriminator((void *)(unsigned long)signing_key, ptrauth_string_discriminator("pc"));
//        void* pacaddr = ptrauth_sign_unauthenticated((void*)func_pc, ptrauth_key_function_pointer, pc_discriminator);
//        arm_thread_state64_set_pc_presigned_fptr(*state, pacaddr);
//        arm_thread_state64_set_lr_presigned_fptr(*state, 123);

        
//        arm_thread_state64_set_pc_fptr(newstate, (void*)state->__opaque_pc);
//        arm_thread_state64_set_lr_fptr(newstate, (void*)state->__opaque_lr);
//        state->__opaque_pc = ptrauth_sign_unauthenticated((void*)(branch_address + 4), ptrauth_key_asia, 0);
        
//        state->__opaque_pc = ptrauth_sign_unauthenticated((void*)strip_pac(branch_address), ptrauth_key_asia, 0);
        state->__opaque_pc = (branch_address);
#else
        state->__pc = branch_address;
#endif
        
        HANDLE_ERR_RET_FALSE(thread_set_state(thread, ARM_THREAD_STATE64, (thread_state_t)state, ARM_THREAD_STATE64_COUNT));
        HANDLE_ERR_RET_FALSE(thread_set_exception_ports(thread, EXC_MASK_BREAKPOINT, MACH_PORT_NULL, 0, 0));
   
        return true;
    }, NULL);
    
    void* handle = dlopen(image, RTLD_NOW);
    
    return handle;
#else // defined(arm64), which means intel so therefore macos so just dlopen
    return dlopen(image, RTLD_NOW);
#endif
}



