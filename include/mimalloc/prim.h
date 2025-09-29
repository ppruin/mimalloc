/* ----------------------------------------------------------------------------
Copyright (c) 2018-2024, Microsoft Research, Daan Leijen
This is free software; you can redistribute it and/or modify it under the
terms of the MIT license. A copy of the license can be found in the file
"LICENSE" at the root of this distribution.
-----------------------------------------------------------------------------*/
#pragma once
#ifndef MIMALLOC_PRIM_H
#define MIMALLOC_PRIM_H


// --------------------------------------------------------------------------
// 本文件定义了基础可移植性的原语 API。
// 每个操作系统/宿主都需要实现这些原语，可在 `src/prim`
// 中查看 Windows、macOS、WASI 与 Linux/Unix 的实现。
//
// 注意：所有原语函数都保证结果参数 != NULL，并满足：
//  addr != NULL 且按页对齐
//  size > 0     且按页对齐
//  返回值是 `int` 类型的错误码，0 表示成功
// --------------------------------------------------------------------------

// 操作系统内存配置
typedef struct mi_os_mem_config_s {
  size_t  page_size;              // 默认 4KiB
  size_t  large_page_size;        // 不支持时为 0，通常为 2MiB（Windows 上为 4MiB）
  size_t  alloc_granularity;      // 最小分配粒度（通常为 4KiB，Windows 上为 64KiB）
  size_t  physical_memory_in_kib; // 物理内存大小（单位 KiB）
  size_t  virtual_address_bits;   // 64 位系统通常为 48 或 56 位（用于确定安全随机化）
  bool    has_overcommit;         // 是否允许保留超出实际可提交的内存？
  bool    has_partial_free;       // 已分配的块是否可以部分释放？（mmap 为 true，VirtualAlloc 为 false）
  bool    has_virtual_reserve;    // 是否支持虚拟地址空间保留？（若为 true 可只保留虚拟地址而无需提交物理内存）
} mi_os_mem_config_t;

// 初始化
void _mi_prim_mem_init( mi_os_mem_config_t* config );

// 释放操作系统内存
int _mi_prim_free(void* addr, size_t size );

// 分配操作系统内存。出错时返回 NULL。
// `try_alignment` 只是提示，返回的指针不一定满足该对齐要求。
// 若 `commit` 为 false，则只需保留（无法访问）虚拟内存范围，
// 稍后可通过 `_mi_prim_commit` 显式提交。
// 如果内存已零初始化（如大多数操作系统），会将 `is_zero` 设为 true。
// `hint_addr` 要么是 `NULL`，要么是首选的分配地址，但实现可忽略之。
// 前置条件：!commit => !allow_large
//          try_alignment >= _mi_os_page_size() 且为 2 的幂
int _mi_prim_alloc(void* hint_addr, size_t size, size_t try_alignment, bool commit, bool allow_large, bool* is_large, bool* is_zero, void** addr);

// 提交内存。返回错误码或成功时的 0。
// 例如在 Linux 上，这会将内存设为 PROT_READ|PROT_WRITE。
// 若内存已零初始化（如在 Windows 上），则将 `is_zero` 设为 true。
int _mi_prim_commit(void* addr, size_t size, bool* is_zero);

// 取消提交内存。返回错误码或成功时的 0。若内存需要重新提交，`needs_recommit`
// 将被设为 true。例如在 Windows 上总是如此，但在 Linux 上可以使用 MADV_DONTNEED
// 来取消提交，此时无需重新提交。
// 前置条件：needs_recommit != NULL
int _mi_prim_decommit(void* addr, size_t size, bool* needs_recommit);

// 重置内存。该范围仍可访问，但内容可能会在任意时刻被重置为 0。
// 返回错误码或成功时的 0。
int _mi_prim_reset(void* addr, size_t size);

