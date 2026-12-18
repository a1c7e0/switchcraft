#include "diagnostics_internal.h"
#include "platform.h"
#include <ffi.h>
#include <javaswitch/vmem.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

extern Result js_ffi_last_result(void);

static int diag_add(int a, int b) { return a + b; }
static double diag_mixed(int a, double b, uint64_t c) { return a + b + (double)c; }

static void diag_upcall(ffi_cif *c, void *result, void **args, void *context) {
    (void)c;
    *(int *)result = *(int *)args[0] + *(int *)context;
}

static void diag_mixed_upcall(ffi_cif *c, void *result, void **args, void *context) {
    (void)c;
    *(double *)result = *(int *)args[0] + *(double *)args[1] +
                        (double)*(uint64_t *)args[2] + *(double *)context;
}

static bool downcalls(void) {
    ffi_cif cif;
    ffi_type *types[] = {&ffi_type_sint32, &ffi_type_sint32};
    int a = 20, b = 22;
    void *args[] = {&a, &b};
    ffi_arg result = 0;
    ffi_status s = ffi_prep_cif(&cif, FFI_DEFAULT_ABI, 2, &ffi_type_sint32, types);
    if (s != FFI_OK) {
        sc_log("ffi_prep_cif=%d\n", s);
        return false;
    }
    ffi_call(&cif, FFI_FN(diag_add), &result, args);
    bool int_ok = (result == 42);
    sc_log("AAPCS64 integer downcall=%ld expected=42 %s\n", (long)result, int_ok ? "PASS" : "FAIL");

    ffi_type *mixed_types[] = {&ffi_type_sint32, &ffi_type_double, &ffi_type_uint64};
    double f = 1.5, out = 0.0;
    uint64_t wide = 20;
    void *mixed_args[] = {&a, &f, &wide};
    s = ffi_prep_cif(&cif, FFI_DEFAULT_ABI, 3, &ffi_type_double, mixed_types);
    if (s != FFI_OK) {
        sc_log("ffi mixed cif=%d\n", s);
        return false;
    }
    ffi_call(&cif, FFI_FN(diag_mixed), &out, mixed_args);
    bool mixed_ok = (out == 41.5);
    sc_log("AAPCS64 mixed integer/FP downcall=%.1f expected=41.5 %s\n", out, mixed_ok ? "PASS" : "FAIL");
    return int_ok && mixed_ok;
}

static bool closures(void) {
    ffi_cif cif;
    ffi_type *types[] = {&ffi_type_sint32};
    int context = 21;
    ffi_status s = ffi_prep_cif(&cif, FFI_DEFAULT_ABI, 1, &ffi_type_sint32, types);
    if (s != FFI_OK) return false;
    void *code = NULL;
    ffi_closure *rw = ffi_closure_alloc(sizeof(*rw), &code);
    if (!rw) {
        sc_log("ffi_closure_alloc unavailable: libnx Result=0x%x; no kernel modification attempted\n",
               js_ffi_last_result());
        return false;
    }
    sc_log("libffi closure allocated using libnx JIT RW/RX permissions\n");
    s = ffi_prep_closure_loc(rw, &cif, diag_upcall, &context, code);
    bool ok1 = false;
    if (s == FFI_OK) {
        int val = ((int (*)(int))code)(21);
        ok1 = (val == 42);
        sc_log("FFM-style upcall=%d expected=42 %s\n", val, ok1 ? "PASS" : "FAIL");
    } else {
        sc_log("ffi_prep_closure_loc=%d libnx Result=0x%x\n", s, js_ffi_last_result());
    }
    ffi_closure_free(rw);
    Result close1 = js_ffi_last_result();
    sc_log("jitClose Result=0x%x\n", close1);
    if (!ok1 || close1) return false;

    ffi_type *mixed_types[] = {&ffi_type_sint32, &ffi_type_double, &ffi_type_uint64};
    double bias = 0.5;
    s = ffi_prep_cif(&cif, FFI_DEFAULT_ABI, 3, &ffi_type_double, mixed_types);
    if (s != FFI_OK) return false;
    rw = ffi_closure_alloc(sizeof(*rw), &code);
    if (!rw) {
        sc_log("mixed closure allocation Result=0x%x\n", js_ffi_last_result());
        return false;
    }
    s = ffi_prep_closure_loc(rw, &cif, diag_mixed_upcall, &bias, code);
    bool ok2 = false;
    if (s == FFI_OK) {
        double value = ((double (*)(int, double, uint64_t))code)(20, 1.0, 20);
        ok2 = (value == 41.5);
        sc_log("mixed integer/FP upcall=%.1f expected=41.5 %s\n", value, ok2 ? "PASS" : "FAIL");
    } else {
        sc_log("mixed closure preparation=%d Result=0x%x\n", s, js_ffi_last_result());
    }
    ffi_closure_free(rw);
    Result close2 = js_ffi_last_result();
    sc_log("mixed jitClose Result=0x%x\n", close2);
    return ok2 && close2 == 0;
}

static js_vmem *pending_release;
static bool retry_release(void) {
    if (!pending_release) return true;
    uint32_t result = 0;
    js_vmem_status status = js_vmem_release(pending_release, &result);
    sc_log("retry vmem release status=%d Result=0x%x\n", status, result);
    if (status != JS_VMEM_OK) return false;
    pending_release = NULL;
    return true;
}

