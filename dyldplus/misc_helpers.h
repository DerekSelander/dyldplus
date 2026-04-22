//
//  misc.h
//  dynadump
//
//
// This is a hodgepodge of functionality that tries to keep to a minimum C file
// conditionally enable certain functionality by enabling the macros here

// MISC_HELPERS_ALL

#pragma once

#ifdef MISC_HELPERS_ALL

#define MISC_HELPERS_VM 1
#define MISC_HELPERS_TPRO 1
#define MISC_HELPERS_OPCODES 1
#define MISC_HELPERS_BRK 1
#endif

#ifndef misc_h
#define misc_h

#include <stdio.h>
#include <mach/message.h>
#include <mach/mach.h>
#include <assert.h>
#include <mach-o/loader.h>
#include <sys/queue.h>
#include <stdlib.h>
#include <stdbool.h>
#include <dispatch/dispatch.h>


extern bool g_debug;
extern bool g_color;
extern int g_verbose;

#ifndef DEBUG_DIAGNOSE
#define DEBUG_DIAGNOSE()
#endif

#ifndef HANDLE_ERR_RET
#define HANDLE_ERR_RET(X) { kern_return_t ___kr = (X); if (___kr) { log_err( "err: %s\n\t%s:%d %s (%x)\n\n", __FILE__, __PRETTY_FUNCTION__, __LINE__, mach_error_string(___kr), ___kr); DEBUG_DIAGNOSE(); return ___kr;} }
#endif

#ifndef HANDLE_ERR
#define HANDLE_ERR(X) { kern_return_t ___kr = (X); if (___kr) { log_err( "err: %s\n\t%s:%d %s (%x)\n\n", __FILE__, __PRETTY_FUNCTION__, __LINE__, mach_error_string(___kr), ___kr); DEBUG_DIAGNOSE();} }
#endif

#ifndef HANDLE_ERR_RET_FALSE
#define HANDLE_ERR_RET_FALSE(E) {if ((E)) { log_error(" Error: %d, %s \n", (E), mach_error_string((E))); return false;}}
#endif

#define do_copy_n_return(STR) { strcpy(buffer, (STR)); return 0; }
#define append_content(FORMAT, ...) { buff_offset += snprintf(buffer + buff_offset, GOOD_E_NUFF_BUFSIZE - buff_offset, FORMAT, ##__VA_ARGS__); }
#define ARM64_OPCODE_SIZE sizeof(uint32_t)


// stolen from objc4
# if __arm64__
// ARM64 simulators have a larger address space, so use the ARM64e
// scheme even when simulators build for ARM64-not-e.
#   if __has_feature(ptrauth_calls) || defined(TARGET_OS_SIMULATOR)
#     define ISA_MASK        0x007ffffffffffff8ULL
#   else
#     define ISA_MASK        0x0000000ffffffff8ULL
#   endif
# elif __x86_64__
#   define ISA_MASK        0x00007ffffffffff8ULL
# else
#   error unknown architecture for packed isa
# endif


#ifndef log_out
#define log_out(S, ...)   fprintf(stdout, S "\n", ##__VA_ARGS__);
#endif

#ifndef log_outn
#define log_outn(S, ...)   fprintf(stdout, S , ##__VA_ARGS__);
#endif

#ifndef log_error
#define log_error(S, ...)  { fprintf(stderr, "ERR: %s:%5d: ", __FILE__, __LINE__);} fprintf(stderr, S, ##__VA_ARGS__);
#endif

#ifndef log_err
#define log_err(S, ...)  { fprintf(stderr, "ERR: %s:%5d: ", __FILE__, __LINE__);} fprintf(stderr, S "\n", ##__VA_ARGS__);
#endif

#ifndef log_warn
#define log_warn(S, ...)  { fprintf(stderr, "WARN: %s:%5d: " S "\n", __FILE__, __LINE__, ##__VA_ARGS__);}
#endif

#ifndef log_debug
#define log_debug(S, ...) if (g_debug) { fprintf(stderr, "%s:%-4d  " S, __FUNCTION__, __LINE__, ##__VA_ARGS__); }

#endif

/// arm64 debug stuff
#define S_USER                  ((uint32_t)(2u << 1))
#define BCR_ENABLE              ((uint32_t)(1u))
#define SS_ENABLE               ((uint32_t)(1u))
#define BCR_BAS                 ((uint32_t)(15u << 5))

#define DCYAN  (g_color ? "\e[36m" : "")
#define DYELLOW   (g_color ? "\e[33m" : "")
#define DMAGENTA   (g_color ? "\e[95m" : "")
#define DRED   (g_color ? "\e[91m" : "")
#define DPURPLE   (g_color ? "\e[35m" : "")
#define DBLUE   (g_color ? "\e[34m" : "")
#define DGRAY   (g_color ? "\e[90m" : "")
#define DGREEN   (g_color ? "\e[92m" : "")
#define DDARK_GREEN    (g_color ? "\e[32m" : "")
#define DBOLD   (g_color ? "\e[1m" : "")
#define DCYAN_UNDERLINE   (g_color ? "\033[36;1;4m" : "")
#define DPURPLE_BOLD  (g_color ? "\e[35;1m" : "")
#define DCYAN_LIGHT   (g_color ? "\e[96m" : "")
#define DYELLOW_LIGHT (g_color ? "\e[93m" : "")
#define DSTRONG_RED   (g_color ? "\e[31;4m" : "")
#define DLIGHT_BLUE  (g_color ? "\e[94m" : "")
#define DCOLOR_END  (g_color ? "\e[0m" : "")


#if __has_feature(ptrauth_calls)
#define DO_SIGN(X) (void*)__builtin_ptrauth_sign_unauthenticated((void*)strip_pac((X)), ptrauth_key_asia, 0)
#define DO_PROC_SIGN(X) (void*)__builtin_ptrauth_sign_unauthenticated((X), ptrauth_key_asib, 0)
#define DO_STRIP(X) X = (__typeof__((X)))ptrauth_strip((void*)(X), 0);
#define DO_STRIP_OBJC(X)  X = (__bridge id)ptrauth_strip((__bridge void*)(X), 0);
#else // ptrauth_calls
#define DO_SIGN(X) (X)
#define DO_PROC_SIGN(X) (X)
#define DO_STRIP(X) (X)
#define DO_STRIP_OBJC(X)
#endif // ptrauth_calls

__BEGIN_DECLS
_Pragma("clang assume_nonnull begin")

/*********************************************************************/
# pragma mark - dyld declarations -
/*********************************************************************/

typedef struct dyld_shared_cache_s*         dyld_shared_cache_t;
typedef struct dyld_image_s*                dyld_image_t;

// Exists in Mac OS X 10.6 and later
extern __attribute__((weak)) const char* dyld_image_path_containing_address(const void* addr);

// DYLD_MACOS_12_ALIGNED_SPI
extern __attribute__((weak)) void dyld_shared_cache_for_each_image(dyld_shared_cache_t cache, void (^block)(dyld_image_t image));

// Exists in Mac OS X 10.11 and later
extern __attribute__((weak)) const char* dyld_shared_cache_file_path(void);

// DYLD_MACOS_12_ALIGNED_SPI
extern __attribute__((weak)) bool dyld_shared_cache_for_file(const char* filePath, void (^block)(dyld_shared_cache_t cache));