// 复用内存。适用于已经提交但可能被 `_mi_prim_reset` 重置，或 `_mi_prim_decommit`
// 且 `needs_recommit` 为 false 的内存。返回错误码或成功时的 0。
// 在大多数平台上这是空操作。
int _mi_prim_reuse(void* addr, size_t size);

// 保护内存。返回错误码或成功时的 0。
int _mi_prim_protect(void* addr, size_t size, bool protect);

// 分配可能关联到 NUMA 节点的巨型页面（1GiB）。
// 若内存已零初始化（如大多数操作系统），则将 `is_zero` 设为 true。
// 前置条件：size > 0 且是 1GiB 的倍数；
//          numa_node 为负值（表示不关心）或具体的 NUMA 节点编号。
int _mi_prim_alloc_huge_os_pages(void* hint_addr, size_t size, int numa_node, bool* is_zero, void** addr);

// 返回当前 NUMA 节点
size_t _mi_prim_numa_node(void);

// 返回逻辑 NUMA 节点数量
size_t _mi_prim_numa_node_count(void);

// 时钟计时（毫秒）
mi_msecs_t _mi_prim_clock_now(void);

// 返回进程信息（仅用于统计）
typedef struct mi_process_info_s {
  mi_msecs_t  elapsed;
  mi_msecs_t  utime;
  mi_msecs_t  stime;
  size_t      current_rss;
  size_t      peak_rss;
  size_t      current_commit;
  size_t      peak_commit;
  size_t      page_faults;
} mi_process_info_t;

void _mi_prim_process_info(mi_process_info_t* pinfo);

// 默认的标准错误输出。（仅在启用 verbose 时用于警告等）
// msg != NULL 且 _mi_strlen(msg) > 0
void _mi_prim_out_stderr( const char* msg );

// 获取环境变量。（仅用于选项）
// name != NULL，result != NULL，result_size >= 64
bool _mi_prim_getenv(const char* name, char* result, size_t result_size);


// 使用强随机数填充缓冲区；如出错或没有强随机源则返回 `false`。
bool _mi_prim_random_buf(void* buf, size_t buf_len);

// 在线程首次启动时调用，并确保在线程结束时调用 `_mi_thread_done`。
void _mi_prim_thread_init_auto_done(void);

// 在进程退出时调用，可用于清理由线程自动完成所关联的资源。
void _mi_prim_thread_done_auto_done(void);

// 当线程的默认堆发生变化时被调用
void _mi_prim_thread_associate_default_heap(mi_heap_t* heap);


//-------------------------------------------------------------------
// 访问 TLS（线程局部存储）槽位。
// 我们需要快速访问唯一的线程 ID（位于 `free.c:mi_free`）以及
// 线程局部的堆指针（位于 `alloc.c:mi_malloc`）。
// 为此我们针对不同平台编写了专门的代码。
//-------------------------------------------------------------------

// 在某些 libc 与平台的组合上，我们可以直接访问线程局部存储（TLS）槽位。
// TLS 的布局取决于操作系统和 libc 的实现，因此我们针对主要平台做了特定判断。
// 如果你在其他平台上测试成功，欢迎提交 PR :-)
// 参见 https://akkadia.org/drepper/tls.pdf 了解更多关于 TLS 寄存器的信息。
//
// 注意：我们更希望使用 `__builtin_thread_pointer()` 而非内联汇编，
// 但遗憾的是目前无法可靠地检测其支持情况（见 issue #883）。
// 在 Apple 系统上我们同样使用它，因为默认堆存放在一个 TLS 槽中。
#if defined(__GNUC__) && ( \
           (defined(__GLIBC__)   && (defined(__x86_64__) || defined(__i386__) || (defined(__arm__) && __ARM_ARCH >= 7) || defined(__aarch64__))) \
        || (defined(__APPLE__)   && (defined(__x86_64__) || defined(__aarch64__) || defined(__POWERPC__))) \
        || (defined(__BIONIC__)  && (defined(__x86_64__) || defined(__i386__) || (defined(__arm__) && __ARM_ARCH >= 7) || defined(__aarch64__))) \
        || (defined(__FreeBSD__) && (defined(__x86_64__) || defined(__i386__) || defined(__aarch64__))) \
        || (defined(__OpenBSD__) && (defined(__x86_64__) || defined(__i386__) || defined(__aarch64__))) \
      )

