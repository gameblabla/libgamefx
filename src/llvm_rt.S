/* Runtime helpers that the v810-llvm-pcfx backend calls by name.
 *
 * compiler-rt's builtins are only built for v810-unknown-vb (no symbol
 * prefix); on v810-unknown-pcfx every C name gets GCC's leading "_", so
 * clang's call to __memcpy_wordaligned links against ___memcpy_wordaligned.
 * v810-gcc never calls it, so this object is inert in GCC builds.
 *
 * void *__memcpy_wordaligned(void *dst, const void *src, size_t n)
 *   r6 = dst, r7 = src, r8 = n (nonzero, multiple of 4); returns dst in r10.
 *   Clobbers only caller-saved registers (r1, r6-r8, r10).
 */
        .text
        .align  2
        .global ___memcpy_wordaligned
        .type   ___memcpy_wordaligned,@function
___memcpy_wordaligned:
        mov     r6, r1
.L_mcw_loop:
        ld.w    0[r7], r10
        add     4, r7
        st.w    r10, 0[r6]
        add     4, r6
        add     -4, r8          /* last flag-setting op before bnz */
        bnz     .L_mcw_loop
        mov     r1, r10
        jmp     [lp]
        .size   ___memcpy_wordaligned, .-___memcpy_wordaligned
