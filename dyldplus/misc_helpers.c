//
//  misc.c
//  dynadump
//

#include <stdlib.h>
#include <stdbool.h>
#include <sys/sysctl.h>
#include <stdio.h>
#include <ptrauth.h>
#include <dlfcn.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <mach/mach.h>
#include <mach/task_info.h>
#include <mach/vm_map.h>
#include <mach/vm_region.h>
#include <mach-o/dyld.h>
#include <mach-o/fixup-chains.h>
#include <mach-o/getsect.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <assert.h>
#include <sys/sysctl.h>
#include <os/log.h>
#include <pthread/pthread.h>
#include <mach-o/ldsyms.h>
#include <dispatch/dispatch.h>
#include <mach/mach.h>
#include <mach-o/dyld_images.h>
#include <ctype.h>
#include "misc_helpers.h"

__BEGIN_DECLS

static mach_port_t exc_port = MACH_PORT_NULL;
#pragma mark - Preprocessor stuff -

#ifdef TARGET_OS_IPHONE // omg, why, Apple
kern_return_t mach_vm_protect
 (
  vm_map_t target_task,
  mach_vm_address_t address,
  mach_vm_size_t size,
  boolean_t set_maximum,
  vm_prot_t new_protection
  );

kern_return_t mach_vm_write
 (
  vm_map_t target_task,
  mach_vm_address_t address,
  vm_offset_t data,
  mach_msg_type_number_t dataCnt
  );

kern_return_t mach_vm_deallocate
 (
  vm_map_t target,
  mach_vm_address_t address,
  mach_vm_size_t size
  );
kern_return_t mach_vm_allocate
 (
  vm_map_t target,
  mach_vm_address_t *address,
  mach_vm_size_t size,
  int flags
  );

#ifndef __DARWIN_ARM_THREAD_STATE64_FLAGS_NO_PTRAUTH
#define __DARWIN_ARM_THREAD_STATE64_FLAGS_NO_PTRAUTH 1
#endif
#endif

#ifdef __LP64__
typedef struct mach_header_64 mach_header_t;
typedef struct segment_command_64 segment_command_t;
typedef struct section_64 section_t;
typedef struct nlist_64 nlist_t;
#define LC_SEGMENT_ARCH_DEPENDENT LC_SEGMENT_64
#else
typedef struct mach_header mach_header_t;
typedef struct segment_command segment_command_t;
typedef struct section section_t;
typedef struct nlist nlist_t;
#define LC_SEGMENT_ARCH_DEPENDENT LC_SEGMENT
#endif

bool g_debug = false;
bool g_color = true;
int g_verbose = 10;

#define LLDB_BREAKPOINT_OPCODE 0xd4200000
#ifndef SEG_DATA_CONST
#define SEG_DATA_CONST  "__DATA_CONST"
#endif

#ifdef DEBUG
#ifndef DEBUG_DIAGNOSE
#define DEBUG_DIAGNOSE() { PRINT_DEBUG("%s:%d trap", __PRETTY_FUNCTION__, __LINE__); __builtin_debugtrap(); }
#else
#define DEBUG_DIAGNOSE()
#endif
#endif



#define PRINT_DEBUG(f_, ...) if (g_print_debug) { os_log(OS_LOG_DEFAULT, f_, ##__VA_ARGS__); }
#define PRINT_ERROR(f_, ...) if (g_print_debug) { os_log_error(OS_LOG_DEFAULT, f_, ##__VA_ARGS__); }

#pragma mark - internal symbols -


__unused
static bool g_print_debug =
#if DEBUG
true;
#else
false;
#endif

#pragma mark - misc


#ifndef HEXDUMP_COLS
#define HEXDUMP_COLS 16
#endif


//__BEGIN_DECLS

void task_hexdump(task_t task, void* mem, size_t len, uintptr_t start_address) {
    void *buffer = calloc(1, len);
    vm_size_t sz = 0;
    if (vm_read_overwrite(task, (vm_address_t)mem, len, (vm_address_t)buffer, &sz) == KERN_SUCCESS) {
        hexdump(buffer, len, start_address);
    }
    free(buffer);
}

void hexdump(void *mem, size_t len, uintptr_t start_address)
{
    unsigned int i, j;

    for(i = 0; i < len + ((len % HEXDUMP_COLS) ? (HEXDUMP_COLS - len % HEXDUMP_COLS) : 0); i++)
    {
        /* print offset */
        if(i % HEXDUMP_COLS == 0)
        {
            log_outn("0x%012lx    0x%06x: ",  start_address + i, i);
        }

        /* print ASCII dump */
        if(i % HEXDUMP_COLS == (HEXDUMP_COLS - 1))
        {

            for(j = i - (HEXDUMP_COLS - 1); j <= i; j+= 4)
            {
                if(j + 4 > len) /* end of block, not really printing */
                {
                    if (j - 4 < len && *(char*)&mem[j]) {
                        log_outn("%x", *(char*)&mem[j]);
                    } else {
                        log_outn("  ");
                    }
                    if (j - 3 < len && *(char*)&mem[j+1]) {
                        log_outn("%x", *(char*)&mem[j+1]);
                    } else {
                        log_outn("  ");
                    }
                    if (j - 2 < len && *(char*)&mem[j+2]) {
                        log_outn("%x", *(char*)&mem[j+2]);
                    } else {
                        log_outn("  ");
                    }
                    if (j - 1 < len && *(char*)&mem[j]) {
                        log_outn("%x", *(char*)&mem[j+3]);
                    } else {
                        log_outn("  ");
                    }
//                    printf("        ");
                }
                else {
                    log_outn("%08x", *(uint32_t*)&mem[j]);
                }
                log_outn(" ");
            }




            for(j = i - (HEXDUMP_COLS - 1); j <= i; j++)
            {
                if(j >= len) /* end of block, not really printing */
                {
                    log_outn(" ");
                }
                else if(isprint(((char*)mem)[j])) /* printable char */
                {
                    log_outn("%c", 0xFF & ((char*)mem)[j]);
                }
                else /* other char */
                {
                    log_outn(".");
                }
            }

            log_outn("  ");
            for(j = i - (HEXDUMP_COLS - 1); j <= i; j+= 8)
            {
                if(j + 8 > len) /* end of block, not really printing */
                {

                    log_outn("        ");
                }
                else {
                    log_outn("%016llx",*(uint64_t*)&mem[j]);
                }
                log_outn(" ");
            }

            log_outn("\n");
            
        }
    }
}

__private_extern__
void* strip_pac(void* addr) {
#if defined(__arm64__)
    static uint32_t g_addressing_bits = 0;
    if (g_addressing_bits == 0) {
        size_t len = sizeof(uint32_t);
        if (sysctlbyname("machdep.virtual_address_size", &g_addressing_bits, &len,
                         NULL, 0) != 0) {
            g_addressing_bits = -1; // if err, f it, just assume anything goes
        }
    }
    uintptr_t mask = ((1UL << g_addressing_bits) - 1) ;
    return (void*)((uintptr_t)addr & mask);
#else
    return addr;
#endif
}


static inline uint64_t rotl64(uint64_t x, int r) {
    return (x << r) | (x >> (64 - r));
}

uint16_t siphash24(const char *message, size_t len) {
#define MAX_MESSAGE_BYTES 256
#define MAX_WORDS ((MAX_MESSAGE_BYTES / 8) + 1)
    if (len > MAX_MESSAGE_BYTES) {
        fprintf(stderr, "Message too long (max %d bytes)\n", MAX_MESSAGE_BYTES);
        return 0;
    }

    const int c = 2;
    const int d = 4;
    uint64_t msg_blocks[MAX_WORDS];
    size_t num_blocks = len / 8;

    // Process full 8-byte blocks
    for (size_t i = 0; i < num_blocks; ++i) {
        uint64_t word;
        memcpy(&word, message + i * 8, 8);
        msg_blocks[i] = word;
    }

    // Final block with message length encoded
    uint64_t last = ((uint64_t)(len & 0xFF)) << 56;
    for (size_t j = 0; j < (len % 8); ++j) {
        last |= ((uint64_t)(unsigned char)message[num_blocks * 8 + j]) << (j * 8);
    }
    msg_blocks[num_blocks++] = last;

    // SipHash initialization
    __uint128_t key = (__uint128_t)0xd48187421b8bec6fULL << 64 |
                      ((__uint128_t)0x794a1079ebc9d4b5ULL);
    uint64_t k0 = (uint64_t)(key);
    uint64_t k1 = (uint64_t)(key >> 64);

    uint64_t v0 = k0 ^ 0x736f6d6570736575ULL;
    uint64_t v1 = k1 ^ 0x646f72616e646f6dULL;
    uint64_t v2 = k0 ^ 0x6c7967656e657261ULL;
    uint64_t v3 = k1 ^ 0x7465646279746573ULL;

    // Compression
    for (size_t i = 0; i < num_blocks; ++i) {
        v3 ^= msg_blocks[i];
        for (int round = 0; round < c; ++round) {
            v0 += v1;  v2 += v3;
            v1 = rotl64(v1, 13); v3 = rotl64(v3, 16);
            v1 ^= v0;  v3 ^= v2;
            v0 = rotl64(v0, 32);
            v2 += v1;  v0 += v3;
            v1 = rotl64(v1, 17); v3 = rotl64(v3, 21);
            v1 ^= v2;  v3 ^= v0;
            v2 = rotl64(v2, 32);
        }
        v0 ^= msg_blocks[i];
    }

    // Finalization
    v2 ^= 0xff;
    for (int round = 0; round < d; ++round) {
        v0 += v1;  v2 += v3;
        v1 = rotl64(v1, 13); v3 = rotl64(v3, 16);
        v1 ^= v0;  v3 ^= v2;
        v0 = rotl64(v0, 32);
        v2 += v1;  v0 += v3;
        v1 = rotl64(v1, 17); v3 = rotl64(v3, 21);
        v1 ^= v2;  v3 ^= v0;
        v2 = rotl64(v2, 32);
    }

    uint64_t result = v0 ^ v1 ^ v2 ^ v3;
    return (uint16_t)((result % 0xFFFF) + 1);
}


int16_t pac_generate_descriminator(const void *src, unsigned long sz) {
    //https://www.youtube.com/watch?v=9neXmcwtCF8&list=PLouOX_372GvtD6jglet0i99XN2egehZ9B&index=3
    return siphash24(src, sz);
}

bool is_running_pac(void) {
    static dispatch_once_t onceToken;
    static bool is_pac = false;
    dispatch_once(&onceToken, ^{
        void* handle = dlopen("/usr/lib/system/libsystem_c.dylib ", RTLD_NOLOAD);
        void* funptr = dlsym(handle, "atoi");
        
        is_pac = (strip_pac(funptr) == funptr);
    });
    return is_pac;
}

#pragma mark - TPRO stuff
//
//    Some ARM64e hardware has a special register that can make rw memory r memory--even if you have
//    a proc's task(!!!). Dyld uses this to unlock the internal allocated memory during any updates to
//    the internal structs found in the __TPRO_CONST mach-o segment
//
#define _COMM_PAGE_START_ADDRESS (0x0000000FFFFFC000ULL)
#define _COMM_PAGE_TPRO_WRITE_ENABLE (_COMM_PAGE_START_ADDRESS + 0x0D0)
#define _COMM_PAGE_TPRO_WRITE_DISABLE (_COMM_PAGE_START_ADDRESS + 0x0D8)

__attribute__((always_inline))
uint64_t os_read_sprr(void)
{
    uint64_t v;
#if defined(__arm64__) && __arm64__
    __asm__ __volatile__("isb sy\n"
                         "mrs %0, S3_6_c15_c1_5\n"
                         : "=r"(v)::"memory");
#endif
    return v;
}

static bool protect_tpro_segment(void *header, bool should_protect) {
    __block bool success = true;
    mh_for_each_lc(header, ^(struct load_command *cmd, bool *stop) {
        if ( cmd->cmd == LC_SEGMENT_64 ) {
            struct segment_command_64* seg = (struct segment_command_64*)cmd;
            if (strcmp(seg->segname, "__TPRO_CONST") == 0) {
                uintptr_t slide = mh_get_slide(header);
                if (vm_protect(mach_task_self(), (vm_address_t)(slide + seg->vmaddr), seg->filesize, false, VM_PROT_READ | (should_protect ? VM_PROT_COPY : VM_PROT_WRITE ))) {
                    log_error("failed to unprotect stuff");
                    success = false;
                }
                
                *stop = true;
            }
        }
    });
    return success;
}

__attribute__((always_inline))
bool os_thread_self_unrestrict_tpro_to_rw(void* header) {
#if defined(__arm64__) && __arm64__
    if (!*(uint64_t*)_COMM_PAGE_TPRO_WRITE_ENABLE) {
        // Doesn't have TPRO, skip this
        return protect_tpro_segment(header, false);
    }
    uintptr_t sprr = os_read_sprr();
    uintptr_t tpro_bit = (1UL << 36);
    
    // already enabled, ignore
    if (sprr & tpro_bit) {
        return true;
    }
    
    sprr|= tpro_bit;
    
    __asm__ __volatile__("mov x0, %0\n"
                         "msr s3_6_c15_c1_5, x0\n"
                         "isb sy\n" ::"r"(sprr)
                         :  "x0");
#endif // arm64
    return true;
}