// DYLD_MACOS_12_ALIGNED_SPI
extern __attribute__((weak)) const char* dyld_image_get_installname(dyld_image_t image);

extern __attribute__((weak)) const char* dyld_image_get_file_path(dyld_image_t image);

extern __attribute__((weak)) bool dyld_image_for_each_segment_info(dyld_image_t image, void (^)(const char* segmentName, uint64_t vmAddr, uint64_t vmSize, int perm));


extern __attribute__((weak)) bool dyld_image_content_for_segment(dyld_image_t image, const char* segmentName,
                                      void (^contentReader)(const void* content, uint64_t vmAddr, uint64_t vmSize));


extern  __attribute__((weak)) bool dyld_image_for_each_section_info(dyld_image_t image,
                                             void (^)(const char* segmentName, const char* sectionName, uint64_t vmAddr, uint64_t vmSize));

// Exists in Mac OS X 10.11 and later
extern __attribute__((weak)) const struct mach_header* dyld_image_header_containing_address(const void* addr);

/*********************************************************************/
# pragma mark - struct declarations / globals -
/*********************************************************************/

/// For unwinding stack frames in an exception handler
struct fp_ptr {
    struct fp_ptr *next;
    void* address;
};


#if defined(__arm64__) || defined(__aarch64__)
    #define GET_FRAME_POINTER(fp_ptr) \
        __asm__ volatile ("mov %0, fp" : "=r" (fp_ptr))
#elif defined(__x86_64__)
    #define GET_FRAME_POINTER(fp_ptr) \
        __asm__ volatile ("movq %%rbp, %0" : "=r" (fp_ptr))
#elif defined(__i386__)
    #define GET_FRAME_POINTER(fp_ptr) \
        __asm__ volatile ("movl %%ebp, %0" : "=r" (fp_ptr))
#else
    #error "Unsupported architecture"
#endif

__private_extern__
void* strip_pac(void* addr);

bool is_running_pac(void);

int16_t pac_generate_descriminator(const void *src, unsigned long sz);

__attribute__((always_inline))
uint64_t os_read_sprr(void);

__attribute__((always_inline))
bool os_thread_self_unrestrict_tpro_to_rw(void* header);

__attribute__((always_inline))
bool os_thread_self_enforce_tpro_to_ronly(void* header) ;

#pragma mark - dispatch/kevent

typedef uint32_t dispatch_qos_t;
typedef uint32_t dispatch_priority_t;
typedef uint32_t dispatch_lock;

#ifndef os_atomic
#define os_atomic(type) type _Atomic volatile
#endif

// special constants for dispatch queues
#define DISPATCH_WLH_ANON       ((void*)(~0x3ul))
#define DISPATCH_WLH_MANAGER    ((void*)(~0x7ul))

#define DISPATCH_VTABLE_ENTRY(op) (* const op)
#define DISPATCH_FUNCTION_POINTER
DISPATCH_OPTIONS(dispatch_wakeup_flags, uint32_t,
    // The caller of dx_wakeup owns two internal refcounts on the object being
    // woken up. Two are needed for WLH wakeups where two threads need
    // the object to remain valid in a non-coordinated way
    // - the thread doing the poke for the duration of the poke
    // - drainers for the duration of their drain
    DISPATCH_WAKEUP_CONSUME_2               = 0x00000001,

    // Some change to the object needs to be published to drainers.
    // If the drainer isn't the same thread, some scheme such as the dispatch
    // queue DIRTY bit must be used and a release barrier likely has to be
    // involved before dx_wakeup returns
    DISPATCH_WAKEUP_MAKE_DIRTY              = 0x00000002,

    // This wakeup is made by a sync owner that still holds the drain lock
    DISPATCH_WAKEUP_BARRIER_COMPLETE        = 0x00000004,

    // This wakeup is caused by a dispatch_block_wait()
    DISPATCH_WAKEUP_BLOCK_WAIT              = 0x00000008,

    // This wakeup may cause the source to leave its DSF_NEEDS_EVENT state
    DISPATCH_WAKEUP_EVENT                   = 0x00000010,

    // This wakeup is allowed to clear the ACTIVATING state of the object
    DISPATCH_WAKEUP_CLEAR_ACTIVATING        = 0x00000020,
);

DISPATCH_OPTIONS(dispatch_queue_flags, uint32_t,
    DQF_NONE                = 0x00000000,
    DQF_AUTORELEASE_ALWAYS  = 0x00010000,
    DQF_AUTORELEASE_NEVER   = 0x00020000,
#define _DQF_AUTORELEASE_MASK 0x00030000
    DQF_THREAD_BOUND        = 0x00040000, // queue is bound to a thread
    DQF_BARRIER_BIT         = 0x00080000, // queue is a barrier on its target
    DQF_TARGETED            = 0x00100000, // queue is targeted by another object
    DQF_LABEL_NEEDS_FREE    = 0x00200000, // queue label was strdup()ed
    DQF_MUTABLE             = 0x00400000,
    DQF_RELEASED            = 0x00800000, // xref_cnt == -1

    //
    // Only applies to sources
    //
    // @const DSF_STRICT
    // Semantics of the source are strict (implies DQF_MUTABLE being unset):
    // - handlers can't be changed past activation
    // - EV_VANISHED causes a hard failure
    // - source can't change WLH
    //
    // @const DSF_WLH_CHANGED
    // The wlh for the source changed (due to retarget past activation).
    // Only used for debugging and diagnostics purposes.
    //
    // @const DSF_CANCELED
    // Explicit cancelation has been requested.
    //
    // @const DSF_CANCEL_WAITER
    // At least one caller of dispatch_source_cancel_and_wait() is waiting on
    // the cancelation to finish. DSF_CANCELED must be set if this bit is set.
    //
    // @const DSF_NEEDS_EVENT
    // The source has started to delete its unotes due to cancelation, but
    // couldn't finish its unregistration and is waiting for some asynchronous
    // events to fire to be able to.
    //
    // This flag prevents spurious wakeups when the source state machine
    // requires specific events to make progress. Events that are likely
    // to unblock a source state machine pass DISPATCH_WAKEUP_EVENT
    // which neuters the effect of DSF_NEEDS_EVENT.
    //
    // @const DSF_DELETED
    // The source can now only be used as a queue and is not allowed to register
    // any new unote anymore. All the previously registered unotes are inactive
    // and their knote is gone. However, these previously registered unotes may
    // still be in the process of delivering their last event.
    //
    // Sources have an internal refcount taken always while they use eventing
    // subsystems which is consumed when this bit is set.
    //
    DSF_STRICT              = 0x04000000,
    DSF_WLH_CHANGED         = 0x08000000,
    DSF_CANCELED            = 0x10000000,
    DSF_CANCEL_WAITER       = 0x20000000,
    DSF_NEEDS_EVENT         = 0x40000000,
    DSF_DELETED             = 0x80000000,

#define DQF_FLAGS_MASK        ((dispatch_queue_flags_t)0xffff0000)
#define DQF_WIDTH_MASK        ((dispatch_queue_flags_t)0x0000ffff)
#define DQF_WIDTH(n)          ((dispatch_queue_flags_t)(uint16_t)(n))
);

