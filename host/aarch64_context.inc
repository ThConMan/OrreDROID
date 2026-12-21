/* ARM64 cooperative context switching for Apple and Android. */
#ifdef __APPLE__
#define COLO_ASM_PREFIX "_"
#else
#define COLO_ASM_PREFIX ""
#endif

/* colo_ctx_swap(from, to): save the callee-saved registers (x19-x30, d8-d15) on the stack, store
 * sp in from, load to's. */
__asm__(
    ".text\n"
    ".p2align 2\n"
    ".globl " COLO_ASM_PREFIX "colo_ctx_swap\n"
    COLO_ASM_PREFIX "colo_ctx_swap:\n"
    "  sub sp, sp, #160\n"
    "  stp x19, x20, [sp, #0]\n  stp x21, x22, [sp, #16]\n  stp x23, x24, [sp, #32]\n"
    "  stp x25, x26, [sp, #48]\n  stp x27, x28, [sp, #64]\n  stp x29, x30, [sp, #80]\n"
    "  stp d8, d9, [sp, #96]\n  stp d10, d11, [sp, #112]\n  stp d12, d13, [sp, #128]\n  stp d14, d15, [sp, #144]\n"
    "  mov x9, sp\n  str x9, [x0]\n"
    "  ldr x9, [x1]\n  mov sp, x9\n"
    "  ldp x19, x20, [sp, #0]\n  ldp x21, x22, [sp, #16]\n  ldp x23, x24, [sp, #32]\n"
    "  ldp x25, x26, [sp, #48]\n  ldp x27, x28, [sp, #64]\n  ldp x29, x30, [sp, #80]\n"
    "  ldp d8, d9, [sp, #96]\n  ldp d10, d11, [sp, #112]\n  ldp d12, d13, [sp, #128]\n  ldp d14, d15, [sp, #144]\n"
    "  add sp, sp, #160\n"
    "  ret\n"
    /* a new context's first switch returns here, with the function in x19, its argument in x20 */
    COLO_ASM_PREFIX "colo_ctx_start:\n"
    "  mov x0, x20\n"
    "  blr x19\n"
    "  brk #1\n");
extern char colo_ctx_start[] __asm__(COLO_ASM_PREFIX "colo_ctx_start");

void colo_ctx_make(ColoCtx* c, gptr stack, u32 size, void (*fn)(void*), void* arg)
{
    uintptr_t top = ((uintptr_t)G(stack) + size) & ~(uintptr_t)15;
    u64* sp = (u64*)(top - 160);
    memset(sp, 0, 160);
    sp[0] = (u64)(uintptr_t)fn;                 /* x19 */
    sp[1] = (u64)(uintptr_t)arg;                /* x20 */
    sp[11] = (u64)(uintptr_t)colo_ctx_start;    /* x30: the first switch's return */
    c->sp = sp;
}

#undef COLO_ASM_PREFIX