#define MI_HAS_TLS_SLOT    1

static inline void* mi_prim_tls_slot(size_t slot) mi_attr_noexcept {
  void* res;
  const size_t ofs = (slot*sizeof(void*));
  #if defined(__i386__)
    __asm__("movl %%gs:%1, %0" : "=r" (res) : "m" (*((void**)ofs)) : );  // x86 32 位总是使用 GS
  #elif defined(__APPLE__) && defined(__x86_64__)
    __asm__("movq %%gs:%1, %0" : "=r" (res) : "m" (*((void**)ofs)) : );  // x86_64 macOSX 使用 GS
  #elif defined(__x86_64__) && (MI_INTPTR_SIZE==4)
    __asm__("movl %%fs:%1, %0" : "=r" (res) : "m" (*((void**)ofs)) : );  // x32 ABI
  #elif defined(__x86_64__)
    __asm__("movq %%fs:%1, %0" : "=r" (res) : "m" (*((void**)ofs)) : );  // x86_64 Linux, BSD uses FS
  #elif defined(__arm__)
    void** tcb; MI_UNUSED(ofs);
    __asm__ volatile ("mrc p15, 0, %0, c13, c0, 3\nbic %0, %0, #3" : "=r" (tcb));
    res = tcb[slot];
  #elif defined(__aarch64__)
    void** tcb; MI_UNUSED(ofs);
#if defined(__APPLE__) // M1，issue #343
    __asm__ volatile ("mrs %0, tpidrro_el0\nbic %0, %0, #7" : "=r" (tcb));
    #else
    __asm__ volatile ("mrs %0, tpidr_el0" : "=r" (tcb));
    #endif
    res = tcb[slot];
#elif defined(__APPLE__) && defined(__POWERPC__) // ppc，issue #781
    MI_UNUSED(ofs);
    res = pthread_getspecific(slot);
  #endif
  return res;
}

// 目前仅在 macOS 上设置 TLS 槽
static inline void mi_prim_tls_slot_set(size_t slot, void* value) mi_attr_noexcept {
  const size_t ofs = (slot*sizeof(void*));
  #if defined(__i386__)
    __asm__("movl %1,%%gs:%0" : "=m" (*((void**)ofs)) : "rn" (value) : );  // 32-bit always uses GS
  #elif defined(__APPLE__) && defined(__x86_64__)
    __asm__("movq %1,%%gs:%0" : "=m" (*((void**)ofs)) : "rn" (value) : );  // x86_64 macOS uses GS
  #elif defined(__x86_64__) && (MI_INTPTR_SIZE==4)
    __asm__("movl %1,%%fs:%0" : "=m" (*((void**)ofs)) : "rn" (value) : );  // x32 ABI
  #elif defined(__x86_64__)
    __asm__("movq %1,%%fs:%0" : "=m" (*((void**)ofs)) : "rn" (value) : );  // x86_64 Linux, BSD uses FS
  #elif defined(__arm__)
    void** tcb; MI_UNUSED(ofs);
    __asm__ volatile ("mrc p15, 0, %0, c13, c0, 3\nbic %0, %0, #3" : "=r" (tcb));
    tcb[slot] = value;
  #elif defined(__aarch64__)
    void** tcb; MI_UNUSED(ofs);
#if defined(__APPLE__) // M1，issue #343
    __asm__ volatile ("mrs %0, tpidrro_el0\nbic %0, %0, #7" : "=r" (tcb));
    #else
    __asm__ volatile ("mrs %0, tpidr_el0" : "=r" (tcb));
    #endif
    tcb[slot] = value;
#elif defined(__APPLE__) && defined(__POWERPC__) // ppc，issue #781
    MI_UNUSED(ofs);
    pthread_setspecific(slot, value);
  #endif
}