DISPATCH_ENUM(dispatch_unote_action, uint8_t,
    DISPATCH_UNOTE_ACTION_PASS_DATA,        // pass ke->data
    DISPATCH_UNOTE_ACTION_PASS_FFLAGS,      // pass ke->fflags
    DISPATCH_UNOTE_ACTION_SOURCE_OR_FFLAGS, // ds_pending_data |= ke->fflags
    DISPATCH_UNOTE_ACTION_SOURCE_SET_DATA,  // ds_pending_data = ~ke->data
    DISPATCH_UNOTE_ACTION_SOURCE_ADD_DATA,  // ds_pending_data += ke->data
    DISPATCH_UNOTE_ACTION_SOURCE_TIMER,     // timer
);
typedef uint32_t dispatch_unote_ident_t;
typedef void* dispatch_unote_t;
typedef struct dispatch_source_type_s {
    const char *dst_kind;
    int8_t     dst_filter; // i.e. EVFILT_PROC
    dispatch_unote_action_t dst_action;
    uint8_t    dst_per_trigger_qos : 1;
    uint8_t    dst_strict : 1;
    uint8_t    dst_allow_empty_mask : 1;
    uint8_t    dst_timer_flags;
    uint16_t   dst_flags; // i.e. EV_UDATA_SPECIFIC in sys/event.h, or DISPATCH_EV_DIRECT in dispatch
    uint16_t   dst_data;
    uint32_t   dst_fflags;
    uint32_t   dst_mask;
    uint32_t   dst_size;

    dispatch_unote_t _Nullable (*__nullable dst_create)(dispatch_source_type_t dst,
            uintptr_t handle, uintptr_t mask);
#if DISPATCH_EVENT_BACKEND_KEVENT
    bool (*dst_update_mux)(struct dispatch_muxnote_s *dmn);
#endif
    void (*dst_merge_evt)(dispatch_unote_t du, uint32_t flags, uintptr_t data,
                          unsigned long pthreadpriority);
    void (*dst_merge_msg)(dispatch_unote_t du, uint32_t flags,
            mach_msg_header_t *msg, mach_msg_size_t sz, void *aux,
                          unsigned long msg_pp, unsigned long override_pp);
} dispatch_source_type_s;

typedef const struct dispatch_source_type_s *dispatch_source_type_t;
typedef uintptr_t dispatch_unote_state_t;

#define DISPATCH_ATOMIC64_ALIGN  __attribute__((aligned(8)))
#define DISPATCH_UNOTE_CLASS_HEADER() \
    dispatch_source_type_t du_type; \
    uintptr_t du_owner_wref; /* "weak" back reference to the owner object */ \
    os_atomic(dispatch_unote_state_t) du_state; \
    dispatch_unote_ident_t du_ident; \
    int8_t    du_filter; \
    uint8_t   du_is_direct : 1; /* The du_is_direct variable in Apple's libdispatch library is used to determine whether a dispatch queue is a direct dispatch queue or not. A direct dispatch queue is a queue that executes blocks directly on the current thread, rather than dispatching them asynchronously to another thread. This means that when a block is added to a direct dispatch queue, it will be executed immediately, blocking the current thread until the block is finished executing.*/\
    uint8_t   du_is_timer : 1; \
    uint8_t   du_has_extended_status : 1; \
    uint8_t   du_memorypressure_override : 1; \
    uint8_t   du_vmpressure_override : 1; \
    uint8_t   du_can_be_wlh : 1; \
    uint8_t   dmrr_handler_is_block : 1; \
    uint8_t   du_unused_flag : 1; \
    union { \
        uint8_t   du_timer_flags; \
        os_atomic(bool) dmsr_notification_armed; \
        bool dmr_reply_port_owned; \
    }; \
    uint8_t   du_unused; \
    uint32_t  du_fflags; /* i.e. MACH_MSG_STRICT_REPLY */ \
    dispatch_priority_t du_priority;  // not important

#define _dispatch_ptr2wref(ptr) (~(uintptr_t)(ptr))
#define _dispatch_wref2ptr(ref) ((void*)~(ref))
#define _dispatch_source_from_refs(dr) \
        ((dispatch_source_t)_dispatch_wref2ptr((dr)->du_owner_wref))

typedef struct dispatch_continuation_s {
    union {
        const void * do_vtable;
        uintptr_t dc_flags;
    };
    union {
        unsigned long  dc_priority;
        int dc_cache_cnt;
        uintptr_t dc_pad;
    };
    struct dispatch_continuation_s *volatile do_next;
    struct voucher_s *dc_voucher;
    dispatch_function_t dc_func;
    void *dc_ctxt;
    void *dc_data;
    void *dc_other;
    
} *dispatch_continuation_t;


typedef struct dispatch_unote_class_s {
    DISPATCH_UNOTE_CLASS_HEADER();
} *dispatch_unote_class_t;


typedef struct  {
    struct objc_class* _Nonnull isa;        // size 8 bytes, offset +0x0
    struct objc_class* _Nullable superclass; // size 8 bytes, offset +0x8
    struct bucket_t * _Nonnull _buckets;     // size 8 bytes, offset +0x10
    uint32_t _mask;                // size 4 bytes, offset +0x14
    uint32_t _occupied;            // size 4 bytes, offset +0x18
    uintptr_t bits;                // size 8 bytes, offset +0x20
    //// Dispatch contewnt
    dispatch_queue_flags_t do_type;
    void (*do_dispose)(void* dq, bool *allow_free);
    size_t
    (*do_debug)(dispatch_queue_t dq, char* buf, size_t bufsiz);
    void (*do_invoke)(void* dq,
            void* invoke_context, uint32_t flags);
    void (*dq_activate)(void* dq);
    void (*dq_wakeup)(void* dq, dispatch_qos_t qos,
                     dispatch_wakeup_flags_t flags);
    void (*dq_push)(void* dq,
            void* dou, dispatch_qos_t qos);
} dispatch_vtable_class;

struct dispatch_queue_internal_s {
#if __has_feature(ptrauth_calls)
     dispatch_vtable_class  *__ptrauth(ptrauth_key_process_independent_data,true,0) vtable;
#else
     dispatch_vtable_class  *vtable;
#endif
    
    volatile int do_ref_cnt;
    volatile int do_xref_cnt;
    struct dispatch_queue_s *volatile do_next;
    struct dispatch_queue_s *do_targetq;
    void *do_ctxt;
    union {
        dispatch_function_t  do_finalizer;
        void *do_introspection_ctxt;
    };
    void *dq_items_tail; // this is where work gets added
    union {
        
        uint64_t volatile dq_state;
        dispatch_lock dq_state_lock;
        uint32_t dq_state_bits;
    };
    
    unsigned long dq_serialnum;
    char * _Nullable queue_name;
    union {
        uint32_t dq_atomic_flags;
        const uint16_t dq_width;
        const uint16_t __dq_opaque2;
        
    };
    dispatch_priority_t dq_priority;
    union {
        struct dispatch_queue_specific_head_s * _Nonnull dq_specific_head;
        struct dispatch_source_refs_s * _Nonnull ds_refs;
        struct dispatch_timer_source_refs_s * _Nonnull ds_timer_refs;
        struct dispatch_mach_recv_refs_s * _Nonnull dm_recv_refs;
        struct dispatch_channel_callbacks_s const * _Nonnull dch_callbacks;
    };
    int volatile dq_sref_cnt;
    uintptr_t remaining_unknown[3];
    
