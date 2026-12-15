#pragma once
#include <stdint.h>
typedef struct AHardwareBuffer AHardwareBuffer;
typedef struct AHardwareBuffer_Desc { uint32_t width,height,layers,format; uint64_t usage; uint32_t stride,rfu0; uint64_t rfu1; } AHardwareBuffer_Desc;
enum { AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM = 1 };
enum : uint64_t { AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE = 1ULL<<8, AHARDWAREBUFFER_USAGE_GPU_COLOR_OUTPUT = 1ULL<<9 };