__attribute__((always_inline))
bool os_thread_self_enforce_tpro_to_ronly(void* header) {
#if defined(__arm64__) && __arm64__
    if (!*(uint64_t*)_COMM_PAGE_TPRO_WRITE_ENABLE) {
        return protect_tpro_segment(header, true);
    }
    uintptr_t sprr = os_read_sprr();
    uintptr_t tpro_bit = (1UL << 36);
    
    // already enabled, ignore
    if (!(sprr & tpro_bit)) {
        return true;
    }
    
    sprr|= ~tpro_bit;
    
    __asm__ __volatile__("mov x0, %0\n"
                         "msr s3_6_c15_c1_5, x0\n"
                         "isb sy\n" ::"r"(sprr)
                         :  "x0");
#endif // arm64
    return true;
}

#pragma mark - Virtual memory

int vm_get_mem_protection(void *addr, vm_prot_t *prot, vm_prot_t *max_prot) {
    vm_size_t size = 0;
    vm_address_t address = (vm_address_t)addr;
    memory_object_name_t object = MACH_PORT_NULL;
#ifdef __LP64__
    mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
    vm_region_basic_info_data_64_t info;
    HANDLE_ERR_RET(vm_region_64(mach_task_self(),
                                &address,
                                &size,
                                VM_REGION_BASIC_INFO_64,
                                (vm_region_info_64_t)&info,
                                &count,
                                &object));
#else
    mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT;
    vm_region_basic_info_data_t info;
    kern_return_t info_ret = vm_region(task, &address, &size, VM_REGION_BASIC_INFO, (vm_region_info_t)&info, &count, &object);
#endif
    if (prot != NULL) {
        *prot = info.protection;
    }
    
    if (max_prot != NULL) {
        *max_prot = info.max_protection;
    }
    
    return KERN_SUCCESS;
}

vm_size_t vm_get_page_size(void) {
    static vm_size_t sz = 0;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        host_page_size(HOST_NULL, &sz);
    });
    return sz;
}

// set a symbol breakpoint
// script e = lldb.SBError(); content = lldb.process.ReadMemory(`$arg2`, `$arg3`, e); lldb.process.WriteMemory(`$arg1`, content, e) ; e
// set to automatically continue
__attribute__((visibility("default")))
void lldb_callout(vm_address_t address, char* new_value, vm_size_t size) {
    
}

bool vm_needs_ios26_memory_prot_mitigation(void) {
    source_version_t version = {0};
    static int *image_notifier_func = NULL;
    if (!version.major) {
        struct mach_header_64* gDyldMH = NULL;
        task_dyld_info_data_t info = {0};
        mach_msg_type_number_t info_sz = TASK_DYLD_INFO_COUNT;
        if (task_info(mach_task_self(), TASK_DYLD_INFO, (task_info_t)&info, &info_sz)) {
            return -1;
        }
        struct dyld_all_image_infos* all_infos = (void*)info.all_image_info_addr;
        gDyldMH = (struct mach_header_64*)all_infos->dyldImageLoadAddress;
        mh_for_each_symbol(gDyldMH,  ^(const char *symbolName, uint64_t n_value, uint8_t n_type, uint8_t n_sect, uint16_t n_desc, bool *stop) {
            
//            printf("%s\n", symbolName);
            if (strcmp("lldb_image_notifier", symbolName) == 0) {
                image_notifier_func = (void*)n_value;
                *stop = true;
            }
        });
        
       version = mh_get_source_version(gDyldMH);
    }
    
    // ios 26 b1 dyld 1318.0.0.0.0
    if (version.major < 1318) {
        return false;
    }
    return true;
}

bool vm_handle_ios26_make_mem_rx(vm_address_t address, char* new_value, vm_size_t size) {
    
    lldb_callout(address, new_value, size);
    
    int *opcode = (int*)address;
    for (int i = 0; i < size / sizeof(uint32_t); i++) {
        if (opcode[i] != ((int *)new_value)[i]) {
            printf("ios 26 mmap rx memory failed. Are you sure you setup the breakpoint?\n");
            printf("br set -n lldb_callout -G1 -C \"script e = lldb.SBError(); content = lldb.process.ReadMemory(`$arg2`, `$arg3`, e); lldb.process.WriteMemory(`$arg1`, content, e) ; e\"\n");
            
//   br set -n lldb_callout -G1 -C "script e = lldb.SBError(); content = lldb.process.ReadMemory(`$arg2`, `$arg3`, e); lldb.process.WriteMemory(`$arg1`, content, e) ; e"
            return false;
        }
    }
    
    return true;
}

/// This needs to be free of any explicit function references as this code gets copied to a different page of memory so it doesn't get f'd if we are
/// setting RW- on the calling memory (typically if this code is compiled iinto the same library that is introspecting an external symbol)
static kern_return_t _vm_patch_executable_memory_internal(task_t task, vm_address_t address, vm_size_t size, char* patching_address, char* new_value, vm_prot_t og_protection, void* _vm_protect) {
    
    kern_return_t kr = 0;
    
    kern_return_t (*local_vm_protect)(vm_map_t,vm_address_t,vm_size_t,boolean_t,vm_prot_t) = _vm_protect;
    
    kr = local_vm_protect(task, (uintptr_t)address,  size, 0, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY);
    if (kr == KERN_SUCCESS) {
        /**
         * Once we failed to change the vm protection, we
         * MUST NOT continue the following write actions!
         * iOS 15 has corrected the const segments prot.
         * -- Lionfore Hao Jun 11th, 2021
         **/
        
    }
    for (int i = 0; i < size; i++) {
        patching_address[i] = new_value[i];
    }
    
    kr = local_vm_protect (task, (uintptr_t)address,  size, 0, og_protection);
    return kr;
}

kern_return_t vm_patch_executable_memory(task_t task, vm_address_t address, char* new_value, vm_size_t size) {

    kern_return_t kr = 0;
#if !TARGET_OS_OSX
    if (vm_needs_ios26_memory_prot_mitigation()) {
        bool success = vm_handle_ios26_make_mem_rx(address, new_value, size);
        return success ? KERN_SUCCESS : KERN_FAILURE;
    }
#endif
    
    kern_return_t (*local_vm_protect)(vm_map_t,vm_address_t,vm_size_t,boolean_t,vm_prot_t) = vm_protect;
    
    HANDLE_ERR_RET(local_vm_protect(task, (uintptr_t)address,  size, 0, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY));
    
    HANDLE_ERR_RET(vm_write(task, address, (vm_offset_t)new_value, (mach_msg_type_number_t)size));
    
    HANDLE_ERR_RET(local_vm_protect(task, (uintptr_t)address, size, 0, VM_PROT_READ|VM_PROT_EXECUTE));
    return kr;
}

kern_return_t vm_make_executable_branch_island(task_t task, void* target_address, char *orig_instructions, size_t orig_size, uintptr_t *out_address, uint8_t branch_register) {
    kern_return_t kr = KERN_SUCCESS;
    mach_msg_type_number_t sz = (mach_msg_type_number_t)vm_get_page_size();
    vm_address_t addr = 0;
    HANDLE_ERR_RET(vm_allocate(task, &addr, sz, VM_FLAGS_ANYWHERE));
    HANDLE_ERR_RET(vm_protect(task, addr, sz, 0, VM_PROT_READ|VM_PROT_WRITE));
    
    if (branch_register > 28) {
        log_err("invalid branch register");
        return KERN_FAILURE;
    }
    uintptr_t offset_addr = addr;
    uint32_t noop = 0xD503201F;
    HANDLE_ERR_RET(vm_write(task, (vm_address_t)offset_addr, (vm_offset_t)&noop, (mach_msg_type_number_t)sizeof(noop)));
    offset_addr += sizeof(noop);
    if (orig_size) {
        HANDLE_ERR_RET(vm_write(task, (vm_address_t)offset_addr, (vm_offset_t)orig_instructions, (mach_msg_type_number_t)orig_size));
    }
    offset_addr += orig_size;
    
    arm64_mov_op moves[5] = {0};
    for (int i = 0; i < 4; i++) {
        uintptr_t val = ((uintptr_t)target_address & (0xffffUL << (16 * i))) >> (16 * i);
        uint32_t ins = op_create_mov_opcode(branch_register, i * 16, val);
        memcpy(&moves[i], &ins, sizeof(uint32_t));
    }
    
    uint32_t ins = op_create_br_opcode(branch_register);
    memcpy(&moves[4], &ins, sizeof(uint32_t));
    
    HANDLE_ERR_RET(vm_write(task, (vm_address_t)offset_addr, (vm_offset_t)&moves, sizeof(moves)));
    
    HANDLE_ERR_RET(vm_protect(task, addr, sz, 0, VM_PROT_READ|VM_PROT_EXECUTE));
    log_debug("branch island: %p, original address: %p", (void*)addr, (void*)target_address);
    *out_address = addr;
    
    return kr;
}

kern_return_t vm_safely_patch_executable_memory(void *indirect_symbol_bindings, void* new_value, vm_size_t patch_size) {
    
    vm_size_t sz = vm_get_page_size();
    vm_address_t addr = 0;
    vm_prot_t protections = 0;
    
    HANDLE_ERR_RET(vm_allocate(mach_task_self(), &addr, sz, VM_FLAGS_ANYWHERE));
    // this should be the default, but make sure...
    HANDLE_ERR_RET(vm_protect(mach_task_self(), addr, sz, 0, VM_PROT_READ|VM_PROT_WRITE));
    // write mem to newly allocated address
    HANDLE_ERR_RET(vm_write(mach_task_self(), addr, (vm_address_t)strip_pac(_vm_patch_executable_memory_internal), (mach_msg_type_number_t)sz /* rounding up, yolo */));
    // make it R-X, shouldn't need a COW here
    HANDLE_ERR_RET(vm_protect(mach_task_self(), addr, sz, 0, VM_PROT_READ|VM_PROT_EXECUTE));
    
    vm_address_t patching_memory = (vm_address_t)indirect_symbol_bindings;
    HANDLE_ERR_RET(vm_get_mem_protection((void*)patching_memory, &protections, NULL));
    
    kern_return_t (*dup_modify_memory)(task_t task, vm_address_t address, vm_size_t size, vm_address_t *patching_address, void* new_value, vm_prot_t og_protection, void* _vm_protect) = ptrauth_sign_unauthenticated((void*)addr, ptrauth_key_function_pointer, 0);
    
    HANDLE_ERR_RET(dup_modify_memory(mach_task_self(), patching_memory, patch_size,  (vm_address_t*)indirect_symbol_bindings, new_value, protections, mach_vm_protect));
    
    HANDLE_ERR_RET(vm_deallocate(mach_task_self(), addr, sz));
    
    return KERN_SUCCESS;
}


#pragma mark - opcode logic

bool op_is_adrp_instruction(uint32_t *insr) {
    arm64_adrp_op *ins =  (void*)insr;
    if (ins->op2 == 0b10000 && ins->op == 1) {
        return true;
    }
    return false;
}

uint32_t op_create_adrp_opcode(uint8_t reg, uintptr_t start_addr, uintptr_t dest_addr) { // 1
    uint32_t op = 0;
    arm64_adrp_op *a = (void*)&op;
    a->op = 1;
    a->op2 = 0b10000;
    uintptr_t mask = ~((uintptr_t)0xfff);
    int32_t offset = ((int32_t)((dest_addr & mask) - (start_addr & mask))) / 4096;
    a->negative = offset < 0 ? 1 : 0;
    a->reg = reg;
    a->val2bits = (offset & 3);
    // Remaing val contains bit 3 and on, throw away first 2 bits
    a->val = (offset >> 2);
    return op;
}

uintptr_t op_resolve_adrp_opcode(uint32_t *insr, uint8_t *dreg) {
    arm64_adrp_op *ins =  (void*)insr;
    uintptr_t addr = (uintptr_t)insr & ~0xFFFUL;
    addr += ((ins->val << 2) + (ins->val2bits & 0x3)) * 0x1000;
    if (dreg) {
        *dreg = ins->reg;
    }
    return addr;
}

bool op_is_ldr_instruction(uint32_t *insr) {
    arm64_ldr_op *ins =  (void*)insr;
    if (ins->op == 0b11111 && ins->op2 == 0b010 && ins->is_ldr) {
        return true;
    }
    return false;
}

bool op_is_add_instruction(uint32_t *insr) {
    arm64_add_op *ins =  (void*)insr;
    if (ins->op == 0b1 && ins->op2 == 0b0100010 && ins->is_sub == 0) {
        return true;
    }
    return false;
}

bool op_is_sub_instruction(uint32_t *insr) {
    arm64_add_op *ins =  (void*)insr;
    if (ins->op == 0b1 && ins->op2 == 0b0100010 && ins->is_sub == 1) {
        return true;
    }
    return false;
}

uint32_t op_create_add_opcode(uint8_t dreg, uint8_t sreg, int16_t val, bool lslshift) { // 2
    uint32_t op = 0;
    arm64_add_op *a = (void*)&op;
    a->op = 1;
    a->lsl = lslshift;
    a->op2 = 0b0100010;
    a->dreg = dreg;
    a->sreg = sreg;
    a->val = val;
    a->is_sub = val < 0 ? 1 : 0;
    return op;
}

uint32_t op_create_br_opcode (uint8_t dreg) {
    uint32_t op = 0;
    arm64_br_op *a = (void*)&op;
    a->op = 0b1101011000011111000000;
    a->dreg = dreg;
    return op;
}

bool op_is_br_instruction(uint32_t *insr) {
    arm64_br_op *ins =  (void*)insr;
    if (ins->op == 0b1101011000011111000000 ) {
        return true;
    }
    return false;
}

