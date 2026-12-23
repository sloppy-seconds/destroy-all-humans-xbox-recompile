/*
 * Include after SDL's headers in every file that submits GPU work. While a VR session is live,
 * these SDL calls, which reach the Vulkan queue, take the lock dah_xr.c holds around the OpenXR
 * calls that also use it (see dah_xr.h). Without one they are the plain calls.
 *
 * SDL_CreateGPUTexture is here because SDL submits a layout change inside it. A leaf lock: no
 * other lock of ours is taken while it is held.
 */
#ifndef DAH_XR_GPU_H
#define DAH_XR_GPU_H

#ifdef DAH_HAVE_XR
void dah_xr_gpu_lock(void);
void dah_xr_gpu_unlock(void);

#define DAH_XR_LOCKED(type, call) \
    __extension__({ type r_; dah_xr_gpu_lock(); r_ = (call); dah_xr_gpu_unlock(); r_; })

#define SDL_SubmitGPUCommandBuffer(...) \
    DAH_XR_LOCKED(bool, (SDL_SubmitGPUCommandBuffer)(__VA_ARGS__))
#define SDL_SubmitGPUCommandBufferAndAcquireFence(...) \
    DAH_XR_LOCKED(SDL_GPUFence *, (SDL_SubmitGPUCommandBufferAndAcquireFence)(__VA_ARGS__))
#define SDL_CreateGPUTexture(...) \
    DAH_XR_LOCKED(SDL_GPUTexture *, (SDL_CreateGPUTexture)(__VA_ARGS__))
#define SDL_WaitForGPUIdle(...) \
    DAH_XR_LOCKED(bool, (SDL_WaitForGPUIdle)(__VA_ARGS__))
#define SDL_ClaimWindowForGPUDevice(...) \
    DAH_XR_LOCKED(bool, (SDL_ClaimWindowForGPUDevice)(__VA_ARGS__))
#define SDL_SetGPUSwapchainParameters(...) \
    DAH_XR_LOCKED(bool, (SDL_SetGPUSwapchainParameters)(__VA_ARGS__))
#define SDL_AcquireGPUSwapchainTexture(...) \
    DAH_XR_LOCKED(bool, (SDL_AcquireGPUSwapchainTexture)(__VA_ARGS__))
#endif

#endif
