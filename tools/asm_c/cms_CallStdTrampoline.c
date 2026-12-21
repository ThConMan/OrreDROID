/* The GS VM's native call: the function at lbl_8047AC38 with eight word arguments
 * (lbl_8047AC40) and eight float arguments (lbl_8047AC3C); read at their retail addresses. */
void colo_trace_native(unsigned int fn, unsigned int* args);
typedef unsigned int (*colo_vm_native)(unsigned int, unsigned int, unsigned int, unsigned int, unsigned int, unsigned int, unsigned int, unsigned int,
                                       float, float, float, float, float, float, float, float);
unsigned int cms_CallStdTrampoline(void)
{
    unsigned int fnaddr = *(volatile unsigned int*)0x8047AC38;
    unsigned int* a = (unsigned int*)*(volatile unsigned int*)0x8047AC40;
    float* f = (float*)*(volatile unsigned int*)0x8047AC3C;
    colo_vm_native fn = (colo_vm_native)fnaddr;
    colo_trace_native(fnaddr, a);
#ifdef COLO_WIN64
    /* the Microsoft convention assigns registers by position: the host lays the arguments
     * out in the native's parameter order (host/win32.c) */
    {
        extern unsigned int colo_vm_native_win64(unsigned int fn, unsigned int* args, float* fargs);
        (void)fn;
        return colo_vm_native_win64(fnaddr, a, f);
    }
#endif
    return fn(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7]);
}