// Check if opcode is a blr (Branch with Link to Register) instruction
bool op_is_blr_instruction(uint32_t *insr) {
    // blr xN encoding: 1101011000111111000000xxxxx
    // Mask:  0xFFFFFC1F (same as br but different op bits)
    // Value: 0xD63F0000 (bit 21 is 1, making it 0x3F instead of 0x1F)
    uint32_t opcode = *insr;
    uint32_t mask = 0xFFFFFC1F;
    uint32_t pattern = 0xD63F0000;
    
    return (opcode & mask) == pattern;
}

// Check if opcode is a blraa (Branch with Link to Register with pointer auth) instruction
bool op_is_blraa_instruction(uint32_t *insr) {
    // blraa xN, xM encoding: 1101011100111111000010mmmmmnnnnn
    // Similar to braa but with bit 21 set (0x3F instead of 0x1F)
    uint32_t opcode = *insr;
    uint32_t mask = 0xFEFFF800;
    uint32_t pattern = 0xD73F0800;
    
    return (opcode & mask) == pattern;
}

// Combined test function for br, blr, and blraa opcodes
typedef enum {
    ARM64_BRANCH_TYPE_NONE = 0,
    ARM64_BRANCH_TYPE_BR,
    ARM64_BRANCH_TYPE_BLR,
    ARM64_BRANCH_TYPE_BRAA,
    ARM64_BRANCH_TYPE_BLRAA
} arm64_branch_type_t;

arm64_branch_type_t op_get_branch_type(uint32_t *insr) {
    if (op_is_br_instruction(insr)) {
        return ARM64_BRANCH_TYPE_BR;
    }
    if (op_is_blr_instruction(insr)) {
        return ARM64_BRANCH_TYPE_BLR;
    }
    if (op_is_braa_instruction(insr)) {
        return ARM64_BRANCH_TYPE_BRAA;
    }
    if (op_is_blraa_instruction(insr)) {
        return ARM64_BRANCH_TYPE_BLRAA;
    }
    return ARM64_BRANCH_TYPE_NONE;
}

// Convenience function to check if it's any branch register instruction
bool op_is_branch_register_instruction(uint32_t *insr) {
    return op_get_branch_type(insr) != ARM64_BRANCH_TYPE_NONE;
}


bool op_is_braa_instruction(uint32_t *insr) {
    arm64_braa_op *ins =  (void*)insr;
    if (ins->op == 0b1101011100011111000010 ) {
        return true;
    }
    return false;
}

bool op_is_stp_instruction(uint32_t *insr) {
    arm64_stp_op *ins =  (void*)insr;
    // Check for STP: fixed=0b101, L=0 (store), V=0 (GPR)
    if (ins->fixed == 0b01010 && ins->isLDP == 0 && ins->V == 0 ) {
        return true;
    }
    return false;
}

bool op_is_ldp_instruction(uint32_t *insr) {
    arm64_stp_op *ins =  (void*)insr;
    // Check for LDP: fixed=0b101, L=1 (load), V=0 (GPR)
    if (ins->fixed == 0b101 && ins->isLDP == 1 && ins->V == 0) {
        return true;
    }
    return false;
}

bool op_is_paci_instruction(uint32_t *insr) {
    arm64_paci_op *ins =  (void*)insr;
    if (ins->op == 0b1101010100000011001000110 && ins->op2 == 0b111111) {
        return true;
    }
    return false;
}

int32_t op_extract_stp_imm(uint32_t insn) {
    return (((int32_t)(insn << 10)) >> 25) << 3;
}

uint32_t op_create_stp_opcode(uint8_t sreg1, uint8_t sreg2, uint8_t dreg, int8_t offset) {
    uint32_t op = 0;
    arm64_stp_op *a = (void*)&op;
    
    // For stp x29, x30, [sp, #-0x10]!
    // sreg1 = 29 (x29), sreg2 = 30 (x30), dreg = 31 (sp), offset = -2 (scaled)
    
    a->is64 = 1;          // 64-bit variant
    a->fixed = 0b01010;   // Store/Load pair fixed bits
//    a->size = 0b10;     // 64-bit registers
    a->V = 0;           // General purpose registers (not SIMD/FP)
    a->opc = 0b11;      // Pre-index addressing mode (writeback)
    a->isLDP = 0;           // Store (not load)
    a->imm7 = offset & 0x7F;  // Signed 7-bit immediate (already scaled by 8)
    a->rt2 = sreg2;     // Second source register
    a->rn = dreg;       // Base register (e.g., sp)
    a->rt = sreg1;      // First source register
    
    return op;
}

uint32_t op_create_mov_opcode(uint8_t dreg, uint8_t lsl, int16_t value)
{
    uint32_t op = 0;
    arm64_mov_op *a = (arm64_mov_op *)&op;

    // Accept actual shifts: 0, 16, 32, 48
    if (lsl > 48 || (lsl % 16) != 0)
        assert(0);

    a->sf    = 1;                 // X register
    a->opc   = 0b10;              // MOVZ
    a->fixed = 0b100101;          // move-wide fixed pattern
    a->hw    = lsl / 16;          // encode shift selector
    a->value = (uint16_t)value;   // imm16
    a->dreg  = dreg & 0x1f;

    return op;
}

void mem_create_opcodes_to_address(void *target) {
    __asm__ volatile (
                      // movz sets bits [15:0] of x16 to 0xCDEF (lower half of 0x1234567890ABCDEF),
                      // zeroing the upper bits.  “movz” is an assembler alias of “mov” for a 16-bit immediate.
                      "movz  x16, #0\n"
                      // movk (lsl #16) patches bits [31:16] to 0x90AB, preserving lower half.
                      "movk  x16, #0x0, lsl #16\n"
                      // movk (lsl #32) patches bits [47:32] to 0x5678.
                      "movk  x16, #0x0, lsl #32\n"
                      // movk (lsl #48) patches bits [63:48] to 0x1234.
                      "movk  x16, #0x0, lsl #48\n"
                      // Finally, branch to the address now in x16.
                      "br    x16\n"
                      :
                      : /* no inputs */
                      : "x16", "memory"
                      );
}

static inline void jump_to_address(void (*target)(void)) {
    __asm__ volatile(
                     // Move the address in the input register into x16:
                     "mov    x16, %0\n"
                     // Branch to x16:
                     "br     x16\n"
                     :
                     : "r"(target)        // %0 = target function pointer
                     : "x16", "memory"    // We clobber x16 and memory (in case the jumped‐to code accesses memory)
                     );
}


uint32_t op_create_svc_opcode(uint16_t imm16) {
    return 0xD4000001 | ((uint32_t)imm16 << 5);
}

uint32_t op_create_ret_opcode(void) {
    return 0xd65f03c0;
}

uint32_t op_create_brk_opcode(uint8_t ident) {
    return LLDB_BREAKPOINT_OPCODE  | ident;
}


/// mig generated structs, extracted from mig mach_exec.defs
#pragma pack(push, 4)

typedef struct {
    mach_msg_header_t Head;
    /* start of the kernel processed data */
    mach_msg_body_t msgh_body;
    mach_msg_port_descriptor_t thread;
    mach_msg_port_descriptor_t task;
    /* end of the kernel processed data */
    NDR_record_t NDR;
    exception_type_t exception;
    mach_msg_type_number_t codeCnt;
    int64_t code[2];
} exc_state_identity_req __attribute__((unused));

typedef struct {
    mach_msg_header_t Head;
    NDR_record_t NDR;
    kern_return_t RetCode;
} exc_state_identity_resp __attribute__((unused));

//typedef struct {
//    mach_msg_header_t Head;
//    NDR_record_t NDR;
//    kern_return_t RetCode;
//    int flavor;
//    mach_msg_type_number_t new_stateCnt;
//    natural_t new_state[1296];
//} exc_state_identity_resp __attribute__((unused));

//typedef struct {
//    mach_msg_header_t Head;
//    /* start of the kernel processed data */
//    mach_msg_body_t msgh_body;
//    mach_msg_port_descriptor_t thread;
//    mach_msg_port_descriptor_t task;
//    /* end of the kernel processed data */
//    NDR_record_t NDR;
//    exception_type_t exception;
//    mach_msg_type_number_t codeCnt;
//    int64_t code[2];
//    int flavor;
//    mach_msg_type_number_t old_stateCnt;
//    natural_t old_state[1296];
//} exc_state_identity_req;
#pragma pack(pop)

//////// breakpoint stuff
///
///




static dispatch_semaphore_t exception_server_semaphore = NULL;
static struct ExceptionCallback *g_exception_handlers = NULL;

static void* exception_server_thread(void *arg) {
    pthread_setname_np("Exception Handler");
    dispatch_semaphore_signal(exception_server_semaphore);
    
    kern_return_t kr = KERN_SUCCESS;
    
    
    while(1) {
        #define GOOD_E_NUFF_BUFSIZE 0x1000
        char buffer[GOOD_E_NUFF_BUFSIZE];
        mach_msg_header_t *msg = (void*)buffer;
        msg->msgh_remote_port = MACH_PORT_NULL;
        msg->msgh_id = 2405; // mach_exception_state_identity
        msg->msgh_local_port = exc_port;
        msg->msgh_size = GOOD_E_NUFF_BUFSIZE;
        
        log_debug("about to listen on the exc handler...\n");
        
        if ((kr = mach_msg_receive(msg))) {
            // other thread will mod -1 the port on exit so ignore MACH_RCV_PORT_CHANGED
            if (kr != MACH_RCV_PORT_CHANGED) {
                log_error("recv err %s %x\n", mach_error_string(kr), kr);
                HANDLE_ERR(kr);
            }
            return NULL;
        }
        
        exc_state_identity_req* req = (exc_state_identity_req*)msg;
        
        // mach_notify_dead_name from mach_notify.defs
        // remember we have a mach_port_request_notification which should be mig 3213
        // listening on this port for a dead task
        if (72 == req->Head.msgh_id) {
            struct {
                mach_msg_header_t Head;
                NDR_record_t NDR;
                mach_port_name_t name;
            } *dead = (void*)req;
            
            ExceptionCallback_t *tmp = g_exception_handlers;
            while (tmp) {
                if (tmp->task == dead->name) {
                    log_out("remote task died \"%s\" (%d)", tmp->path, tmp->pid);
                    exit(22);
                }
                tmp = tmp->next;
            }
        }
        
        thread_t remote_thread = req->thread.name;
        log_debug("caught exception: %d, subcode: 0x%016llx, 0x%016llx\n", req->exception, req->code[0], req->code[1]);
        
        if (req->exception != EXC_BAD_ACCESS && req->exception != EXC_BREAKPOINT) {
            printf("");
        }
        
        arm_thread_state64_t state = {}, scratch_state = {};
        mach_msg_type_number_t cnt = ARM_THREAD_STATE64_COUNT;
        HANDLE_ERR(thread_get_state(req->thread.name, ARM_THREAD_STATE64, (thread_state_t)&state, &cnt));
        

        bool handled = false;
        void* pc = (void*)strip_pac(get_thread_reg(state, pc));
        ExceptionCallback_t *tmp = g_exception_handlers;
        
        while (tmp) {
            if (pc == tmp->address || tmp->address == BREAKPOINT_ADDR_ALL) {
                memcpy(&scratch_state, &state, sizeof(scratch_state));
                bool goto_island = false;
                handled = tmp->callback(tmp->bid, pc, req->thread.name, req->exception, req->code,  &scratch_state, &goto_island);
                
                
                if (handled) {
                    if (goto_island && tmp->branch_island_address) {
                        void* newpc = ptrauth_sign_unauthenticated(tmp->branch_island_address, ptrauth_key_function_pointer, 0);
                        arm_thread_state64_set_pc_fptr(scratch_state, newpc);
                        mach_msg_type_number_t sz = ARM_THREAD_STATE64_COUNT;
                        
                        if ((get_thread_flags(scratch_state) & __DARWIN_ARM_THREAD_STATE64_FLAGS_NO_PTRAUTH) == 0) {
                            HANDLE_ERR(thread_convert_thread_state(req->thread.name, THREAD_CONVERT_THREAD_STATE_FROM_SELF, ARM_THREAD_STATE64, (thread_state_t)&scratch_state, sz, (thread_state_t)&scratch_state, &sz));
                        }
                    }
                    
                    if (memcmp(&scratch_state, &state, sizeof(scratch_state)) != 0) {
                        HANDLE_ERR(thread_set_state(req->thread.name, ARM_THREAD_STATE64, (thread_state_t)&scratch_state, ARM_THREAD_STATE64_COUNT));
                    }
                    
                    break;
                }
            }
            tmp = tmp->next;
        }
        if (!handled) {
            log_debug("ignored breakpoint at 0x%llx\n", req->code[1]);
        }
        
        exc_state_identity_resp *resp = (exc_state_identity_resp*)msg;
        msg->msgh_local_port = MACH_PORT_NULL;
        msg->msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
        msg->msgh_id += 100; // mig responses are always 100 higher
        msg->msgh_size = sizeof(exc_state_identity_resp);
        resp->NDR = NDR_record;
        // say we handled it or defer to someone else (like debugserver) via MIG_NO_REPLY
        resp->RetCode = handled ? KERN_SUCCESS : MIG_NO_REPLY;
        
        if ((kr = mach_msg_send(msg))) {
            HANDLE_ERR(kr);
            break;
        }
        if (tmp && tmp->postCallback) {
            tmp->postCallback( remote_thread, tmp->bid);
        }
        log_debug("gave a mach exec repsonse %d\n", resp->RetCode);
        
    }
    return NULL;
}