static bool release_region(js_vmem *region) {
    uint32_t result = 0;
    js_vmem_status status = js_vmem_release(region, &result);
    sc_log("vmem release status=%d Result=0x%x\n", status, result);
    if (status != JS_VMEM_OK) {
        pending_release = region;
        sc_log("reservation retained\n");
        return false;
    }
    return true;
}

static bool memory_probe(void) {
    if (!retry_release()) return false;
    js_vmem *region = NULL;
    uint32_t result = 0;
    js_vmem_status status = js_vmem_reserve(65536, &region);
    if (status != JS_VMEM_OK) {
        sc_log("vmem reserve failed: status=%d\n", status);
        return false;
    }
    sc_log("vmem reserved 65536 bytes at %p\n", js_vmem_address(region));
    bool ok = false;
    status = js_vmem_commit(region, &result);
    if (status == JS_VMEM_OK) {
        volatile unsigned char *p = js_vmem_address(region);
        p[0] = 0x5a;
        p[65535] = 0xa5;
        ok = (p[0] == 0x5a && p[65535] == 0xa5);
        sc_log("vmem commit and readback %s\n", ok ? "PASS" : "FAIL");
        status = js_vmem_uncommit(region, &result);
        sc_log("vmem uncommit status=%d Result=0x%x\n", status, result);
        if (status == JS_VMEM_OK) {
            status = js_vmem_commit(region, &result);
            sc_log("vmem recommit status=%d Result=0x%x\n", status, result);
            if (status != JS_VMEM_OK) ok = false;
        } else {
            ok = false;
        }
    } else {
        sc_log("vmem commit failed: status=%d Result=0x%x\n", status, result);
    }
    if (!release_region(region)) ok = false;
    return ok;
}

static bool partial_memory_probe(void) {
    if (!retry_release()) return false;
    js_vmem *region = NULL;
    uint32_t result = 0;
    js_vmem_status status = js_vmem_reserve_aligned(16384, 65536, &region);
    sc_log("partial vmem reserve size=16384 alignment=65536 status=%d\n", status);
    if (status != JS_VMEM_OK) return false;
    volatile unsigned char *p = js_vmem_address(region);
    bool aligned_ok = (((uintptr_t)p & 65535) == 0);
    sc_log("partial vmem address=%p aligned=%s\n", (void *)p, aligned_ok ? "PASS" : "FAIL");
    bool ok = aligned_ok;
    status = js_vmem_commit_range(region, 4096, 8192, &result);
    sc_log("partial vmem commit offset=4096 length=8192 status=%d Result=0x%x\n", status, result);
    if (status == JS_VMEM_OK) {
        p[4096] = 0x5a;
        p[12287] = 0xa5;
        bool read1 = (p[4096] == 0x5a && p[12287] == 0xa5);
        sc_log("partial mapped-page readback %s\n", read1 ? "PASS" : "FAIL");
        ok &= read1;
        status = js_vmem_protect_range(region, 4096, 8192, JS_VMEM_READ, &result);
        sc_log("partial protect R status=%d Result=0x%x\n", status, result);
        if (status == JS_VMEM_OK) {
            bool read2 = (p[4096] == 0x5a && p[12287] == 0xa5);
            sc_log("read-only readback %s\n", read2 ? "PASS" : "FAIL");
            ok &= read2;
        } else ok = false;
        status = js_vmem_protect_range(region, 4096, 8192, JS_VMEM_NONE, &result);
        sc_log("partial protect NONE status=%d Result=0x%x\n", status, result);
        ok &= (status == JS_VMEM_OK);
        status = js_vmem_protect_range(region, 4096, 8192, JS_VMEM_READ_WRITE, &result);
        sc_log("partial restore RW status=%d Result=0x%x\n", status, result);
        ok &= (status == JS_VMEM_OK);
        status = js_vmem_uncommit_range(region, 4096, 4096, &result);
        sc_log("partial uncommit first mapped page status=%d Result=0x%x\n", status, result);
        ok &= (status == JS_VMEM_OK);
        if (status == JS_VMEM_OK) {
            status = js_vmem_commit_range(region, 4096, 4096, &result);
            sc_log("partial recommit first page status=%d Result=0x%x\n", status, result);
            if (status == JS_VMEM_OK) {
                p[4096] = 0x3c;
                bool read3 = (p[4096] == 0x3c);
                sc_log("recommitted-page readback %s\n", read3 ? "PASS" : "FAIL");
                ok &= read3;
            } else ok = false;
        }
    } else {
        ok = false;
    }
    if (!release_region(region)) ok = false;
    return ok;
}

bool sc_ffi_vmem_run(void) {
    bool a = downcalls();
    bool b = closures();
    bool c = memory_probe();
    bool d = partial_memory_probe();
    sc_log("FFI/W^X/VMEM summary: downcalls=%s closures=%s vmem=%s partial=%s\n",
           a ? "PASS" : "FAIL", b ? "PASS" : "FAIL",
           c ? "PASS" : "FAIL", d ? "PASS" : "FAIL");
    return a && b && c && d;
}
