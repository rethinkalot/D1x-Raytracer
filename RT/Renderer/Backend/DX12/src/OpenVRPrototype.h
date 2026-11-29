#pragma once
struct ID3D12Resource;
struct D3D12_CPU_DESCRIPTOR_HANDLE;
struct ID3D12GraphicsCommandList;
struct RT_VRGraphicsState;
struct RT_VRGraphicsSettings;
namespace OpenVRPrototype {
RT_VRGraphicsState GraphicsState();
bool SaveGraphicsSettings(const RT_VRGraphicsSettings* settings);
void Init(bool gameDataReady=false);
void Shutdown();
bool Validate();
bool Active();
bool FixedMirrorCanvas();
float ObjectScale();
bool CapturingReticle();
void BeginReticle(float x, float y, float z);
void EndReticle();
void BeginFrame();
bool UIRenderTarget(ID3D12Resource** resource, D3D12_CPU_DESCRIPTOR_HANDLE* view);
void MarkUIDrawn();
bool RenderScene();
void Present();
void DesktopPacing(double presentMS,double fenceMS);
bool EyePass();
bool ReuseScene();
bool FirstEye();
// True while SteamVR's WaitGetPoses is pacing frames (game frame cap not needed).
bool CompositorPaced();
// Per-eye frame counter used to ping-pong that eye's temporal history targets.
unsigned long long EyeHistoryIndex();
bool FastSpatial();
bool HybridVisibility();
bool QueueEyeUploads();
ID3D12Resource* SharedTLAS();
void BeginEyeGpuTiming(ID3D12GraphicsCommandList* commands);
void EndEyeGpuTiming(ID3D12GraphicsCommandList* commands);
void ProjectionTangents(float* left, float* right, float* top, float* bottom);
// Full left-eye image of the last submitted stereo frame (after FSR and HUD),
// or nullptr when no stereo frame is available (menus, desktop, tests).
ID3D12Resource* ScreenshotImage();
}