static bool setup_exception_server_thread(void) {
    exception_server_semaphore = dispatch_semaphore_create(0);
    pthread_t exception_pthread = NULL;
    
    pthread_create(&exception_pthread, NULL, exception_server_thread, NULL);
    struct sched_param param;
    /* Change our policy to fast af */
    int policy = 0;
    int ret = pthread_getschedparam(exception_pthread, &policy, &param);
    param.sched_priority = 47;
    ret = pthread_setschedparam(exception_pthread, policy, &param);
    pthread_detach(exception_pthread);
    
    return dispatch_semaphore_wait(exception_server_semaphore, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC)) == 0 ? true : false;
}

void mach_exception_remove_breakpoint(BPID identifier) {
    ExceptionCallback_t *tmp  = g_exception_handlers;
    ExceptionCallback_t *prev = NULL;
    
    // If head node holds the key
    if (tmp != NULL && tmp->bid == identifier) {
        g_exception_handlers = tmp->next;  // Move head
    } else {
        while (tmp != NULL && tmp->bid != identifier) {
            prev = tmp;
            tmp = tmp->next;
        }
    }
    
    
    if (tmp) {
        // if thread, walk it again and see if there are any other references to the thread
        // if no others, we can remove a thread exception
        if (tmp->thread) {
            uint64_t tid = dthread_get_identifier(tmp->thread);
            prev = g_exception_handlers;
            bool remove_thread = true;
            dthread_get_identifier(tmp->thread);
            while (prev) {
                if (tmp->bid != prev->bid && dthread_get_identifier(tmp->thread) == tid) {
                    remove_thread = false;
                    break;
                }
                prev = prev->next;
            }
            // TODO: bug figure out where and how to remove threads for transient or ones that ar e
            // always around 
//            if (remove_thread) {
//                (thread_set_exception_ports(tmp->thread, EXC_MASK_ALL, MACH_PORT_NULL, EXCEPTION_DEFAULT|MACH_EXCEPTION_CODES, ARM_THREAD_STATE64));
//            }
        }
        // TODO: bug here for multiple breakpoints on the same address
        if (tmp->address && tmp->address != BREAKPOINT_ADDR_ALL && tmp->orig_opcode && tmp->active) {
            vm_patch_executable_memory(tmp->task, (vm_address_t)tmp->address, (char*)&tmp->orig_opcode, sizeof(uint32_t));
        }
        
//        free(tmp);
    }
}

void mach_exception_cleanup_breakpoints(void) {
    while (g_exception_handlers != NULL) {
        mach_exception_remove_breakpoint(g_exception_handlers->bid);
    }
}

BPID mach_exception_add_breakpoint_handler(task_t task, void* address, bool use_thread, thread_t thread, ExeceptionHandlerCallback callback, ExceptionPostContinueCallback postCallback) {
    static dispatch_once_t onceToken;
    static bool success = false;
    static int id_counter = 0;
    kern_return_t kr = KERN_SUCCESS;

    dispatch_once(&onceToken, ^{
        HANDLE_ERR(mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
                                      &exc_port));
        
        // Add the ability to send messages on the new exception port
        HANDLE_ERR(mach_port_insert_right(mach_task_self(), exc_port,
                                          exc_port, MACH_MSG_TYPE_MAKE_SEND));
        
        success = setup_exception_server_thread();
//  TODO:      atexit(mach_exception_do_cleanup);
    });
    
    assert(exc_port);
    exception_mask_t masks[EXC_TYPES_COUNT];
    mach_port_t ports[EXC_TYPES_COUNT];
    exception_behavior_t behaviors[EXC_TYPES_COUNT];
    thread_state_flavor_t flavors[EXC_TYPES_COUNT];
    mach_msg_type_number_t maskCnt = EXC_TYPES_COUNT;
    if (use_thread) {
        if (thread_get_exception_ports(thread, EXC_MASK_ALL, masks, &maskCnt, ports, behaviors, flavors) != KERN_SUCCESS) {
            log_err("invalid thread thread_get_exception_ports");
            return BREAKPOINT_INVALID_ID;
        }
        
        if (maskCnt == 0) {
            if (maskCnt != 0) {
                for (int i = 0; i < maskCnt; i++) {
                    log_debug("existing thread exception handlers ports: %x mask: %x, behavior %x, flavor: %x", ports[i], masks[i], behaviors[i], flavors[i]);
                }
                
                log_out("[WARNING] hijacking existing task exception port from somewhere else");
            }
        }
        HANDLE_ERR(thread_set_exception_ports(thread, EXC_MASK_ALL, exc_port, EXCEPTION_DEFAULT|MACH_EXCEPTION_CODES, 0));
    } else {
        if (task_get_exception_ports(task, EXC_MASK_ALL, masks, &maskCnt, ports, behaviors, flavors) != KERN_SUCCESS) {
            log_err("invalid thread thread_get_exception_ports");
            return BREAKPOINT_INVALID_ID;
        }
        if (maskCnt != 0) {
            for (int i = 0; i < maskCnt; i++) {
                log_debug("existing task exception handlers ports: %x mask: %x, behavior %x, flavor: %x", ports[i], masks[i], behaviors[i], flavors[i]);
            }
            
            log_out("[WARNING] hijacking existing task exception port from somewhere else");
        }
        HANDLE_ERR(task_set_exception_ports(task, EXC_MASK_ALL, exc_port, EXCEPTION_DEFAULT|MACH_EXCEPTION_CODES, 0));
    }
    if (!success || kr) {
        log_err("invalid breakpoint");
        return BREAKPOINT_INVALID_ID;
    }
    
    ExceptionCallback_t *cb = calloc(1, sizeof(ExceptionCallback_t));
    cb->callback = callback;
    cb->address = address;
    cb->task = task;
    pid_for_task(task, &cb->pid);
    process_path_for_pid(cb->pid, cb->path, PATH_MAX);
    cb->bid = ++id_counter;
    cb->thread = thread;
    cb->postCallback = postCallback;
    cb->active = true;
    
    if (!g_exception_handlers) {
        g_exception_handlers = cb;
    } else {
        ExceptionCallback_t *tmp  = g_exception_handlers;
        while (tmp->next) {
            tmp = tmp->next;
        }
        tmp->next = cb;
    }
    if (address != BREAKPOINT_ADDR_ALL && address != 0) {
        
        // we'll make a branch island here, so we avoid the thread_set_state hell
        // apple has made with entitlements. This will setup r/x mem that contains
        // the single opcode we overwrote with the brk instruction. After that
        // it will setup the address to jump back into with the offset being + 4
        // bytes and using the x16 reg as that is usually for syscals and rarely
        // ever used as a param
        //
        // this avoids the thread_set_state and is less expensive for stopping
        // starting control
        vm_size_t sz = sizeof(uint32_t);
        HANDLE_ERR(vm_read_overwrite(task, (vm_address_t)address, sz, (vm_address_t)&cb->orig_opcode, &sz));
        HANDLE_ERR(vm_make_executable_branch_island(task, address + 4, (void*)&cb->orig_opcode, sz, (void*)&cb->branch_island_address, 8));
        uint32_t breakpoint_opcode = LLDB_BREAKPOINT_OPCODE;
        HANDLE_ERR(vm_patch_executable_memory(task, (vm_address_t)address,  (char*)&breakpoint_opcode,  sz));
    }
    
    // no_sendersp needed to avoid error, even tho we wont use it
    mach_port_t no_sendsersp = MACH_PORT_NULL;
    HANDLE_ERR(mach_port_request_notification(mach_task_self(), task, MACH_NOTIFY_DEAD_NAME, 0, exc_port, MACH_MSG_TYPE_MAKE_SEND_ONCE, &no_sendsersp));
    
    return cb->bid;
}

#pragma macho helpers


struct LayoutInfo {
    uintptr_t    slide;
    uintptr_t    textUnslidVMAddr;
    uintptr_t    linkeditUnslidVMAddr;
    uint32_t     linkeditFileOffset;
    uint32_t     linkeditFileSize;
    uint32_t     linkeditSegIndex;
    uint32_t     lastSegIndex;
};

struct LinkEditInfo
{
    struct dyld_info_command*        dyldInfo;
    struct linkedit_data_command*    exportsTrie;
    struct linkedit_data_command*    chainedFixups;
    struct symtab_command*           symTab;
    struct dysymtab_command*         dynSymTab;
    struct linkedit_data_command*    splitSegInfo;
    struct linkedit_data_command*    functionStarts;
    struct linkedit_data_command*    dataInCode;
    struct linkedit_data_command*    codeSig;
    struct LayoutInfo                layout;
};


struct dyld_cache_local_symbols_info
{
    uint32_t    nlistOffset;        // offset into this chunk of nlist entries
    uint32_t    nlistCount;         // count of nlist entries
    uint32_t    stringsOffset;      // offset into this chunk of string pool
    uint32_t    stringsSize;        // byte count of string pool
    uint32_t    entriesOffset;      // offset into this chunk of array of dyld_cache_local_symbols_entry
    uint32_t    entriesCount;       // number of elements in dyld_cache_local_symbols_entry array
};

struct dyld_cache_local_symbols_entry
{
    uint32_t    dylibOffset;        // offset in cache file of start of dylib
    uint32_t    nlistStartIndex;    // start index of locals for this dylib
    uint32_t    nlistCount;         // number of local symbols for this dylib
};

struct dyld_cache_local_symbols_entry_64
{
    uint64_t    dylibOffset;        // offset in cache buffer of start of dylib
    uint32_t    nlistStartIndex;    // start index of locals for this dylib
    uint32_t    nlistCount;         // number of local symbols for this dylib
};


struct dyld_cache_header
{
    char        magic[16];              // e.g. "dyld_v0    i386"
    uint32_t    mappingOffset;          // file offset to first dyld_cache_mapping_info
    uint32_t    mappingCount;           // number of dyld_cache_mapping_info entries
    uint32_t    imagesOffsetOld;        // UNUSED: moved to imagesOffset to prevent older dsc_extarctors from crashing
    uint32_t    imagesCountOld;         // UNUSED: moved to imagesCount to prevent older dsc_extarctors from crashing
    uint64_t    dyldBaseAddress;        // base address of dyld when cache was built
    uint64_t    codeSignatureOffset;    // file offset of code signature blob
    uint64_t    codeSignatureSize;      // size of code signature blob (zero means to end of file)
    uint64_t    slideInfoOffsetUnused;  // unused.  Used to be file offset of kernel slid info
    uint64_t    slideInfoSizeUnused;    // unused.  Used to be size of kernel slid info
    uint64_t    localSymbolsOffset;     // file offset of where local symbols are stored
    uint64_t    localSymbolsSize;       // size of local symbols information
    uint8_t     uuid[16];               // unique value for each shared cache file
    uint64_t    cacheType;              // 0 for development, 1 for production, 2 for multi-cache
    uint32_t    branchPoolsOffset;      // file offset to table of uint64_t pool addresses
    uint32_t    branchPoolsCount;       // number of uint64_t entries
    uint64_t    dyldInCacheMH;          // (unslid) address of mach_header of dyld in cache
    uint64_t    dyldInCacheEntry;       // (unslid) address of entry point (_dyld_start) of dyld in cache
    uint64_t    imagesTextOffset;       // file offset to first dyld_cache_image_text_info
    uint64_t    imagesTextCount;        // number of dyld_cache_image_text_info entries
    uint64_t    patchInfoAddr;          // (unslid) address of dyld_cache_patch_info
    uint64_t    patchInfoSize;          // Size of all of the patch information pointed to via the dyld_cache_patch_info
    uint64_t    otherImageGroupAddrUnused;    // unused
    uint64_t    otherImageGroupSizeUnused;    // unused
    uint64_t    progClosuresAddr;       // (unslid) address of list of program launch closures
    uint64_t    progClosuresSize;       // size of list of program launch closures
    uint64_t    progClosuresTrieAddr;   // (unslid) address of trie of indexes into program launch closures
    uint64_t    progClosuresTrieSize;   // size of trie of indexes into program launch closures
    uint32_t    platform;               // platform number (macOS=1, etc)
    uint32_t    formatVersion          : 8,  // dyld3::closure::kFormatVersion
    dylibsExpectedOnDisk   : 1,  // dyld should expect the dylib exists on disk and to compare inode/mtime to see if cache is valid
    simulator              : 1,  // for simulator of specified platform
    locallyBuiltCache      : 1,  // 0 for B&I built cache, 1 for locally built cache
    builtFromChainedFixups : 1,  // some dylib in cache was built using chained fixups, so patch tables must be used for overrides
    newFormatTLVs          : 1,  // TLVs have been set by cache builder as new format (not needing runtime side table)
    padding                : 19; // TBD
    uint64_t    sharedRegionStart;      // base load address of cache if not slid
    uint64_t    sharedRegionSize;       // overall size required to map the cache and all subCaches, if any
    uint64_t    maxSlide;               // runtime slide of cache can be between zero and this value
    uint64_t    dylibsImageArrayAddr;   // (unslid) address of ImageArray for dylibs in this cache
    uint64_t    dylibsImageArraySize;   // size of ImageArray for dylibs in this cache
    uint64_t    dylibsTrieAddr;         // (unslid) address of trie of indexes of all cached dylibs
    uint64_t    dylibsTrieSize;         // size of trie of cached dylib paths
    uint64_t    otherImageArrayAddr;    // (unslid) address of ImageArray for dylibs and bundles with dlopen closures
    uint64_t    otherImageArraySize;    // size of ImageArray for dylibs and bundles with dlopen closures
    uint64_t    otherTrieAddr;          // (unslid) address of trie of indexes of all dylibs and bundles with dlopen closures
    uint64_t    otherTrieSize;          // size of trie of dylibs and bundles with dlopen closures
    uint32_t    mappingWithSlideOffset; // file offset to first dyld_cache_mapping_and_slide_info
    uint32_t    mappingWithSlideCount;  // number of dyld_cache_mapping_and_slide_info entries
    uint64_t    dylibsPBLStateArrayAddrUnused;    // unused
    uint64_t    dylibsPBLSetAddr;           // (unslid) address of PrebuiltLoaderSet of all cached dylibs
    uint64_t    programsPBLSetPoolAddr;     // (unslid) address of pool of PrebuiltLoaderSet for each program
    uint64_t    programsPBLSetPoolSize;     // size of pool of PrebuiltLoaderSet for each program
    uint64_t    programTrieAddr;            // (unslid) address of trie mapping program path to PrebuiltLoaderSet
    uint32_t    programTrieSize;
    uint32_t    osVersion;                  // OS Version of dylibs in this cache for the main platform
    uint32_t    altPlatform;                // e.g. iOSMac on macOS
    uint32_t    altOsVersion;               // e.g. 14.0 for iOSMac
    uint64_t    swiftOptsOffset;        // VM offset from cache_header* to Swift optimizations header
    uint64_t    swiftOptsSize;          // size of Swift optimizations header
    uint32_t    subCacheArrayOffset;    // file offset to first dyld_subcache_entry
    uint32_t    subCacheArrayCount;     // number of subCache entries
    uint8_t     symbolFileUUID[16];     // unique value for the shared cache file containing unmapped local symbols
    uint64_t    rosettaReadOnlyAddr;    // (unslid) address of the start of where Rosetta can add read-only/executable data
    uint64_t    rosettaReadOnlySize;    // maximum size of the Rosetta read-only/executable region
    uint64_t    rosettaReadWriteAddr;   // (unslid) address of the start of where Rosetta can add read-write data
    uint64_t    rosettaReadWriteSize;   // maximum size of the Rosetta read-write region
    uint32_t    imagesOffset;           // file offset to first dyld_cache_image_info
    uint32_t    imagesCount;            // number of dyld_cache_image_info entries
    uint32_t    cacheSubType;           // 0 for development, 1 for production, when cacheType is multi-cache(2)
    uint64_t    objcOptsOffset;         // VM offset from cache_header* to ObjC optimizations header
    uint64_t    objcOptsSize;           // size of ObjC optimizations header
    uint64_t    cacheAtlasOffset;       // VM offset from cache_header* to embedded cache atlas for process introspection
    uint64_t    cacheAtlasSize;         // size of embedded cache atlas
    uint64_t    dynamicDataOffset;      // VM offset from cache_header* to the location of dyld_cache_dynamic_data_header
    uint64_t    dynamicDataMaxSize;     // maximum size of space reserved from dynamic data
    uint32_t    tproMappingsOffset;     // file offset to first dyld_cache_tpro_mapping_info
    uint32_t    tproMappingsCount;      // number of dyld_cache_tpro_mapping_info entries
    uint64_t    functionVariantInfoAddr;// (unslid) address of dyld_cache_function_variant_info
    uint64_t    functionVariantInfoSize;// Size of all of the variant information pointed to via the dyld_cache_function_variant_info
    uint64_t    prewarmingDataOffset;   // file offset to dyld_prewarming_header
    uint64_t    prewarmingDataSize;     // byte size of prewarming data
};