    // more shit, but don't care
};

DISPATCH_ENUM(dispatch_mach_reason, unsigned long,
    DISPATCH_MACH_CONNECTED = 1,
    DISPATCH_MACH_MESSAGE_RECEIVED,
    DISPATCH_MACH_MESSAGE_SENT,
    DISPATCH_MACH_MESSAGE_SEND_FAILED,
    DISPATCH_MACH_MESSAGE_NOT_SENT,
    DISPATCH_MACH_BARRIER_COMPLETED,
    DISPATCH_MACH_DISCONNECTED,
    DISPATCH_MACH_CANCELED,
    DISPATCH_MACH_REPLY_RECEIVED,
    DISPATCH_MACH_NEEDS_DEFERRED_SEND,
    DISPATCH_MACH_SIGTERM_RECEIVED,
    DISPATCH_MACH_ASYNC_WAITER_DISCONNECTED,
    DISPATCH_MACH_NO_SENDERS,
    DISPATCH_MACH_REASON_LAST, /* unused */
);

const char *dispatch_mach_reason_2_str(dispatch_mach_reason_t reason);
typedef void (*dispatch_function_t)(void *_Nullable);
typedef void (*dispatch_mach_handler_function_t)(void *_Nullable context,
        dispatch_mach_reason_t reason, void* _Nullable dispatch_mach_message,
        mach_error_t error);



enum {
    DS_EVENT_HANDLER = 0,
    DS_CANCEL_HANDLER,
    DS_REGISTN_HANDLER,
};

#define DISPATCH_SOURCE_REFS_HEADER() \
    DISPATCH_UNOTE_CLASS_HEADER(); \
    struct dispatch_continuation_s *__nullable volatile ds_handler[3]; \
    uint64_t ds_data DISPATCH_ATOMIC64_ALIGN; \
    uint64_t ds_pending_data DISPATCH_ATOMIC64_ALIGN

typedef struct dispatch_source_refs_s {
    DISPATCH_SOURCE_REFS_HEADER();
} *dispatch_source_refs_t;


#define DTH_INVALID_ID  (~0u)
#define DTH_TARGET_ID   0u
#define DTH_DEADLINE_ID 1u
#define DTH_ID_COUNT    2u

typedef struct dispatch_timer_source_s {
    union {
        struct {
            uint64_t target;
            uint64_t deadline;
        };
        uint64_t heap_key[DTH_ID_COUNT];
    };
    uint64_t interval;
} *dispatch_timer_source_t;

typedef struct dispatch_timer_source_refs_s {
    DISPATCH_SOURCE_REFS_HEADER();
    struct dispatch_timer_source_s dt_timer;
    struct dispatch_timer_config_s *dt_pending_config;
    uint32_t dt_heap_entry[DTH_ID_COUNT];
} *dispatch_timer_source_refs_t;

struct dispatch_mach_recv_refs_s {
    DISPATCH_UNOTE_CLASS_HEADER();
    dispatch_mach_handler_function_t DISPATCH_FUNCTION_POINTER dmrr_handler_func;
    void *dmrr_handler_ctxt;
};
typedef struct dispatch_mach_recv_refs_s *dispatch_mach_recv_refs_t;

typedef struct dispatch_unfair_lock_s {
    dispatch_lock dul_lock;
} dispatch_unfair_lock_s, *dispatch_unfair_lock_t;


struct dispatch_mach_reply_refs_s {
    DISPATCH_UNOTE_CLASS_HEADER();
    unsigned long dmr_priority : 32;
    void *dmr_ctxt;
    void* dmr_voucher;
    LIST_ENTRY( dispatch_mach_reply_refs_s) dmr_list;
};
typedef struct dispatch_mach_reply_refs_s *dispatch_mach_reply_refs_t;


struct dispatch_mach_send_refs_s {
    DISPATCH_UNOTE_CLASS_HEADER();
    dispatch_unfair_lock_s dmsr_replies_lock;
    void* dmsr_checkin;
    LIST_HEAD(, dispatch_mach_reply_refs_s) dmsr_replies;
#define DISPATCH_MACH_NEVER_CONNECTED      0x80000000
    union {
        uint64_t volatile dmsr_state;
        uintptr_t dmsr_state_lock;
        uint32_t dmsr_state_bits;
    };
    struct dispatch_object_s *volatile dmsr_tail;
    struct dispatch_object_s *volatile dmsr_head;
    uint32_t volatile dmsr_disconnect_cnt;
    mach_port_t dmsr_send, dmsr_checkin_port;
};
typedef struct dispatch_mach_send_refs_s *dispatch_mach_send_refs_t;

struct dispatch_xpc_term_refs_s {
    DISPATCH_UNOTE_CLASS_HEADER();
    void *extra;
};

typedef struct dispatch_xpc_term_refs_s *dispatch_xpc_term_refs_t;

DISPATCH_OPTIONS(dispatch_mach_create_flags, unsigned,
    DMCF_NONE             = 0x00000000,
    DMCF_HANDLER_IS_BLOCK = 0x00000001,
    DMCF_IS_XPC           = 0x00000002,
    DMCF_USE_STRICT_REPLY = 0x00000004,
);

struct __attribute__((aligned(8))) dispatch_mach_s {
    const struct dispatch_mach_msg_vtable_s *do_vtable;
    volatile int do_ref_cnt;
    volatile int do_xref_cnt;
    struct dispatch_mach_s *volatile do_next;
    struct dispatch_queue_s *do_targetq;
    void *do_ctxt;
    union {
        dispatch_function_t do_finalizer;
        void *do_introspection_ctxt;
    };
    struct dispatch_object_s *volatile dq_items_tail;
    union {
        volatile uint64_t dq_state;
        struct {
            dispatch_lock dq_state_lock;
            uint32_t dq_state_bits;
        };
    };
    unsigned long dq_serialnum;
    const char *dq_label;
    union {
        volatile uint32_t dq_atomic_flags;
        struct {
            const uint16_t dq_width;
            const uint16_t __dq_opaque2;
        };
    };
    dispatch_priority_t dq_priority;
    union {
        struct dispatch_queue_specific_head_s *dq_specific_head;
        struct dispatch_source_refs_s *ds_refs;
        struct dispatch_timer_source_refs_s *ds_timer_refs;
        struct dispatch_mach_recv_refs_s *dm_recv_refs;
        const struct  dispatch_channel_callbacks_s *dch_callbacks;
    };
    volatile int dq_sref_cnt;
    struct dispatch_unfair_lock_s dq_sidelock;
    struct dispatch_object_s *volatile dq_items_head;
    uint32_t dq_side_suspend_cnt;
    uint16_t ds_is_installed : 1;
    uint16_t ds_latched : 1;
    uint16_t dm_connect_handler_called : 1;
    uint16_t dm_cancel_handler_called : 1;
    uint16_t dm_is_xpc : 1;
    uint16_t dm_arm_no_senders : 1;
    uint16_t dm_made_sendrights : 1;
    uint16_t dm_strict_reply : 1;
    uint16_t __ds_flags_pad : 8;
//    uint16_t __dq_flags_separation[];
    uint16_t dm_needs_mgr : 1;
    uint16_t dm_disconnected : 1;
    uint16_t __dm_flags_pad : 14;
    struct dispatch_mach_send_refs_s* dm_send_refs;
    struct dispatch_xpc_term_refs_s* dm_xpc_term_refs;
};

