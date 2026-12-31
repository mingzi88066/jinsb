#ifndef KRW_VMSTATS_COMPAT_H
#define KRW_VMSTATS_COMPAT_H

#import <mach/mach_host.h>

// jinsb targets iOS 27, whose kernel uses the 104-word (0x68) vm_statistics64
// layout. Xcode 26.6 and older SDKs still declare the 62-word layout; the KRW
// code only treats the host_statistics64 copyout buffer as an opaque word
// array, so widen the user-space count and buffer size to match the kernel.
#if defined(HOST_VM_INFO64_COUNT) && (HOST_VM_INFO64_COUNT != 0x68)
#undef HOST_VM_INFO64_COUNT
#define HOST_VM_INFO64_COUNT 0x68
#define KRW_VMSTATS_SDK_WIDENED 1
#endif

#endif