static bool _has_dsc_symbols_file(const char** path) {
    const char* p = dyld_shared_cache_file_path();
    char buffer[1024] = {};
    snprintf(buffer, 1024, "%s.symbols", p);
    if (access(p, F_OK) != 0) {
        if (path) {
            *path = NULL;
        }
        return false;
    }
    if (path) {
        *path = strdup(buffer);
    }
    return true;
}

static const uint8_t* getLinkEditContent(struct LayoutInfo* info, uint32_t fileOffset) {
    uint32_t offsetInLinkedit   = fileOffset - info->linkeditFileOffset;
    uintptr_t linkeditStartAddr = info->linkeditUnslidVMAddr + info->slide;
    return (uint8_t*)(linkeditStartAddr + offsetInLinkedit);
}

static void mh_get_LinkEditLoadCommands(struct mach_header_64* header, struct LinkEditInfo* result) {
    result->dyldInfo       = NULL;
    result->exportsTrie    = NULL;
    result->chainedFixups  = NULL;
    result->symTab         = NULL;
    result->dynSymTab      = NULL;
    result->splitSegInfo   = NULL;
    result->functionStarts = NULL;
    result->dataInCode     = NULL;
    result->codeSig        = NULL;
    __block bool hasUUID    = false;
    __block bool hasMinVersion = false;
    __block bool hasEncrypt = false;
    mh_for_each_lc(header, ^(struct load_command *cmd, bool *stop) {
        
        switch ( cmd->cmd ) {
            case LC_DYLD_INFO:
            case LC_DYLD_INFO_ONLY:
                if ( cmd->cmdsize != sizeof(struct dyld_info_command) )
                    printf("LC_DYLD_INFO load command size wrong");
                else if ( result->dyldInfo != NULL )
                    printf("multiple LC_DYLD_INFO load commands");
                result->dyldInfo = (struct dyld_info_command*)cmd;
                break;
            case LC_DYLD_EXPORTS_TRIE:
                if ( cmd->cmdsize != sizeof(struct linkedit_data_command) )
                    printf("LC_DYLD_EXPORTS_TRIE load command size wrong");
                else if ( result->exportsTrie != NULL )
                    printf("multiple LC_DYLD_EXPORTS_TRIE load commands");
                result->exportsTrie = (struct linkedit_data_command*)cmd;
                break;
            case LC_DYLD_CHAINED_FIXUPS:
                if ( cmd->cmdsize != sizeof(struct linkedit_data_command) )
                    printf("LC_DYLD_CHAINED_FIXUPS load command size wrong");
                else if ( result->chainedFixups != NULL )
                    printf("multiple LC_DYLD_CHAINED_FIXUPS load commands");
                result->chainedFixups = (struct linkedit_data_command*)cmd;
                break;
            case LC_SYMTAB:
                if ( cmd->cmdsize != sizeof(struct symtab_command) )
                    printf("LC_SYMTAB load command size wrong");
                else if ( result->symTab != NULL )
                    printf("multiple LC_SYMTAB load commands");
                result->symTab = (struct symtab_command*)cmd;
                break;
            case LC_DYSYMTAB:
                if ( cmd->cmdsize != sizeof(struct dysymtab_command) )
                    printf("LC_DYSYMTAB load command size wrong");
                else if ( result->dynSymTab != NULL )
                    printf("multiple LC_DYSYMTAB load commands");
                result->dynSymTab = (struct dysymtab_command*)cmd;
                break;
            case LC_SEGMENT_SPLIT_INFO:
                if ( cmd->cmdsize != sizeof(struct linkedit_data_command) )
                    printf("LC_SEGMENT_SPLIT_INFO load command size wrong");
                else if ( result->splitSegInfo != NULL )
                    printf("multiple LC_SEGMENT_SPLIT_INFO load commands");
                result->splitSegInfo = (struct linkedit_data_command*)cmd;
                break;
            case LC_FUNCTION_STARTS:
                if ( cmd->cmdsize != sizeof(struct linkedit_data_command) )
                    printf("LC_FUNCTION_STARTS load command size wrong");
                else if ( result->functionStarts != NULL )
                    printf("multiple LC_FUNCTION_STARTS load commands");
                result->functionStarts = (struct linkedit_data_command*)cmd;
                break;
            case LC_DATA_IN_CODE:
                if ( cmd->cmdsize != sizeof(struct linkedit_data_command) )
                    printf("LC_DATA_IN_CODE load command size wrong");
                else if ( result->dataInCode != NULL )
                    printf("multiple LC_DATA_IN_CODE load commands");
                result->dataInCode = (struct linkedit_data_command*)cmd;
                break;
            case LC_CODE_SIGNATURE:
                if ( cmd->cmdsize != sizeof(struct linkedit_data_command) )
                    printf("LC_CODE_SIGNATURE load command size wrong");
                else if ( result->codeSig != NULL )
                    printf("multiple LC_CODE_SIGNATURE load commands");
                result->codeSig = (struct linkedit_data_command*)cmd;
                break;
            case LC_UUID:
                if ( cmd->cmdsize != sizeof(struct uuid_command) )
                    printf("LC_UUID load command size wrong");
                else if ( hasUUID )
                    printf("multiple LC_UUID load commands");
                hasUUID = true;
                break;
            case LC_VERSION_MIN_IPHONEOS:
            case LC_VERSION_MIN_MACOSX:
            case LC_VERSION_MIN_TVOS:
            case LC_VERSION_MIN_WATCHOS:
                if ( cmd->cmdsize != sizeof(struct version_min_command) )
                    printf("LC_VERSION_* load command size wrong");
                else if ( hasMinVersion )
                    printf("multiple LC_VERSION_MIN_* load commands");
                hasMinVersion = true;
                break;
            case LC_BUILD_VERSION:
                if ( cmd->cmdsize != (sizeof(struct build_version_command) + ((struct build_version_command*)cmd)->ntools * sizeof(struct build_tool_version)) )
                    printf("LC_BUILD_VERSION load command size wrong");
                break;
            case LC_ENCRYPTION_INFO:
                if ( cmd->cmdsize != sizeof(struct encryption_info_command) )
                    printf("LC_ENCRYPTION_INFO load command size wrong");
                else if ( hasEncrypt )
                    printf("multiple LC_ENCRYPTION_INFO load commands");
                hasEncrypt = true;
                break;
            case LC_ENCRYPTION_INFO_64:
                if ( cmd->cmdsize != sizeof(struct encryption_info_command_64) )
                    printf("LC_ENCRYPTION_INFO_64 load command size wrong");
                else if ( hasEncrypt )
                    printf("multiple LC_ENCRYPTION_INFO_64 load commands");
                hasEncrypt = true;
                break;
        }
    });
    
    __block int seg_index = 0;
    mh_for_each_lc(header, ^(struct load_command *cmd, bool *stop) {
        if (cmd->cmd == LC_SEGMENT_64) {
            struct segment_command_64 *segment = (struct segment_command_64*)cmd;
            if (strcmp(segment->segname, SEG_TEXT) == 0) {
                result->layout.textUnslidVMAddr = segment->vmaddr;
                result->layout.slide = (uintptr_t)header - segment->vmaddr;
            } else if (strcmp(segment->segname, SEG_LINKEDIT) == 0) {
                result->layout.linkeditUnslidVMAddr = (uintptr_t)segment->vmaddr;
                result->layout.linkeditFileOffset   = (uint32_t)segment->fileoff;
                result->layout.linkeditFileSize     = (uint32_t)segment->filesize;
                result->layout.linkeditSegIndex     = seg_index;
            }
            
            seg_index++;
        }
    });
}

#pragma mark - public

void mh_for_each_lc(struct mach_header_64* header, void (^callback)(struct load_command* cmd, bool* stop))
{
    bool stop = false;
    struct load_command* startCmds = NULL;
    if ( header->magic == MH_MAGIC_64 )
        startCmds = (struct load_command*)((char *)header + sizeof(struct mach_header_64));
    else if ( header->magic == MH_MAGIC )
        startCmds = (struct load_command*)((char *)header + sizeof(struct mach_header));
    else {
        //        const uint32_t* h = (uint32_t*)this;
        //        printf("file does not start with MH_MAGIC[_64]: 0x%08X 0x%08X", h[0], h [1]);
        return;  // not a mach-o file
    }
    if ( header->filetype > 12 ) {
        //        printf("unknown mach-o filetype (%u)", this->filetype);
        return;
    }
    struct load_command* cmdsEnd  = (struct load_command*)((char*)startCmds + header->sizeofcmds);
    struct load_command* cmdsLast = (struct load_command*)((char*)startCmds + header->sizeofcmds - sizeof(struct load_command));
    struct load_command*       cmd      = startCmds;
    for (uint32_t i = 0; i < header->ncmds; ++i) {
        if ( cmd > cmdsLast ) {
            //            printf("malformed load command #%u of %u at %p with mh=%p, extends past sizeofcmds", i, this->ncmds, cmd, this);
            return;
        }
        uint32_t cmdsize = cmd->cmdsize;
        if ( cmdsize < 8 ) {
            //            printf("malformed load command #%u of %u at %p with mh=%p, size (0x%X) too small", i, this->ncmds, cmd, this, cmd->cmdsize);
            return;
        }
        if ( (cmdsize % 4) != 0 ) {
            // FIXME: on 64-bit mach-o, should be 8-byte aligned, (might reveal bin-compat issues)
            //            printf("malformed load command #%u of %u at %p with mh=%p, size (0x%X) not multiple of 4", i, this->ncmds, cmd, this, cmd->cmdsize);
            return;
        }
        struct load_command* nextCmd = (struct load_command*)((char *)cmd + cmdsize);
        if ( (nextCmd > cmdsEnd) || (nextCmd < startCmds) ) {
            //            printf("malformed load command #%u of %u at %p with mh=%p, size (0x%X) is too large, load commands end at %p", i, this->ncmds, cmd, this, cmd->cmdsize, cmdsEnd);
            return;
        }
        callback(cmd, &stop);
        if ( stop )
            return;
        cmd = nextCmd;
    }
}