#elif _WIN32 && MI_WIN_USE_FIXED_TLS && !defined(MI_WIN_USE_FLS)

// 在 Windows 上，我们可以把线程局部堆存放在固定的 TLS 槽位，以避免
// 在快速路径中检查线程局部初始化。
// 在进程初始化时（参见 `windows/prim.c`）我们会分配一个用户 TLS 槽，
// 并保存偏移量 `_mi_win_tls_offset`。
#define MI_HAS_TLS_SLOT  1              // 若为 2 则可可靠地初始化槽位（每次 malloc 可省去一次检查）

extern mi_decl_hidden size_t _mi_win_tls_offset;

#if MI_WIN_USE_FIXED_TLS > 1
#define MI_TLS_SLOT     (MI_WIN_USE_FIXED_TLS)
#elif MI_SIZE_SIZE == 4
#define MI_TLS_SLOT     (0x0E10 + _mi_win_tls_offset)  // 用户 TLS 槽 <https://en.wikipedia.org/wiki/Win32_Thread_Information_Block>
#else
#define MI_TLS_SLOT     (0x1480 + _mi_win_tls_offset)  // 用户 TLS 槽 <https://en.wikipedia.org/wiki/Win32_Thread_Information_Block>
#endif

static inline void* mi_prim_tls_slot(size_t slot) mi_attr_noexcept {
  #if (_M_X64 || _M_AMD64) && !defined(_M_ARM64EC)
  return (void*)__readgsqword((unsigned long)slot);   // 直接从 gs 中按偏移加载
  #elif _M_IX86 && !defined(_M_ARM64EC)
  return (void*)__readfsdword((unsigned long)slot);   // 直接从 fs 中按偏移加载
  #else
  return ((void**)NtCurrentTeb())[slot / sizeof(void*)];
  #endif
}
static inline void mi_prim_tls_slot_set(size_t slot, void* value) mi_attr_noexcept {
  ((void**)NtCurrentTeb())[slot / sizeof(void*)] = value;
}

#endif



//-------------------------------------------------------------------
// 获取快速且唯一的线程 ID。
//
// 由于 `_mi_free` 的快速路径会调用线程 ID，因此需要足够高效，
// 我们针对各个平台提供了内联实现。常规代码应调用 `init.c:_mi_thread_id()`。
// 我们只要求 _mi_prim_thread_id() 为每个线程返回一个非零的唯一 ID。
//-------------------------------------------------------------------


// 我们是否可以使用 __builtin_thread_pointer？这是获取唯一线程 ID 的首选方式，
// 但遗憾的是当前无法可靠地检测其支持情况（见 issue #883）。
// 尽管如此，在较旧的 graviton 平台上似乎需要它（见 issue #851）。
// 目前我们仅在特定平台上启用这一路径。
#if !defined(__APPLE__)  /* 在 Apple（M1）上会读取错误的寄存器（tpidr_el0 而非 tpidrro_el0），因此改用 TLS 槽汇编实现 (<https://github.com/microsoft/mimalloc/issues/343#issuecomment-763272369>)*/ \
    && !defined(__CYGWIN__) \
    && !defined(MI_LIBC_MUSL) \
    && (!defined(__clang_major__) || __clang_major__ >= 14)  /* 旧版 clang 会生成错误代码；退回到使用 TLS 槽 (<https://lore.kernel.org/linux-arm-kernel/202110280952.352F66D8@keescook/T/>) */
  #if    (defined(__GNUC__) && (__GNUC__ >= 7)  && defined(__aarch64__)) /* aarch64 for older gcc versions (issue #851) */ \
      || (defined(__GNUC__) && (__GNUC__ >= 11) && defined(__x86_64__)) \
      || (defined(__clang_major__) && (__clang_major__ >= 14) && (defined(__aarch64__) || defined(__x86_64__)))
    #define MI_USE_BUILTIN_THREAD_POINTER  1
  #endif