typedef union dispatch_unote_u {
    struct dispatch_unote_class_s _du;
    struct dispatch_source_refs_s _dr;
    struct dispatch_timer_source_refs_s _dt;
    
    struct dispatch_mach_recv_refs_s _dmrr;
    struct dispatch_mach_send_refs_s _dmsr;
    
    struct dispatch_mach_reply_refs_s _dmr;
    
    struct dispatch_xpc_term_refs_s _dxtr;
    
    // you added this one to catch for proc_list_uptrs that return a dispatch_mach_s
    // which you can't infer the remote string name from
    // you definitely want this because this will resolve extra xpc callback handler functions
    // i.e. xpc_connection_send_message_with_reply's callback block
    struct dispatch_mach_s _dm;
} dispatch_unote_s;


typedef struct dispatch_mach_send_refs_s* dispatch_mach_send_refs_t;

//
struct dispatch_queue_global_s_internal {
//    struct dispatch_queue_s _as_dq[0];
//    struct dispatch_object_s _as_do[0];
    void *do_vtable;
//    const dispatch_lane_vtable_s *do_vtable;
    volatile int do_ref_cnt;
    volatile int do_xref_cnt;
    struct dispatch_lane_s *volatile do_next;
    struct dispatch_queue_s *do_targetq;
    void *do_ctxt;
    union {
        dispatch_function_t do_finalizer;
        void *do_introspection_ctxt;
    };
    struct dispatch_object_s *volatile dq_items_tail;
    union {
        volatile uint64_t dq_state;
        struct {
            dispatch_lock dq_state_lock;
            uint32_t dq_state_bits;
        };
    };
    unsigned long dq_serialnum;
    const char *dq_label;
    union {
        volatile uint32_t dq_atomic_flags;
        struct {
            const uint16_t dq_width;
            const uint16_t __dq_opaque2;
        };
    };
    dispatch_priority_t dq_priority;
    union {
        struct dispatch_queue_specific_head_s *dq_specific_head;
        struct dispatch_source_refs_s *ds_refs;
        struct dispatch_timer_source_refs_s *ds_timer_refs;
        struct dispatch_mach_recv_refs_s *dm_recv_refs;
        const struct dispatch_channel_callbacks_s *dch_callbacks;
    };
    volatile int dq_sref_cnt;
    volatile int dgq_thread_pool_size;
    struct dispatch_object_s *volatile dq_items_head;
    volatile int dgq_pending;
    void* pad;
};

typedef uint32_t dispatch_lock;
struct dispatch_lane_s {
    void *do_vtable;
    volatile int do_ref_cnt;
    volatile int do_xref_cnt;
    struct dispatch_lane_s *volatile do_next;
    struct dispatch_queue_s *do_targetq;
    void *do_ctxt;
    union {
        dispatch_function_t do_finalizer;
        void *do_introspection_ctxt;
    };
    struct dispatch_object_s *volatile dq_items_tail;
    union {
        volatile uint64_t dq_state;
        struct {
            dispatch_lock dq_state_lock;
            uint32_t dq_state_bits;
        };
    };
    unsigned long dq_serialnum;
    const char *dq_label;
    union {
        volatile uint32_t dq_atomic_flags;
        struct {
            const uint16_t dq_width;
            const uint16_t __dq_opaque2;
        };
    };
    dispatch_priority_t dq_priority;
    union {
        struct dispatch_queue_specific_head_s *dq_specific_head;
        struct dispatch_source_refs_s *ds_refs;
        struct dispatch_timer_source_refs_s *ds_timer_refs;
        struct dispatch_mach_recv_refs_s *dm_recv_refs;
        const struct dispatch_channel_callbacks_s *dch_callbacks;
    };
    volatile int dq_sref_cnt;
    dispatch_unfair_lock_s dq_sidelock;
    struct dispatch_object_s *volatile dq_items_head;
    uint32_t dq_side_suspend_cnt;
};


typedef enum {
    DispatchTypeUnoteClass,
    DispatchTypeSource,
    DispatchTypeTimerSource,
    DispatchTypeMachRecv,
    DispatchTypeSend,
    DispatchTypeMachReply,
    DispatchTypeXPCTerm,
    DispatchTypeUnknown,
    DispatchTypeSpecialMach = 0x8000000,
} DispatchUnoteType;

/// Used to determine the sub-kind i.e. "mach_msg"
typedef enum {
    DispatchKind_mach_recv_channel, // s->_dmrr;
    DispatchKind_read,
    DispatchKind_write,
    DispatchKind_vfs,
    DispatchKind_mach_msg,
    DispatchKind_memorystatus, // s->_dr;
    DispatchKind_vnode,     // s->_dr
    DispatchKind_proc,      // s->_dr
    DispatchKind_mach_recv, // s->_dr, yes, you triple checked this it's not a mach_reply it's a source
    DispatchKind_mach_reply, // s->_du
    DispatchKind_sock, // s->_du
    DispatchKind_signal,    // s->_dr;
    DispatchKind_xpcterm,   // s->_dxtr;
    DispatchKind_mach_notification, // s->_du;
    DispatchKind_special_mach =  0x8000000, // s->_du;
    DispatchKind_UNKNOWN,
} DispatchUnoteKind;

typedef enum {
    DispatchWeakReferenceSource,
} DispatchWeakReferenceHolder;

typedef struct {
    DispatchUnoteType type;
    DispatchUnoteKind kind;
    DispatchWeakReferenceHolder ref;
} DispatchTypes;

typedef void (^IterateUptrsCallback)(task_t task, uintptr_t unote_ptr, dispatch_unote_s *s, DispatchTypes *types, bool *stop);
kern_return_t dtask_iterate_uptrs(task_t task, IterateUptrsCallback callback);

typedef void (^CStringCallback)(char *cString);
kern_return_t dtask_get_remote_string(task_t task, vm_address_t remoteCString, CStringCallback callback);

kern_return_t dtask_find_mach_ports_for_xpc_service(task_t task, const char* service, mach_port_t *sendp, mach_port_t *recvp);

const char* dis_get_name_4_unote_kind(DispatchUnoteKind k);

typedef struct {
    unsigned long int reserved;     // NULL
    unsigned long int size;         // sizeof(struct Block_literal_1)
    const char *signature;                         // IFF (1<<30) 0x40000000
    void *destroy_helper;
    void *copy_helper;
} disp_block_descriptor;

typedef struct  {
    void *isa; // initialized an objc block cls
    int flags;
    int reserved;
    void* fptr;
    disp_block_descriptor *descriptor;
    uintptr_t variables[10];
    // imported variables here, i.e. context's 0x123456789
} disp_block_literal;