uintptr_t mh_get_slide(struct mach_header_64* header) {
    __block intptr_t slide = 0;
    mh_for_each_lc(header, ^(struct load_command *cmd, bool *stop) {
        if ( cmd->cmd == LC_SEGMENT_64 ) {
            struct segment_command_64* seg = (struct segment_command_64*)cmd;
            if ( strcmp(seg->segname, SEG_TEXT) == 0 ) {
                slide = (uintptr_t)(((uint64_t)header) - seg->vmaddr);
                *stop = true;
            }
        }
        else if ( cmd->cmd == LC_SEGMENT ) {
            struct segment_command* seg = (struct segment_command*)cmd;
            if ( strcmp(seg->segname, SEG_TEXT) == 0 ) {
                slide = (uintptr_t)(((uint64_t)header) - seg->vmaddr);
                *stop = true;
            }
        }
    });
    return slide;
}

const char* mh_get_get_name(struct mach_header_64* header) {
    __block char* name = 0;
    mh_for_each_lc(header, ^(struct load_command *cmd, bool *stop) {
        if ( cmd->cmd == LC_ID_DYLIB ) {
            struct dylib_command* dcmd = (struct dylib_command*)cmd;
            name = (char*)((uintptr_t)dcmd + dcmd->dylib.name.offset);
            *stop = true;
        }
    });
    return name;
}

void mh_for_each_symbol(struct mach_header_64*header,  void (^callback)(const char* symbolName, uint64_t n_value, uint8_t n_type, uint8_t n_sect, uint16_t n_desc, bool* stop)) {
    extern const void* _dyld_get_shared_cache_range(size_t* length);
    struct LinkEditInfo leInfo = {0};
    mh_get_LinkEditLoadCommands(header, &leInfo);
    
    uintptr_t mh_slide = mh_get_slide(header);
    if ( leInfo.symTab != NULL ) {
        uint32_t localsStartIndex = 0;
        uint32_t localsCount      = leInfo.symTab->nsyms;
        if (leInfo.dynSymTab != NULL) {
            localsStartIndex = leInfo.dynSymTab->ilocalsym;
            localsCount      = leInfo.dynSymTab->nlocalsym;
        }
        uint32_t               maxStringOffset  = leInfo.symTab->strsize;
        const char*            stringPool       =             (char*)getLinkEditContent(&leInfo.layout, leInfo.symTab->stroff);
        const struct nlist*    symbols          = (struct nlist*)   (getLinkEditContent(&leInfo.layout, leInfo.symTab->symoff));
        struct nlist_64* symbols64        = (struct nlist_64*)symbols;
        bool                   stop             = false;
        
        // special logic here for iOS. F'ers strip the symbols out and put them in a separate file
        // we'll consult this file if we can find it as we'll get more info out of it
        // only relevant to the shared cache libs
        const char *dsc_symbols_path = NULL;
        if ((header->flags & MH_DYLIB_IN_CACHE) && _has_dsc_symbols_file(&dsc_symbols_path)) {
            int fd = open(dsc_symbols_path, O_RDONLY);
            if (fd) {
                size_t sz = 0;
                struct dyld_cache_header *dsc_header = (void*)_dyld_get_shared_cache_range(&sz);
                struct dyld_cache_header symbols_header = {0};
                lseek(fd, 0, SEEK_SET);
                read(fd, &symbols_header, sizeof(symbols_header));
                
                if (symbols_header.localSymbolsOffset) {
                    lseek(fd, symbols_header.localSymbolsOffset, SEEK_SET);
                    struct dyld_cache_local_symbols_info local_symbols = {0};
                    
                    read(fd, &local_symbols, sizeof(struct dyld_cache_local_symbols_info));
                    
                    struct dyld_cache_local_symbols_entry_64 *entries = calloc(local_symbols.entriesCount, sizeof(struct dyld_cache_local_symbols_entry_64));
                    
                    lseek(fd, local_symbols.entriesOffset + symbols_header.localSymbolsOffset, SEEK_SET);
                    read(fd, entries, sizeof(struct dyld_cache_local_symbols_entry_64) * local_symbols.entriesCount);
                    
                    
                    for (int i = 0; i < local_symbols.entriesCount; i++) {
                        struct dyld_cache_local_symbols_entry_64 *entry = &entries[i];
                        if ((uintptr_t)dsc_header + entry->dylibOffset == (uintptr_t)header) {
                            
                            lseek(fd, symbols_header.localSymbolsOffset + local_symbols.nlistOffset + (sizeof(struct nlist_64) * entry->nlistStartIndex), SEEK_SET);
                            
                            struct nlist_64 *nlists = calloc(entry->nlistCount, sizeof(struct nlist_64));
                            read(fd, nlists, sizeof(struct nlist_64) * entry->nlistCount);
                            
                            
                            for (int k = 0; k < entry->nlistCount; k++) {
                                struct nlist_64* sym = &nlists[k];
                                lseek(fd, symbols_header.localSymbolsOffset + local_symbols.stringsOffset + sym->n_un.n_strx, SEEK_SET);
                                char symbolname[400];
                                read(fd, &symbolname, 400);
                                callback(symbolname, sym->n_value + mh_slide, sym->n_type, sym->n_sect, sym->n_desc, &stop);
                                if (stop) {
                                    break;
                                }
                            }
                            free(nlists);
                            break;
                        }
                    }
                    
                    free(entries);
                    free((void*)dsc_symbols_path);
                    if (fd) {
                        close(fd);
                    }
                    return;
                }
                free((void*)dsc_symbols_path);
            }
        }
        
        for (uint32_t i=0; (i < localsCount) && !stop; ++i) {
            struct nlist_64* sym = &symbols64[localsStartIndex+i];
            if ( sym->n_un.n_strx > maxStringOffset ) {
                continue;
            }
            callback(&stringPool[sym->n_un.n_strx], sym->n_value + mh_slide, sym->n_type, sym->n_sect, sym->n_desc, &stop);
            if (stop) {
                break;
            }
        }
    }
}

source_version_t mh_get_source_version(struct mach_header_64* header) {
    
    __block source_version_t v = {0};
    mh_for_each_lc(header, ^(struct load_command *cmd, bool *stop) {
        if (cmd->cmd == LC_SOURCE_VERSION) {
            struct source_version_command* source = (void*)cmd;
            memcpy(&v, &source->version, sizeof(uint64_t));
            *stop = true;
        }
    });
    return v;
}

size_t mh_get_size(struct mach_header_64* header) {
    __block size_t size = 0;
    mh_for_each_lc(header, ^(struct load_command *cmd, bool *stop) {
        if ( cmd->cmd == LC_SEGMENT_64 ) {
            struct segment_command_64* seg = (struct segment_command_64*)cmd;
            size += seg->vmsize;
        }
    });
    
    return size;
}

void mh_remove_lc(struct mach_header_64* header, void (^callback)(struct load_command* cmd, bool *remove, bool * stop))
{
    bool stop = false;
    struct load_command* startCmds = NULL;
    if ( header->magic == MH_MAGIC_64 )
        startCmds = (struct load_command*)((char *)header + sizeof(struct mach_header_64));
    else if ( header->magic == MH_MAGIC )
        startCmds = (struct load_command*)((char *)header + sizeof(struct mach_header));
    //    else if ( hasMachOBigEndianMagic() )
    //        return;  // can't process big endian mach-o
    else {
//        const uint32_t* h = (uint32_t*)header;
        //        diag.error("file does not start with MH_MAGIC[_64]: 0x%08X 0x%08X", h[0], h [1]);
        return;  // not a mach-o file
    }
    struct load_command* const cmdsEnd = (struct load_command*)((char*)startCmds + header->sizeofcmds);
    struct load_command* cmd = (struct load_command*)startCmds;
    const uint32_t origNcmds = header->ncmds;
    unsigned bytesRemaining = header->sizeofcmds;
    for (uint32_t i = 0; i < origNcmds; ++i) {
        bool remove = false;
        struct load_command* nextCmd = (struct load_command*)((char *)cmd + cmd->cmdsize);
        if ( cmd->cmdsize < 8 ) {
            //            diag.error("malformed load command #%d of %d at %p with mh=%p, size (0x%X) too small", i, this->ncmds, cmd, this, cmd->cmdsize);
            return;
        }
        if ( (nextCmd > cmdsEnd) || (nextCmd < startCmds) ) {
            //            diag.error("malformed load command #%d of %d at %p with mh=%p, size (0x%X) is too large, load commands end at %p", i, this->ncmds, cmd, this, cmd->cmdsize, cmdsEnd);
            return;
        }
        callback(cmd, &remove, &stop);
        if ( remove ) {
            header->sizeofcmds -= cmd->cmdsize;
            memmove((void*)cmd, (void*)nextCmd, bytesRemaining);
            header->ncmds--;
        } else {
            bytesRemaining -= cmd->cmdsize;
            cmd = nextCmd;
        }
        if ( stop )
            break;
    }
    if ( cmd ) {
        bzero(cmd, bytesRemaining);
    }
}

#pragma mark - pid stuff -
int kqueue(void);


struct kevent_qos_s {
    uint64_t        ident;          /* identifier for this event */
    int16_t         filter;         /* filter for event */
    uint16_t        flags;          /* general flags */
    int32_t         qos;            /* quality of service */
    uint64_t        udata;          /* opaque user data identifier */
    uint32_t        fflags;         /* filter-specific flags */
    uint32_t        xflags;         /* extra filter-specific flags */
    int64_t         data;           /* filter-specific data */
    uint64_t        ext[4];         /* filter-specific extensions */
};
int kevent(int kq, const struct kevent *changelist, int nchanges,  struct kevent *eventlist, int nevents, const struct timespec *timeout);
int kevent64(int kq, const struct kevent64_s *changelist, int nchanges, struct kevent64_s *eventlist, int nevents, unsigned int flags, const struct timespec *timeout);

int kevent_qos(int kq, const struct kevent_qos_s *changelist, int nchanges, struct kevent_qos_s *eventlist, int nevents, void *data_out, size_t *data_available, unsigned int flags);

typedef uint64_t kqueue_id_t;

int kevent_id(kqueue_id_t id, const struct kevent_qos_s *changelist, int nchanges, struct kevent_qos_s *eventlist, int nevents, void *data_out, size_t *data_available, unsigned int flags);

extern int proc_name(int pid, void * buffer, uint32_t buffersize);
extern int proc_listpids(uint32_t type, uint32_t typeinfo, void *buffer, int buffersize);
extern int proc_pidpath(int pid, void * buffer, uint32_t  buffersize);
extern int proc_list_uptrs(pid_t pid, uint64_t *buffer, uint32_t buffersize);
extern int proc_list_dynkqueueids(int pid, kqueue_id_t *buf, uint32_t bufsz);
extern int proc_piddynkqueueinfo(int pid, int flavor, kqueue_id_t kq_id, void *buffer,
    int buffersize);
extern int proc_pidfdinfo(int pid, int fd, int flavor, void * buffer, int buffersize);


pid_t pid_for_process_name_with_options(const char *procname, ProcNameForPidOptions options) {
    int process_count = proc_listpids(1, 0, NULL, 0) / sizeof(pid_t);
    pid_t matches[20];
    if (process_count < 1) {
        fprintf(stderr, "Only found %d processes running!\n", process_count);
        exit(1);
    }
    
    // Allocate a few extra slots in case new processes are spawned
    int all_pids_size = sizeof(pid_t) * (process_count + 3);
    pid_t *all_pids = (pid_t *)malloc(all_pids_size);
    
    // re-set process_count in case the number of processes changed (got smaller;
    // we won't do bigger)
    process_count =
    proc_listpids(1, 0, all_pids, all_pids_size) / sizeof(pid_t);
    
    pid_t highest_pid = 0;
    int match_count = 0;
    for (int i = 1; i < process_count; i++) {
        char pidpath[PATH_MAX];
        if (options & ProcNameForPidOptionsFullpath) {
            proc_pidpath(all_pids[i], pidpath, PATH_MAX);
        } else {
            proc_name(all_pids[i], pidpath, PATH_MAX);
        }
        
        if (strcmp(procname, pidpath) == 0) {
            if (match_count < 20) {
                matches[match_count] = all_pids[i];
            }
            match_count++;
            if (options & ProcNameForPidOptionsLowestPID) {
                if (all_pids[i] < highest_pid) {
                    highest_pid = all_pids[i];
                }
            } else {
                if (all_pids[i] > highest_pid) {
                    highest_pid = all_pids[i];
                }
            }
        }
    }
    free(all_pids);
    
    if (match_count == 0) {
        fprintf(stderr,"Did not find process '%s'.\n", procname);
        exit(1);
    }
    if (match_count > 1) {
        fprintf(stderr,"Warning:  More than one process '%s'!\n", procname);
        for (uint32_t i = 0; i < match_count && i < 20; i++) {
            fprintf(stderr, "\t\"%s\" %d\n", procname, matches[i]);
            
        }
        if (options & ProcNameForPidOptionsLowestPID) {
            fprintf(stderr,"          selecting lowest-pid, %d\n", highest_pid);
        } else {
            fprintf(stderr,"          selecting highest-pid, %d\n", highest_pid);
        }
    }
    // return most recently created proc
    return highest_pid;
}

pid_t pid_for_process_name(const char *procname) {
    return pid_for_process_name_with_options(procname, 0);
}