#endif



// 定义在 `init.c` 中；不要直接使用这些符号
extern mi_decl_hidden mi_decl_thread mi_heap_t* _mi_heap_default;  // 默认的分配堆
extern mi_decl_hidden bool _mi_process_is_initialized;             // 是否已经调用 mi_process_init?

static inline mi_threadid_t _mi_prim_thread_id(void) mi_attr_noexcept;

// 获取当前线程的唯一 ID。
#if defined(MI_PRIM_THREAD_ID)

static inline mi_threadid_t _mi_prim_thread_id(void) mi_attr_noexcept {
  return MI_PRIM_THREAD_ID();  // 例如被 CPython 的无 GIL 构建使用（见 python/cpython#115488）
}

#elif defined(_WIN32)

static inline mi_threadid_t _mi_prim_thread_id(void) mi_attr_noexcept {
  // Windows：适用于 32 位和 64 位的 Intel 与 ARM
  return (uintptr_t)NtCurrentTeb();
}

#elif MI_USE_BUILTIN_THREAD_POINTER

static inline mi_threadid_t _mi_prim_thread_id(void) mi_attr_noexcept {
  // 在大多数 Unix 系平台上配合新编译器均可使用
  return (uintptr_t)__builtin_thread_pointer();
}

#elif MI_HAS_TLS_SLOT

static inline mi_threadid_t _mi_prim_thread_id(void) mi_attr_noexcept {
  #if defined(__BIONIC__)
    // issue #384、#495：在 Bionic libc（Android）上，槽位 1 存放线程 ID
    // 参考：https://github.com/aosp-mirror/platform_bionic/blob/c44b1d0676ded732df4b3b21c5f798eacae93228/libc/platform/bionic/tls_defines.h#L86
    return (uintptr_t)mi_prim_tls_slot(1);
  #else
    // 在我们的其他目标平台上，槽位 0 存放线程 ID
    // glibc: https://sourceware.org/git/?p=glibc.git;a=blob_plain;f=sysdeps/x86_64/nptl/tls.h
    // apple: https://github.com/apple/darwin-xnu/blob/main/libsyscall/os/tsd.h#L36
    return (uintptr_t)mi_prim_tls_slot(0);
  #endif
}

#else

// 否则使用可移植的 C 实现，取线程局部变量的地址（在大多数平台上仍然非常快）。
static inline mi_threadid_t _mi_prim_thread_id(void) mi_attr_noexcept {
  return (uintptr_t)&_mi_heap_default;
}

#endif



/* ----------------------------------------------------------------------------------------
获取线程局部的默认堆：`_mi_prim_get_default_heap()`

该函数在此内联实现，因为它位于分配函数的快速路径上。

在大多数平台（Windows、Linux、FreeBSD、NetBSD 等）上，它仅返回
一个 __thread 局部变量（`_mi_heap_default`）。使用 initial-exec TLS 模型时，
可确保该存储始终可用（在线程栈上分配）。

但在某些平台上，当重载 `malloc` 时无法这样做，因为底层的 TLS 实现（或加载器）
在首次访问时会调用自身的 `malloc` 并导致递归。我们尝试以高效方式规避：
- macOSX：使用操作系统分配的空闲 TLS 槽（MI_TLS_SLOT）。在 OSX 上，
          加载器甚至会在模块初始化之前调用 `malloc`。
- OpenBSD：使用 pthread 块中的空闲槽位（MI_TLS_PTHREAD_SLOT_OFS）。
- DragonFly：默认实现可工作，但相较 FreeBSD 似乎较慢（参见 PR #323）
------------------------------------------------------------------------------------------- */

static inline mi_heap_t* mi_prim_get_default_heap(void);