DISPATCH_ENUM(dispatch_mach_msg_destructor, unsigned int,
    DISPATCH_MACH_MSG_DESTRUCTOR_DEFAULT = 0,
    DISPATCH_MACH_MSG_DESTRUCTOR_FREE,
    DISPATCH_MACH_MSG_DESTRUCTOR_VM_DEALLOCATE,
);
typedef struct  {
    const struct dispatch_mach_msg_vtable_s *do_vtable;
    volatile int do_ref_cnt;
    volatile int do_xref_cnt;
    struct dispatch_mach_msg_s *volatile do_next;
    struct dispatch_queue_s *do_targetq;
    void *do_ctxt;
    union {
        dispatch_function_t do_finalizer;
        void *do_introspection_ctxt;
    };
    union {
        mach_msg_option_t dmsg_options;
        mach_error_t dmsg_error;
    };
    mach_port_t dmsg_reply;
    unsigned long dmsg_priority;
    struct voucher_s* dmsg_voucher;
    dispatch_mach_msg_destructor_t dmsg_destructor;
    size_t sz;
    union {
        mach_msg_header_t *dmsg_msg; // if remote
        mach_msg_header_t msg;       // if local offsetof
        char dmsg_buf[0];            // normal use
    };
} dispatch_mach_msg_internal_t;

extern const struct dispatch_queue_offsets_s {
    // always add new fields at the end
    const uint16_t dqo_version;
    const uint16_t dqo_label;
    const uint16_t dqo_label_size;
    const uint16_t dqo_flags;
    const uint16_t dqo_flags_size;
    const uint16_t dqo_serialnum;
    const uint16_t dqo_serialnum_size;
    const uint16_t dqo_width;
    const uint16_t dqo_width_size;
    const uint16_t dqo_running;
    const uint16_t dqo_running_size;
    // fields added in dqo_version 5:
    const uint16_t dqo_suspend_cnt;
    const uint16_t dqo_suspend_cnt_size;
    const uint16_t dqo_target_queue;
    const uint16_t dqo_target_queue_size;
    const uint16_t dqo_priority;
    const uint16_t dqo_priority_size;
} dispatch_queue_offsets;
#pragma mark - Symbolication


bool sym_get_symbol_for_address(task_t task,  uintptr_t remote_addr, const char* _Nullable* _Nullable module, const char *_Nullable * _Nullable symbol, const char*_Nullable* _Nullable section, const char *_Nullable * _Nullable segment ,uintptr_t * _Nullable start_address, size_t * _Nullable sz);

bool sym_get_remote_objc_instance_class(task_t task, vm_address_t remote_addr, char *_Nullable* _Nullable class_name);

#pragma mark - XPC

// see type2str in libxpc.dylib __DATA_CONST.__const
typedef enum {
    XPCConnectionTypeNamed = 0,
    XPCConnectionTypeAnonymous = 1,
    XPCConnectionTypePeer = 2,
    XPCConnectionTypeDummy = 3,
    XPCConnectionTypeNew = 4,
    XPCConnectionTypeInitRecv = 5,
    XPCConnectionTypeInitTerm = 6,
    XPCConnectionTypeInitNotification = 7,
    XPCConnectionTypeInitSend = 8,
    XPCConnectionTypeInitDone = 9
} XPCConnectionType;

// see state2str in libxpc.dylib __DATA_CONST.__const
typedef enum {
    XPCConnectionStateNew = 0,
    XPCConnectionStateInitRecv = 1,
    XPCConnectionStateInitTerm = 2,
    XPCConnectionStateInitNote = 3,
    XPCConnectionStateInitSend = 4,
    XPCConnectionStateInitDone = 5,
    XPCConnectionStateInitCheckIn = 6,
    XPCConnectionStateInitCanceled = 7
} XPCConnectionState;

struct xpc_connection_internal_s {
    void* OS_xpc_connection_cls;
    uint32_t refcnt;
    uint32_t xrefcnt;
    void *dunno1;
    
    // see type2str in libxpc.dylib __DATA_CONST.__const
    XPCConnectionType type;
    uint32_t reserved_maybe;
    disp_block_literal *malloc_block;
    unsigned long some_more_flags_usually_x101;
    void *dunno3;
    void *dunno4;
    // non_launchding 0x20
    
    // see state2str in libxpc.dylib __DATA_CONST.__const
    XPCConnectionState state; // 0x40
    mach_port_t recvp;
    mach_port_t check_in;
    mach_port_t sendp;
    uintptr_t flags_targeting_specific_user;
    void* _Nonnull dontcare[1];
    uint32_t dunnop;      // 0x60
    uint32_t euid;        // 0x64
    uint32_t egid;        // 0x68
    uint32_t euid2_remote_maybe;
    uint32_t egid2_remote_maybe;
    uint32_t eguid_remote_maybe;
    uint32_t eguidr_remote_maybe;
    uint32_t r_pid;         // 0x74 offset
    uint64_t maybesomething;
//    uint32_t r_asid;        // 0x78 offset
//    uint32_t dunno6;      // 0x7c offset
    uint64_t parent4test; // 0x80
    uint64_t dunno5;
    
    // dispatch_message_queue if type == XPCConnectionTypeNamed
    // char** if type == XPCConnectionTypePeer, see _xpc_connection_debug
    union {
        
        // TODO fix/figure out in what cases what is what.
        dispatch_mach_msg_internal_t*  dmach_msg;
        struct dispatch_queue_internal_s *queue;
    };
    
    uuid_t uuid_type;
    uintptr_t merp[5];
    struct {
        uint32_t remainder: 30;
        uint32_t is_mach: 1; // 0xd1
        uint32_t igiveup: 1;
    } flags;
    
    uintptr_t end[10];
//    uint32_t flags; // 0xd1
    // more stuff below but whatever
};

struct xpc_serializer_internal_s  {
#if 0
    0x600000f96760: 0x0026800203459948 0x0000000000000001
    0x600000f96770: 0x0000000000000000 0x000000012c918200
    0x600000f96780: 0x000000012c918270 0x00000000000008e4
    0x600000f96790: 0x000000012c918b54 0x0000000000000000
    0x600000f967a0: 0x0000000000000000 0x0000000000000000
    0x600000f967b0: 0x0000000000000000 0x0000000000000000
    0x600000f967c0: 0x0000000000000000 0x0000000000000000
    0x600000f967d0: 0x0000000000000000 0x0000000000000000
    0x600000f967e0: 0x0000000000000000 0x0072600002b65d00
    0x600000f967f0: 0x00006000011a2a80 0x000000030003b0f3
#endif
    void* OS_xpc_connection_cls;
    uint32_t refcount;
    uint32_t xrefcnt;
    uint64_t meow;
    dispatch_mach_msg_internal_t* dispatch_mach_msg;
    void* graph_ptr_start_of_xpc;
    uint64_t sz;
    uint64_t dunno_derefs_were_zeros;
    uint64_t woot[10];
    uint64_t block;
    uint64_t dispatch_queue;
    mach_port_t port;
    uint32_t maybe_port_count;
};

struct cfstring_ref_s {
    void *cls;
    uint64_t size;
    
};

struct nsxpcconnection_internal_s {
    