pid_t wait_for_process(const char* procname) {
    
    
    // surely we can't have more than 30 of the same name...
    pid_t existing_currently_running_pids[30] = {};
    
    pid_t resolved_pid = 0;
    
    bool has_done_initial = false;
    int match_count = 0;
    do {
        int process_count = proc_listpids(1, 0, NULL, 0) / sizeof(pid_t);
        if (process_count < 1) {
            fprintf(stderr, "Only found %d processes running!\n", process_count);
            exit(1);
        }
        // Allocate a few extra slots in case new processes are spawned
        int all_pids_size = sizeof(pid_t) * (process_count + 3);
        pid_t *all_pids = (pid_t *)calloc(1, all_pids_size);
        // re-set process_count in case the number of processes changed (got smaller;
        // we won't do bigger)
        process_count =
        proc_listpids(1, 0, all_pids, all_pids_size) / sizeof(pid_t);
        for (int i = 0; i < process_count; i++) {
            char pidpath[100];
            proc_name(all_pids[i], pidpath, 100);
            if (strcmp(procname, pidpath) == 0) {
                if (has_done_initial == false) {
                    existing_currently_running_pids[match_count++] = all_pids[i];
                } else {
                    bool foundit = false;
                    for (int z = 0; z < match_count; z++) {
                        if (existing_currently_running_pids[z] == all_pids[i]) {
                            foundit = true;
                            break;
                        }
                    }
                    if (!foundit) {
                        resolved_pid = all_pids[i];
                    }
                    
                    if (resolved_pid) {
                        free(all_pids);
                        return resolved_pid;
                    }
                    
                    if (match_count == 0) {
                        resolved_pid = all_pids[i];
                        free(all_pids);
                        return  resolved_pid;
                    }
                }
            }
            if (resolved_pid) {
                break;
            }
        }
        has_done_initial = true;
        free(all_pids);
        
        if (resolved_pid) {
            return resolved_pid;
        }
        if (has_done_initial) {
            usleep(100);
        }
        
    } while (1);
    
    
    return -1;
}

void process_name_for_pid(pid_t pid, char* buffer, uint32_t sz) {
    if (!buffer || !sz) {
        return;
    }
    buffer[0] = '\0';
    proc_name(pid, buffer, sz);
}

void process_path_for_pid(pid_t pid, char* buffer, uint32_t sz) {
    if (!buffer || !sz) {
        return;
    }
    buffer[0] = '\0';
    proc_pidpath(pid, buffer, sz);
}

#pragma mark - mach -

uint64_t dthread_get_identifier(thread_t thread) {
    struct thread_identifier_info threadInfo = {};
    mach_msg_type_number_t cnt = THREAD_IDENTIFIER_INFO_COUNT;
    kern_return_t kr = thread_info(thread, THREAD_IDENTIFIER_INFO, (thread_info_t)&threadInfo, &cnt);
    return kr ? -1 : threadInfo.thread_id;
}

kern_return_t dtask_get_remote_string(task_t task, vm_address_t remoteCString, CStringCallback callback) {
    char localCString[PATH_MAX];
    vm_size_t sz = PATH_MAX;
    
    
    remoteCString = (vm_address_t)strip_pac((void*)remoteCString);

    if (!remoteCString) {
        log_err("invalid address %p\n", (void*)remoteCString);
        return KERN_INVALID_ADDRESS;
    }
    
    kern_return_t kr = vm_read_overwrite(task, remoteCString, sz, (mach_vm_address_t)localCString, &sz);
    if (kr == KERN_SUCCESS) {
        callback(localCString);
    } else {
        
        kr = vm_read_overwrite(task, (vm_address_t)remoteCString, 64, (mach_vm_address_t)localCString, &sz);
        if (kr == KERN_SUCCESS) {
            callback(localCString);
        } else {
            kr = vm_read_overwrite(task, (vm_address_t)remoteCString, 50, (mach_vm_address_t)localCString, &sz);
            if (kr == KERN_SUCCESS) {
                callback(localCString);
            } else {
                
                pid_t pid;
                pid_for_task(task, &pid);
                char name[200];
                process_name_for_pid(pid, name, 200);
                log_err("%s (%d) %p %s %d \n", name, pid, (void*)remoteCString, mach_error_string(kr), kr);
            }
        }
    }
    
    return kr;
}


kern_return_t dtask_get_dyld_all_image_infos(task_t task, struct dyld_all_image_infos *all_image_infos, mach_vm_size_t *out_sz) {
    task_dyld_info_data_t info = {};
    mach_msg_type_number_t count = TASK_DYLD_INFO_COUNT;
    HANDLE_ERR_RET(task_info(task, TASK_DYLD_INFO, (task_info_t)&info, &count));
    if (info.all_image_info_size > sizeof(struct dyld_all_image_infos)) {
        log_out("dsc header a different size");
    }
    vm_size_t readSize = info.all_image_info_size;
    
    HANDLE_ERR_RET(vm_read_overwrite(task, info.all_image_info_addr, sizeof(struct dyld_all_image_infos), (vm_address_t)all_image_infos, &readSize));
    
    if (out_sz) {
        *out_sz = info.all_image_info_size;
    }
    return KERN_SUCCESS;
}

kern_return_t dtask_iterate_images(task_t task, DyldImageCallback callback) {
    
    struct dyld_all_image_infos all_image_infos = {};
    mach_vm_size_t image_inf_sz = 0;
    HANDLE_ERR_RET(dtask_get_dyld_all_image_infos(task, &all_image_infos, &image_inf_sz));
    if (sizeof(struct dyld_all_image_infos) < image_inf_sz) {
        log_err("dyld_all_image_infos format changed");
    }
    
    size_t imageArraySize = all_image_infos.infoArrayCount * sizeof(struct dyld_image_info);
    struct dyld_image_info *imageArray64 = (struct dyld_image_info *)malloc(imageArraySize);
    vm_size_t readSize = imageArraySize;
    HANDLE_ERR_RET(vm_read_overwrite(task, (mach_vm_address_t)all_image_infos.infoArray, imageArraySize, (vm_address_t)imageArray64, &readSize));
    for (uint32_t i = 0; i < all_image_infos.infoArrayCount; i++) {
        __block bool stop = false;
        struct dyld_image_info *image = &imageArray64[i];
        dtask_get_remote_string(task, (mach_vm_address_t)image->imageFilePath, ^(char *cString) {
            callback(i, all_image_infos.infoArrayCount, (uintptr_t)image->imageLoadAddress, cString, &stop);
        });
        if (stop) {
            break;
        }
    }
    free(imageArray64);
    return KERN_SUCCESS;
}

kern_return_t dtask_iterate_threads(task_t task, ThreadCallback callback) {
    thread_array_t thread_list = NULL;
    mach_msg_type_number_t thread_count;
    bool stop = false;
    HANDLE_ERR_RET(task_threads(task, &thread_list, &thread_count));
    for (uint32_t i = 0; i < thread_count; i++) {
        thread_t thread = thread_list[i];
        if (!stop) {
            callback(i, thread_count, thread, &stop);
        }
        HANDLE_ERR(mach_port_mod_refs(mach_task_self(), thread, MACH_PORT_RIGHT_SEND, -1));
    }
    HANDLE_ERR_RET(vm_deallocate(mach_task_self(), (vm_address_t)thread_list, thread_count * sizeof(thread_act_t)));
    return KERN_SUCCESS;
}

bool dtask_has_pointer_authentication(task_t task) {
    static dispatch_once_t onceToken;
    static bool _is_pac = false;
    __block bool is_pac = false;
    dispatch_once(&onceToken, ^{
        dtask_iterate_images(task, ^(uint32_t index,  uint32_t total, uintptr_t addr, const char *path, bool *stop) {
            
            struct mach_header_64 header;
            vm_size_t sz = sizeof(struct mach_header_64);
            if (vm_read_overwrite(task, addr, sz, (vm_address_t)&header, &sz)) {
                *stop = true;
            }
            
            if (header.filetype == MH_EXECUTE) {
                if (header.cputype == CPU_TYPE_ARM64 && header.cpusubtype & CPU_SUBTYPE_ARM64E) {
                    is_pac = true;
                    *stop = true;
                }
            }
            
        });
        _is_pac = is_pac;
    });
    return _is_pac;
}



const char* dis_get_name_4_unote_kind(DispatchUnoteKind k) {
    switch (k) {
        case DispatchKind_mach_recv_channel: return "mach_recv_channel";
        case DispatchKind_read: return "read";
        case DispatchKind_mach_msg: return "mach_msg";
        case DispatchKind_memorystatus: return "memorystatus";
        case DispatchKind_vnode: return "vnode";
        case DispatchKind_proc: return "proc";
        case DispatchKind_mach_recv: return "mach_recv";
        case DispatchKind_signal: return "signal";
        case DispatchKind_xpcterm: return "xpcterm";
        case DispatchKind_UNKNOWN: return "unknown";
        case DispatchKind_mach_reply: return "mach_reply";
        case DispatchKind_mach_notification: return "mach_notification";
        case DispatchKind_special_mach: return "dispatch_mach";
        case DispatchKind_write: return "dispatch_write";
        case DispatchKind_vfs: return "dispatch_vfs";
        case DispatchKind_sock:  return "dispatch_sock";
    }
    return "bad kind";
}

kern_return_t dtask_iterate_uptrs(task_t task, IterateUptrsCallback callback) {
    
    uint32_t count = 0;
    pid_t pid = 0;
    HANDLE_ERR_RET(pid_for_task(task, &pid));
    count = proc_list_uptrs(pid, NULL, 0);
    if (count == -1) {
        log_err("couldn't resolve uptrs");
        return KERN_INVALID_ARGUMENT;
    }
    if (count == 0) {
        count = 1000;
    }
    uintptr_t *udata_ptrs = calloc(count * 2, sizeof(void*));
    
    count = proc_list_uptrs(pid, (uint64_t *)udata_ptrs, (count * 2) * sizeof(void*));
    if (count == -1) {
        log_warn("couldn't resolve uptrs");
        return KERN_INVALID_ARGUMENT;
    }
    
    for (uint32_t i = 0; i < count; i++) {
        bool stop = false;
        void* ptr = (void*)udata_ptrs[i];
        if (ptr == NULL || ptr == DISPATCH_WLH_ANON || ptr == DISPATCH_WLH_MANAGER) {
            continue;
        }
        
        ptr = strip_pac(ptr);
        dispatch_unote_s unote = {};
        vm_size_t sz = sizeof(dispatch_unote_s);
        if (vm_read_overwrite(task, (mach_vm_address_t)ptr, sz, (vm_address_t)&unote, &sz) != KERN_SUCCESS) {
            continue;
        }
        
        
        
        vm_address_t source_ptr = (vm_address_t)strip_pac((void*)unote._dr.du_type);
        if (!source_ptr) {
            continue;
        }
        struct dispatch_source_type_s sourcetype;
        sz = sizeof(struct dispatch_source_type_s);
        
        if (vm_read_overwrite(task, source_ptr, sz, (vm_address_t)&sourcetype, &sz)) {
            continue;
        }
        
        
        // in order to figure out the types of these things, we are doing an annoying string compare
        // we are doing this because there's a develoepr libdispatch.dylib that don't have pointers that
        // match up (can't do offset comparison to start of dylib) so here's this ugly idea...
        char remote_type[200] = {};
        char *_ptr = remote_type;
        HANDLE_ERR(dtask_get_remote_string(task, (vm_address_t)sourcetype.dst_kind, ^(char *cString) {
            strcpy(_ptr, cString);
        }));
        
        
        DispatchTypes types;
        
        if (!strcmp(remote_type, "mach_recv (channel)")) {
            types.type = DispatchTypeMachRecv;
            types.kind = DispatchKind_mach_recv_channel;
        } else if (!strcmp(remote_type, "read")) {
            types.type = DispatchTypeSource;
            types.kind = DispatchKind_read;
        } else if (!strcmp(remote_type, "write")) {
            types.type = DispatchTypeSource;
            types.kind = DispatchKind_write;
        } else if (!strcmp(remote_type, "vfs")) {
            types.type = DispatchTypeSource;
            types.kind = DispatchKind_vfs;
        } else if (!strcmp(remote_type, "mach_msg"))  {
            types.type = DispatchTypeSource;
            types.kind = DispatchKind_mach_msg;
        } else if (!strcmp(remote_type, "memorystatus")) {
            types.type = DispatchTypeSource;
            types.kind = DispatchKind_memorystatus;
        } else if (!strcmp(remote_type, "vnode")) {
            types.type = DispatchTypeSource;
            types.kind = DispatchKind_vnode;
        } else if (!strcmp(remote_type, "proc")) {
            types.type = DispatchTypeSource;
            types.kind = DispatchKind_proc;
        } else if (strcmp(remote_type, "mach_recv") == 0) {
            types.type = DispatchTypeMachRecv;
            types.kind = DispatchKind_mach_recv;
        } else if (strcmp(remote_type, "signal") == 0) {
            types.type = DispatchTypeSource;
            types.kind = DispatchKind_signal;
        } else if (strcmp(remote_type, "sigterm (xpc)") == 0) {
            types.type = DispatchTypeXPCTerm;
            types.kind = DispatchKind_xpcterm;
        } else if (strcmp(remote_type, "mach_notification") == 0) {
            types.type = DispatchTypeUnoteClass;
            types.kind = DispatchKind_mach_notification;
        } else if (strcmp(remote_type, "mach reply") == 0) {
            types.type = DispatchTypeMachReply;
            types.kind = DispatchKind_mach_reply;
        } else if (strcmp(remote_type, "sock") == 0) {
            types.type = DispatchTypeSource;
            types.kind = DispatchKind_sock;
        } else {
            
            types.type = DispatchTypeUnknown;
            types.kind = DispatchKind_UNKNOWN;
            // we'll try slower methods now for these special types I'm looking for
            char *cls_name = NULL;
            if (sym_get_remote_objc_instance_class(task, (vm_address_t)ptr, &cls_name)) {
                if (strcmp("_OBJC_CLASS_$_OS_dispatch_mach", cls_name) == 0) {
                    types.type = DispatchTypeSpecialMach;
                    types.kind = DispatchKind_special_mach;
                } else {
                    continue;;
                    log_out("unknown type! %p %s", ptr, cls_name);
                }
                
                free(cls_name);
            }
        }
        callback(task, (uintptr_t)ptr, &unote, &types, &stop);
        
        if (stop) {
            break;
        }
    }
    
    free((void*)udata_ptrs);
    return KERN_SUCCESS;
}

