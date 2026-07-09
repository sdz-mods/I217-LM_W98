/* intrlck.c - VC6 lacks the _InterlockedOr intrinsic and didn't inline
 * _InterlockedExchange, so it emits calls to __InterlockedOr@8 /
 * __InterlockedExchange@8. Provide them as __stdcall asm functions (the
 * stdcall decoration of "_InterlockedXxx" is exactly "__InterlockedXxx@8").
 * No headers here, to avoid clashing with any intrinsic declarations. */

__declspec(naked) long __stdcall _InterlockedExchange(long volatile *Target, long Value)
{
    __asm {
        mov  ecx, dword ptr [esp+4]     ; Target
        mov  eax, dword ptr [esp+8]     ; Value (returns old value in eax)
        lock xchg dword ptr [ecx], eax
        ret  8
    }
}

__declspec(naked) long __stdcall _InterlockedOr(long volatile *Target, long Value)
{
    __asm {
        push ebx
        mov  ecx, dword ptr [esp+8]     ; Target
        mov  edx, dword ptr [esp+12]    ; Value
io_retry:
        mov  eax, dword ptr [ecx]       ; old value
        mov  ebx, eax
        or   ebx, edx
        lock cmpxchg dword ptr [ecx], ebx
        jnz  io_retry
        pop  ebx
        ret  8                          ; returns old value in eax
    }
}