    void* NSXPCConnection_isa;
    struct xpc_connection_internal_s *connection;
    void* expectedReplies; // <_NSXPCConnectionExpectedReplies:
    struct dispatch_queue_internal_s *queue;
    uint32_t state; // was 4
    uint32_t todo_state;
    disp_block_literal *interruptBlock;
    disp_block_literal *executionBlock;
    void* exportedObjectTable; // <_NSXPCConnectionExportedObjectTable: 0x600001eb3610> : Root Obj: 0x0 Root Ifc: 0x0 Object->PN: 0x0 PN->Object: 0x0
    void* requestReplies; // <_NSXPCConnectionRequestedReplies: 0x600002ce3480>
    void* importInfo; // <_NSXPCConnectionImportInfo: 0x600002ce21f0>
    uintptr_t dunno2[2]; // <_NSXPCConnectionImportInfo: 0x600002ce21f0>
    void* remoteObjectInterface;
    uintptr_t cfstring_service;
    void* endPoint;
    void* connectionClassCache; // <_NSXPCConnectionClassCache: 0x6000033fb140>
    uintptr_t dontcare[4];

};

static_assert(sizeof(struct nsxpcconnection_internal_s) == 0xa0, "size doesn't add up");

static_assert(sizeof(struct xpc_serializer_internal_s) == 0xa0, "size doesn't add up");

// xpc_connection_get_name -> queue -> queue name
static_assert(offsetof(struct xpc_connection_internal_s, queue) == 0x98, "size doesn't add up");

// xpc_connection_get_instance, which kinda means uuid
static_assert(offsetof(struct xpc_connection_internal_s, uuid_type) == 0xa0, "size doesn't add up");

static_assert(sizeof(struct xpc_connection_internal_s) == 0x130, "size doesn't add up");
#pragma mark - ARM64[e] opcodes -


// NOTE: br NOT blr
#pragma mark - br xN opcode logic

typedef struct {
  uint32_t unused    :  5; // 0
  uint32_t dreg      :  5; // Which register to branch to
  uint32_t op        : 22; // Should be 0b1101011000011111000000
} arm64_br_op;
static_assert(sizeof(arm64_br_op) == sizeof(uint32_t), "br reg bad size");

#pragma mark - braa opcode

typedef struct {
  uint32_t areg      :  5; // 0
  uint32_t dreg      :  5; // Which register to branch to
  uint32_t op        : 22; // Should be 0b1101011100011111000010
} arm64_braa_op;

static_assert(sizeof(arm64_braa_op) == sizeof(uint32_t), "braa reg bad size");

#pragma mark - add opcode

typedef struct {
  uint32_t dreg     :  5; // destination register
  uint32_t sreg     :  5; // source register
  uint32_t val      : 12; // val to be added, i.e. x4 = x6 + 0x123
  uint32_t lsl      :  1; // #lsl #12 to val
  uint32_t op2      :  7; // Should be 0b0100010
  uint32_t is_sub   :  1; // 1 if sub opcode
  uint32_t op       :  1; // Should be 0b1
} arm64_add_op;
typedef arm64_add_op arm64_sub_op;
static_assert(sizeof(arm64_add_op) == sizeof(uint32_t), "add|sub bad size");

#pragma mark - ldr opcode logic

typedef struct {
  uint32_t dreg     :  5; // destination register
  uint32_t sreg     :  5; // source register
  uint32_t val      : 12; // val to be added, val multiples of 8
  uint32_t is_ldr   :  1; // #1 for ldr, 0 for str
  uint32_t op2      :  3; // Should be 0b010
  uint32_t _32_bit  :  1; // 1 if uses 32 bt else 0 for 64
  uint32_t op       :  5; // Should be 0b11111
} arm64_ldr_op;
static_assert(sizeof(arm64_ldr_op) == sizeof(uint32_t), "ldr bad size");

#pragma mark - adrp opcode logic

typedef struct {
  uint32_t reg      :  5; //
  uint32_t val      : 18; //
  uint32_t negative :  1; // If true everything will need to be 2's complement including val2bits
  uint32_t op2      :  5; // must be 0b10000
  uint32_t val2bits :  2; // The lower 2 bits of a value (if any) are stored here
  uint32_t op       :  1; // must be 1
} arm64_adrp_op;
static_assert(sizeof(arm64_adrp_op) == sizeof(uint32_t), "adrp bad size");

#pragma mark - stp opcode logic

typedef struct {
  uint32_t rt       :  5; // bits [4:0]   - first register (e.g., x29)
  uint32_t rn       :  5; // bits [9:5]   - base register (e.g., sp)
  uint32_t rt2      :  5; // bits [14:10] - second register (e.g., x30)
  uint32_t imm7     :  7; // bits [21:15] - signed immediate (scaled by 8 for 64-bit)
  uint32_t isLDP        :  1; // bit  [22]    - 0=STP (store), 1=LDP (load)
  uint32_t opc      :  2; // bits [24:23] - addressing mode: 01=post-idx, 10=offset, 11=pre-idx
  uint32_t V        :  1; // bit  [25]    - 0=GPR, 1=SIMD/FP
//  uint32_t size     :  2; // bits [27:26] - should be 01
  uint32_t fixed    :  5; // bits [30:28] - must be 0b01010
  uint32_t is64     :  1; // bit  [31]    - 0=32-bit variant, 1=64-bit variant
} arm64_stp_op;
static_assert(sizeof(arm64_stp_op) == sizeof(uint32_t), "adrp bad size");
typedef arm64_stp_op arm64_ldp_op;

#pragma mark - paci opcode logic

typedef struct {
    uint32_t op2    : 6;   // ob111111
    uint32_t a_or_b : 1;
    uint32_t op     : 25;  // 0b1101010100000011001000110
} arm64_paci_op;
static_assert(sizeof(arm64_paci_op) == sizeof(uint32_t), "adrp bad size");

#pragma mark - mov opcode logic
/*
 0x100006dcc: mov    x16, #0x0                 ; =0
 0x100006dd0: movk   x16, #0x0, lsl #16
 0x100006dd4: movk   x16, #0x0, lsl #32
 0x100006dd8: movk   x16, #0x0, lsl #48
 0x100006ddc: br     x16
 
(lldb) x/5wt 0x100006dcc
0x100006dcc: 0b11010010100 0000000000000000 10000
0x100006dd0: 0b11110010101 0000000000000000 10000
0x100006dd4: 0b11110010110 0000000000000000 10000
0x100006dd8: 0b11110010111 0000000000000000 10000
0x100006ddc: 0b11010110000111110000001000000000
 */
typedef struct {
    uint32_t dreg   : 5;   // bits [4:0]
    uint32_t value  : 16;  // bits [20:5]
    uint32_t hw     : 2;   // bits [22:21] => shift / 16
    uint32_t fixed  : 6;   // bits [28:23] = 0b100101
    uint32_t opc    : 2;   // bits [30:29] = 0b10 for MOVZ
    uint32_t sf     : 1;   // bit  [31] = 1 for X, 0 for W
} arm64_mov_op;
static_assert(sizeof(arm64_mov_op) == sizeof(uint32_t), "adrp bad size");

#pragma mark - opcodes logic

bool op_is_adrp_instruction(uint32_t *insr);

uint32_t op_create_adrp_opcode(uint8_t reg, uintptr_t start_addr, uintptr_t dest_addr);

uintptr_t op_resolve_adrp_opcode(uint32_t *insr, uint8_t *dreg);

bool op_is_ldr_instruction(uint32_t *insr);

bool op_is_add_instruction(uint32_t *insr);

bool op_is_sub_instruction(uint32_t *insr);

uint32_t op_create_add_opcode(uint8_t dreg, uint8_t sreg, int16_t val, bool lslshift);