kern_return_t dtask_find_mach_ports_for_xpc_service(task_t task, const char* service, mach_port_t *sendp, mach_port_t *recvp) {
    
    kern_return_t kr = KERN_SUCCESS;
    
    dtask_iterate_uptrs(task, ^(task_t task, uintptr_t unote_ptr, dispatch_unote_s * _Nonnull s, DispatchTypes * _Nonnull types, bool * _Nonnull stop) {
        if (types->kind == DispatchKind_mach_recv_channel) {
            struct dispatch_mach_recv_refs_s *dmrr = &s->_dmrr;
            if (dmrr->dmrr_handler_ctxt) {
                struct xpc_connection_internal_s connection = {};
                vm_size_t sz = 0;
                HANDLE_ERR(vm_read_overwrite(task, (vm_address_t)strip_pac(dmrr->dmrr_handler_ctxt), sizeof(connection), (vm_address_t)&connection, &sz));
                
                
                if (!connection.queue) {
                    return;
                }
                
                struct dispatch_queue_internal_s queue = {};
                char servicename[300] = "???";
                char *fuckingblocks = servicename; // can't reference an array in a block : /
                if (connection.queue) {
                    HANDLE_ERR(vm_read_overwrite(task, (vm_address_t)strip_pac(connection.queue), sizeof(queue), (vm_address_t)&queue, &sz));
                    dtask_get_remote_string(task, (vm_address_t)queue.queue_name, ^(char * _Nonnull cString) {
                        strcpy(fuckingblocks, cString);
                    });
                }
                
                if (strcmp(fuckingblocks, servicename) == 0) {
                    if (sendp) {
                        *sendp = connection.sendp;
                    }
                    if (recvp) {
                        *recvp = connection.recvp;
                    }
                }
            }
        }
    });
    
    return kr;
}

kern_return_t dtrask_get_remote_string(task_t task, vm_address_t remoteCString, CStringCallback callback) {
    char localCString[PATH_MAX];
    vm_size_t sz = PATH_MAX;
    
    
    remoteCString = (vm_address_t)strip_pac((void*)remoteCString);

    if (!remoteCString) {
        log_err("invalid address %p\n", (void*)remoteCString);
        return KERN_INVALID_ADDRESS;
    }
    // sometimes the memory just wont return, so go smaller and smaller
    // yes, hacky af
    kern_return_t kr = vm_read_overwrite(task, remoteCString, sz, (mach_vm_address_t)localCString, &sz);
    if (kr == KERN_SUCCESS) {
        callback(localCString);
    } else {
        
        kr = vm_read_overwrite(task, (vm_address_t)remoteCString, 64, (mach_vm_address_t)localCString, &sz);
        if (kr == KERN_SUCCESS) {
            callback(localCString);
        } else {
            kr = vm_read_overwrite(task, (vm_address_t)remoteCString, 50, (mach_vm_address_t)localCString, &sz);
            if (kr == KERN_SUCCESS) {
                callback(localCString);
            } else {
                
                log_err("giving up on trying to read remote string")
            }
        }
    }
    
    return kr;
}

#pragma mark - xpc -



#pragma mark - Symbolication -


// https://github.com/mountainstorm/CoreSymbolication/blob/master/CoreSymbolication/CoreSymbolication.h
struct sCSTypeRef {
    void* csCppData;       // typically retrieved using CSCppSymbol...::data(csData & 0xFFFFFFF8)
    void* csCppObj;        // a pointer to the actual CSCppObject
};
struct sCSRange {
   unsigned long long location;
   unsigned long long length;
};
typedef struct sCSRange CSRange;
typedef struct sCSTypeRef CSTypeRef;
typedef CSTypeRef CSSymbolicatorRef;
typedef CSTypeRef CSSymbolOwnerRef;
typedef CSTypeRef CSSymbolRef;
typedef CSTypeRef CSRegionRef;
typedef CSRegionRef CSSectionRef;
typedef CSRegionRef CSSegmentRef;
#define kCSNow                                0x00000000u
static void* no_op(void) { return NULL; }
static CSSymbolicatorRef (*CSSymbolicatorCreateWithTask)(task_t task) = (void*)no_op;
static CSSymbolRef (*CSSymbolicatorGetSymbolWithAddressAtTime)(CSSymbolicatorRef cs, vm_address_t addr, uint64_t time) = (void*)no_op;;
static const char* (*CSSymbolGetMangledName)(CSSymbolRef sym) = (void*)no_op;;
static CSRange (*CSSymbolGetRange)(CSSymbolRef sym)= (void*)no_op;;
static CSSymbolOwnerRef (*CSSymbolGetSymbolOwner)(CSSymbolRef sym) = (void*)no_op;;
static const char* (*CSSymbolOwnerGetPath)(CSSymbolOwnerRef owner) = (void*)no_op;;
static bool (*CSIsNull)(CSTypeRef cs) = (void*)no_op;;
static void (*CSRelease)(CSTypeRef cs) = (void*)no_op;
static CSSectionRef (*CSSymbolGetSection)(CSSymbolRef sym);
static CSSectionRef (*CSSymbolGetSegment)(CSSymbolRef sym);
static const char* (*CSRegionGetName)(CSRegionRef region);
#define do_bind(PTR_, H_) PTR_ = dlsym(H_, #PTR_); if (PTR_ == NULL) { log_err("couldn't bind %s\n", #PTR_); success = false;}

static bool _cs_find_coresymbolication_functions_if_needed(void) {
    static dispatch_once_t onceToken;
    static  bool success = true;
    dispatch_once(&onceToken, ^{
        
        void *handle = dlopen("/System/Library/PrivateFrameworks/CoreSymbolication.framework/CoreSymbolication", RTLD_NOW);
        if (!handle) {
            log_err("Couldn't find CoreSymbolication\n");
            success = false;
            return;
        }
        
        do_bind(CSSymbolicatorCreateWithTask, handle);
        do_bind(CSSymbolicatorGetSymbolWithAddressAtTime, handle);
        do_bind(CSSymbolGetMangledName, handle);
        do_bind(CSSymbolGetRange, handle);
        do_bind(CSSymbolGetSymbolOwner, handle);
        do_bind(CSSymbolOwnerGetPath, handle);
        do_bind(CSIsNull, handle);
        do_bind(CSRelease, handle);
        do_bind(CSSymbolGetSection, handle);
        do_bind(CSSymbolGetSegment, handle);
        do_bind(CSRegionGetName, handle);
    });
    return success;
}


CSSymbolicatorRef Symbolicator4Task(task_t task) {
    static CSSymbolicatorRef r = {};
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        r = CSSymbolicatorCreateWithTask(task);
    });
    return r;
}

bool sym_get_remote_objc_instance_class(task_t task, vm_address_t remote_addr, char **class_name) {
    uintptr_t isa = 0;
    vm_size_t sz = 0;
    bool is_objc = false;
    if (*class_name) {
        *class_name = NULL;
    }
    
    if (vm_read_overwrite(task, remote_addr, sizeof(uintptr_t), (vm_address_t)&isa, &sz)) {
        return false;
    }
    char *section = NULL;
    if (sym_get_symbol_for_address(task, (uintptr_t)((uintptr_t)strip_pac((void*)isa) & -8UL), NULL, class_name, &section, NULL, NULL, NULL)) {
        
        if (strstr(section, "__objc_data") != 0) {
            is_objc = true;
        }
        free(section);
    }
    return is_objc;
}

bool sym_get_symbol_for_address(task_t task,  uintptr_t remote_addr, const char* _Nullable* _Nullable module, const char *_Nullable * _Nullable symbol, const char*_Nullable* _Nullable section, const char *_Nullable * _Nullable segment ,uintptr_t * _Nullable start_address, size_t * _Nullable sz){
    // A symbol could be stripped or undefined, or we could be searching in a weird section,
    // The ultimate test is to see if there's a valid segment/section if it's passed in
    
    if (!_cs_find_coresymbolication_functions_if_needed()) {
        return false;
    }
    
    if (!remote_addr) {
        return false;
    }
    
    if (module)        { *module = NULL; }
    if (symbol)        { *symbol = NULL; }
    if (segment)       { *segment = NULL; }
    if (section)       { *section = NULL; }
    if (start_address) { *start_address = 0; }
    if (sz)            { *sz = 0; }
    
    CSSymbolicatorRef cs = Symbolicator4Task(task);
    if (CSIsNull(cs)) {
        return false;
    }
    
    CSSymbolRef sref = CSSymbolicatorGetSymbolWithAddressAtTime(cs, remote_addr, kCSNow);
    if (CSIsNull(sref)) {
        return false;
    }
    
    if (symbol) {
        const char *tmp = CSSymbolGetMangledName(sref);
        *symbol = tmp ? strdup(tmp) : strdup("???");
    }
    
    if (module) {
        CSSymbolOwnerRef owner = CSSymbolGetSymbolOwner(sref);
        if (!CSIsNull(owner)) {
            char *tmp = strdup(CSSymbolOwnerGetPath(owner));
            *module = tmp ? strdup(tmp) : strdup("???");
        }
    }
    
    if (section) {
        const char *tmp = CSRegionGetName(CSSymbolGetSection(sref));
        *section = tmp ? strdup(tmp) : strdup("???");
    }
    
    if (segment) {
        const char *tmp = CSRegionGetName(CSSymbolGetSegment(sref));
        *segment = tmp ? strdup(tmp) : strdup("???");
    }

    
    if (start_address) {
        *start_address = CSSymbolGetRange(sref).location;
    }
    
    if (sz) {
        *sz = CSSymbolGetRange(sref).length;
    }
    
    return true;
}

#pragma mark - dsc -

typedef enum sandbox_filter_type {
    SANDBOX_FILTER_NONE,
    SANDBOX_FILTER_PATH,
    SANDBOX_FILTER_GLOBAL_NAME,
    SANDBOX_FILTER_LOCAL_NAME,
    SANDBOX_FILTER_APPLEEVENT_DESTINATION,
    SANDBOX_FILTER_RIGHT_NAME,
    SANDBOX_FILTER_KEXT_BUNDLE_ID,
} sandbox_filter_type;
extern const enum sandbox_filter_type SANDBOX_CHECK_NO_REPORT __attribute__((weak_import));

// want to find more? dsdump /usr/lib/libsandbox.1.dylib -S  | grep \-
static bool sandboxBlocked(pid_t pid, const char* path, const char* kind)
{
    extern int sandbox_check(pid_t pid, const char *operation, enum sandbox_filter_type type, ...);
    sandbox_filter_type filter = (sandbox_filter_type)(SANDBOX_FILTER_PATH | SANDBOX_CHECK_NO_REPORT);
    
    int rc = sandbox_check(pid, kind, filter, path) ;
    return rc;
}

bool sandbox_blocks_mmap(pid_t pid, const char* path)
{
    return sandboxBlocked(pid, path, "file-map-executable");
}

bool sandbox_blocks_open(pid_t pid, const char* path)
{
    return sandboxBlocked(pid, path, "file-read-data");
}

bool sandbox_blocks_stat(pid_t pid, const char* path)
{
    return sandboxBlocked( pid, path, "file-read-metadata");
}

#pragma mark - dsc -

uintptr_t dsc_get_slide(void) {
    static struct dyld_all_image_infos image_infos = {};
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        mach_vm_size_t sz = 0;
        dtask_get_dyld_all_image_infos(mach_task_self(), &image_infos, &sz);
    });
    
    return image_infos.sharedCacheSlide;
}

void dsc_iterate_images(DSCImageCallback callback) {
    
    if (!dyld_shared_cache_file_path || !dyld_shared_cache_for_file || !dyld_shared_cache_for_each_image) {
        log_err("needed dyld functions not resolved")
        return;
    }
    
    uintptr_t slide = dsc_get_slide();
    
    __block struct {
        int count;
        DSCMachOSection sections[800];
    } local_sections;
    __block bool stop = false;
    
    __block int index = 0;
    dyld_shared_cache_for_file(dyld_shared_cache_file_path(), ^(dyld_shared_cache_t cache) {
        
        if (stop) {
            return;
        }
        
        dyld_shared_cache_for_each_image(cache, ^(dyld_image_t image) {
            if (stop) {
                return;
            }
            
            const char *filepath = dyld_image_get_installname(image);
            local_sections.count = 0;
            if (local_sections.count >= 800) {
                log_err("hit max count");
                return;
            }
            dyld_image_for_each_section_info(image, ^(const char *segmentName, const char *sectionName, uint64_t vmAddr, uint64_t vmSize) {
                
                
                
                local_sections.sections[local_sections.count].addr = vmAddr + slide;
                local_sections.sections[local_sections.count].size = vmSize;
                local_sections.sections[local_sections.count].segment = segmentName;
                local_sections.sections[local_sections.count].section = sectionName;
                local_sections.count++;
            });
            
            callback(index++, filepath, (void*)&local_sections, &stop);
        });
        
        
    });
}



__END_DECLS