#if defined(MI_MALLOC_OVERRIDE)
#if defined(__APPLE__) // macOS
  #define MI_TLS_SLOT               89  // 看起来未被使用？
  // 其他可能的空闲槽包括 9、29、__PTK_FRAMEWORK_JAVASCRIPTCORE_KEY4 (94)、__PTK_FRAMEWORK_GC_KEY9 (112) 与 __PTK_FRAMEWORK_OLDGC_KEY9 (89)
  // 参见 <https://github.com/rweichler/substrate/blob/master/include/pthread_machdep.h>
#elif defined(__OpenBSD__)
  // 使用名称结尾的字节；若名称长度超过 23 会出错（pthread 规定为 16）
  // 参见 <https://github.com/openbsd/src/blob/master/lib/libc/include/thread_private.h#L371>
  #define MI_TLS_PTHREAD_SLOT_OFS   (6*sizeof(int) + 4*sizeof(void*) + 24)
  // #elif defined(__DragonFly__)
  // #warning "mimalloc 在 DragonFly 上尚未正常工作。"
  // #define MI_TLS_PTHREAD_SLOT_OFS   (4 + 1*sizeof(void*))  // `uniqueid` 偏移（gdb 也会使用？）<https://github.com/DragonFlyBSD/DragonFlyBSD/blob/master/lib/libthread_xu/thread/thr_private.h#L458>
#elif defined(__ANDROID__)
  // 参见 issue #381
  #define MI_TLS_PTHREAD
#endif
#endif


#if MI_TLS_SLOT
# if !defined(MI_HAS_TLS_SLOT)
#  error "trying to use a TLS slot for the default heap, but the mi_prim_tls_slot primitives are not defined"
# endif

static inline mi_heap_t* mi_prim_get_default_heap(void) {
  mi_heap_t* heap = (mi_heap_t*)mi_prim_tls_slot(MI_TLS_SLOT);
  #if MI_HAS_TLS_SLOT == 1   // 检查 TLS 槽是否已初始化
  if mi_unlikely(heap == NULL) {
    #ifdef __GNUC__
    __asm(""); // 防止条件加载 _mi_heap_empty 的地址
    #endif
    heap = (mi_heap_t*)&_mi_heap_empty;
  }
  #endif
  return heap;
}

#elif defined(MI_TLS_PTHREAD_SLOT_OFS)

static inline mi_heap_t** mi_prim_tls_pthread_heap_slot(void) {
  pthread_t self = pthread_self();
  #if defined(__DragonFly__)
  if (self==NULL) return NULL;
  #endif
  return (mi_heap_t**)((uint8_t*)self + MI_TLS_PTHREAD_SLOT_OFS);
}

static inline mi_heap_t* mi_prim_get_default_heap(void) {
  mi_heap_t** pheap = mi_prim_tls_pthread_heap_slot();
  if mi_unlikely(pheap == NULL) return _mi_heap_main_get();
  mi_heap_t* heap = *pheap;
  if mi_unlikely(heap == NULL) return (mi_heap_t*)&_mi_heap_empty;
  return heap;
}

#elif defined(MI_TLS_PTHREAD)

extern mi_decl_hidden pthread_key_t _mi_heap_default_key;
static inline mi_heap_t* mi_prim_get_default_heap(void) {
  mi_heap_t* heap = (mi_unlikely(_mi_heap_default_key == (pthread_key_t)(-1)) ? _mi_heap_main_get() : (mi_heap_t*)pthread_getspecific(_mi_heap_default_key));
  return (mi_unlikely(heap == NULL) ? (mi_heap_t*)&_mi_heap_empty : heap);
}

#else // 默认情况下使用线程局部变量；适用于大多数平台。

static inline mi_heap_t* mi_prim_get_default_heap(void) {
  #if defined(MI_TLS_RECURSE_GUARD)
  if (mi_unlikely(!_mi_process_is_initialized)) return _mi_heap_main_get();
  #endif
  return _mi_heap_default;
}

#endif  // mi_prim_get_default_heap()


#endif  // MIMALLOC_PRIM_H
