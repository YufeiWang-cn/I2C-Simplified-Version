/* Intentionally included once per active numeric setting by board_config.h.
 * #if uses intmax_t / uintmax_t. In C the same tokens may wrap in 32 bits
 * before a later division, even if both final values pass the range check.
 * Carry the preprocessor result into a C99 integer constant one bit at a
 * time. All accepted settings fit in 23 bits (max delay 4294967 ms).
 *
 * For a shifted unsigned all-ones mask, e.g. ~0U >> 30, #if retains 32
 * extra low ones. Accept the high half only if it matches the C value and
 * the wide result is a contiguous low-bit mask. Fixed masks are preferable.
 * This is a consistency check, not arbitrary-precision arithmetic. */
#if (WYF_INPUT) > 0xffffffffULL && \
    ((WYF_INPUT) & ((WYF_INPUT) + 1ULL)) == 0
/* A wrapped multiply or subtraction can produce the same bit pattern.
 * Limit the exception to simple complemented masks, shifts and division.
 * On toolchains without constant folding for these builtins, use UINT32_MAX. */
#if defined(__GNUC__) && !defined(__clang__)
#define WYF_TEXT_IMPL(x) #x
#define WYF_TEXT(x) WYF_TEXT_IMPL(x)
#define WYF_MASK_TEXT WYF_TEXT(WYF_INPUT)
#define WYF_MASK_OK (__builtin_strspn(WYF_MASK_TEXT, " ~()0123456789uUxXaAbBcCdDeEfF>/") == sizeof(WYF_MASK_TEXT) - 1 && \
                     __builtin_strcspn(WYF_MASK_TEXT, "~") < sizeof(WYF_MASK_TEXT) - 1)
#else
#define WYF_MASK_OK 0
#endif
#define WYF_WIDE ((WYF_INPUT) >> 32)
#else
#define WYF_MASK_OK 1
#define WYF_WIDE (WYF_INPUT)
#endif

#if WYF_WIDE < 0 || WYF_WIDE > 4294967
typedef char WYF_DIAGNOSTIC[-1];
#else
typedef char WYF_DIAGNOSTIC[WYF_MASK_OK && (uintmax_t)(WYF_INPUT) == (0U
#if WYF_WIDE & 1U
    + 1U
#endif
#if WYF_WIDE & 2U
    + 2U
#endif
#if WYF_WIDE & 4U
    + 4U
#endif
#if WYF_WIDE & 8U
    + 8U
#endif
#if WYF_WIDE & 16U
    + 16U
#endif
#if WYF_WIDE & 32U
    + 32U
#endif
#if WYF_WIDE & 64U
    + 64U
#endif
#if WYF_WIDE & 128U
    + 128U
#endif
#if WYF_WIDE & 256U
    + 256U
#endif
#if WYF_WIDE & 512U
    + 512U
#endif
#if WYF_WIDE & 1024U
    + 1024U
#endif
#if WYF_WIDE & 2048U
    + 2048U
#endif
#if WYF_WIDE & 4096U
    + 4096U
#endif
#if WYF_WIDE & 8192U
    + 8192U
#endif
#if WYF_WIDE & 16384U
    + 16384U
#endif
#if WYF_WIDE & 32768U
    + 32768U
#endif
#if WYF_WIDE & 65536U
    + 65536U
#endif
#if WYF_WIDE & 131072U
    + 131072U
#endif
#if WYF_WIDE & 262144U
    + 262144U
#endif
#if WYF_WIDE & 524288U
    + 524288U
#endif
#if WYF_WIDE & 1048576U
    + 1048576U
#endif
#if WYF_WIDE & 2097152U
    + 2097152U
#endif
#if WYF_WIDE & 4194304U
    + 4194304U
#endif
) ? 1 : -1];
#endif

#undef WYF_WIDE
#undef WYF_MASK_OK
#undef WYF_MASK_TEXT
#undef WYF_TEXT
#undef WYF_TEXT_IMPL
#undef WYF_DIAGNOSTIC
#undef WYF_INPUT