uint32_t op_create_br_opcode (uint8_t dreg);

bool op_is_br_instruction(uint32_t *insr);

bool op_is_branch_register_instruction(uint32_t *insr);

bool op_is_braa_instruction(uint32_t *insr);

bool op_is_stp_instruction(uint32_t *insr);

bool op_is_paci_instruction(uint32_t *insr);

uint32_t op_create_stp_opcode(uint8_t sreg1, uint8_t sreg2, uint8_t dreg, int8_t offset);

int32_t op_extract_stp_imm(uint32_t insn);

uint32_t op_create_mov_opcode(uint8_t dreg, uint8_t lsl, int16_t value);

uint32_t op_create_svc_opcode(uint16_t imm16);

uint32_t op_create_ret_opcode(void);

uint32_t op_create_brk_opcode(uint8_t ident);

#pragma mark - Virtual Memory Helpers

kern_return_t vm_patch_executable_memory(task_t task, vm_address_t address, char* new_value,  vm_size_t size);

kern_return_t vm_safely_patch_executable_memory(void *indirect_symbol_bindings, void* new_value, vm_size_t patch_size);

kern_return_t vm_make_executable_branch_island(task_t task, void* target_address, char *orig_instructions, size_t orig_size, uintptr_t *out_address,  uint8_t branch_register);

bool vm_handle_ios26_make_mem_rx(vm_address_t address, char* new_value, vm_size_t size);

bool vm_needs_ios26_memory_prot_mitigation(void);

#pragma mark - mach exception | breakpoint helpers
typedef uint BPID;
typedef bool (^ExeceptionHandlerCallback)(BPID bpID, void* address, thread_t thread, exception_type_t exception, int64_t codes[2],  arm_thread_state64_t *state, bool *goto_island);
typedef void (^ExceptionPostContinueCallback)(thread_t thread, BPID bpid);


// breakpoint identifier
typedef uint BPID;
#define BREAKPOINT_INVALID_ID -1


// use these to avoid authentication checks, unlike the ptrauth_.* APIs
#if __has_feature(ptrauth_calls)

#define set_thread_reg(s, r, val) ((s).__opaque_##r) = (typeof((s).__opaque_##r))(val)
#define get_thread_reg(s, r) ((s).__opaque_##r)
#define set_thread_flags(s, val) ((s).__opaque_flags) = (typeof((s).__opaque_flags))(val)
#define get_thread_flags(s) ((s).__opaque_flags)

#else // has_feature(ptrauth_calls)

#define set_thread_reg(s, r, val) ((s).__##r) = (typeof((s).__##r))(val)
#define get_thread_reg(s, r) ((s).__##r)
#define set_thread_flags(s, val) ((s).__pad) = (typeof((s).__pad))(val)
#define get_thread_flags(s) ((s).__pad)

#endif

/// Enables a null breakpoint that will catch everything
#define BREAKPOINT_ADDR_ALL ((void*)(-1UL))
/**
  Creates a breakpoint and a closure that will get executed when that breakpoint is hit. Doesn't play nice with lldb since you're competing with
  exception handlers. How exception handlers work is you can create a handler for the task (all threads), or for a specific thread. If you choose to
  make a handler for a thread, `use_thread` must be true followed by a valid thread. Use APIs like `mach_thread_self()` or
 */
BPID mach_exception_add_breakpoint_handler(task_t taask, void* address, bool use_thread, thread_t thread, ExeceptionHandlerCallback callback, ExceptionPostContinueCallback postCallback);


typedef struct ExceptionCallback {
    struct ExceptionCallback *next;
    void* address;
    void* branch_island_address;
    uint32_t orig_opcode;
    
    bool oneshot; // TODO: implement me
    thread_t thread;
    task_t task;
    pid_t pid;
    char path[1024];
    bool active;
    BPID bid;
    ExeceptionHandlerCallback callback;
    ExceptionPostContinueCallback postCallback;
} ExceptionCallback_t;

kern_return_t mach_exception_do_thread_single_step(task_t task, thread_t thread, ExceptionCallback_t *cb);

void mach_exception_remove_breakpoint(BPID identifier);

void mach_exception_cleanup_breakpoints(void);

#pragma mark - macho-o dsc-y helpers


uintptr_t mh_get_slide(struct mach_header_64* header);

void mh_for_each_lc(struct mach_header_64* header, void (^callback)(struct load_command* cmd, bool* stop));

void mh_for_each_symbol(struct mach_header_64*header, void (^callback)(const char* symbolName, uint64_t n_value, uint8_t n_type, uint8_t n_sect, uint16_t n_desc, bool* stop));

void mh_remove_lc(struct mach_header_64* header, void (^callback)(struct load_command* cmd, bool *remove, bool * stop));

typedef struct source_version {
    uint64_t a : 10;
    uint64_t b : 10;
    uint64_t fix : 10;
    uint64_t minor : 10;
    uint64_t major : 24;
} source_version_t;

source_version_t mh_get_source_version(struct mach_header_64* header);

size_t mh_get_size(struct mach_header_64* header);

#pragma mark - pid stuff

pid_t pid_for_process_name(const char *procname);

typedef enum {
    ProcNameForPidOptionsNone = 0,
    ProcNameForPidOptionsLowestPID = 1,
    ProcNameForPidOptionsHighestPID = 2,
    ProcNameForPidOptionsFullpath = 4,
} ProcNameForPidOptions;

pid_t pid_for_process_name_with_options(const char *procname, ProcNameForPidOptions options);

void process_name_for_pid(pid_t pid, char *buffer, uint32_t sz);

void process_path_for_pid(pid_t pid, char* buffer, uint32_t sz);

pid_t wait_for_process(const char* procname);

#pragma mark - mach task

typedef void (^DyldImageCallback)(uint32_t index, uint32_t total, uintptr_t addr, const char* path, bool *stop);
typedef void (^CStringCallback)(char *cString);

kern_return_t dtask_iterate_images(task_t task, DyldImageCallback callback);

typedef void (^ThreadCallback)(uint32_t index, uint32_t total, thread_t thread, bool *stop);
/// Iterate over threads in a task
kern_return_t dtask_iterate_threads(task_t task, ThreadCallback callback);

bool dtask_has_pointer_authentication(task_t task);

uint64_t dthread_get_identifier(thread_t thread);


#pragma mark - sandbox


bool sandbox_blocks_mmap(pid_t pid, const char* path);
bool sandbox_blocks_open(pid_t pid, const char* path);
bool sandbox_blocks_stat(pid_t pid, const char* path);

#pragma mark - dyld shared cache

typedef struct {
    const char *segment;
    const char *section;
    uintptr_t addr;
    size_t size;
} DSCMachOSection;

typedef struct {
    int count;
    DSCMachOSection sections[0];
} DSCMachoSections;

extern __attribute__((weak))  const struct dyld_all_image_infos* _dyld_get_all_image_infos(void);

typedef void (^DSCImageCallback)(uint32_t index, const char* filepath, DSCMachoSections *sections,  bool *stop);
void dsc_iterate_images(DSCImageCallback callback);


void hexdump(void *mem, size_t len, uintptr_t start_address);
void task_hexdump(task_t task, void* mem, size_t len, uintptr_t start_address);
_Pragma("clang assume_nonnull end");
__END_DECLS

#endif /* misc_h */
