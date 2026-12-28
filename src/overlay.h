#pragma once
// Zalozni kresleni: kdyz hra kresli stranou a na obrazovku obraz jen kopiruje, dokresli se az tesne pred zobrazenim.
#include <d3d9.h>
typedef HRESULT(__stdcall* EndSceneFn)(void*);
template <typename F> static bool DrawLate(IDirect3DDevice9* d, EndSceneFn end, F draw) {
  IDirect3DSurface9 *bb = 0, *rt = 0, *ds = 0; if (FAILED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) || !bb) return false; d->GetRenderTarget(0, &rt); d->GetDepthStencilSurface(&ds); D3DVIEWPORT9 vp{}; d->GetViewport(&vp); bool ok = false;
  d->SetDepthStencilSurface(0); if (SUCCEEDED(d->SetRenderTarget(0, bb))) { if (SUCCEEDED(d->BeginScene())) { ok = draw(); end(d); } if (rt) d->SetRenderTarget(0, rt); } d->SetDepthStencilSurface(ds); d->SetViewport(&vp);
  if (ds) ds->Release(); if (rt) rt->Release(); bb->Release(); return ok;
}
// Tri monitory (openRBRTriples) a VR (openRBRVR) neukazuji obrazovku hry, ale texty z vlastni vrstvy. Pred zobrazenim je prave ona cilem kresleni.
static int LayerMod() { static int m = -1; if (m < 0) m = GetModuleHandleA("openRBRTriples.dll") ? 1 : GetModuleHandleA("openRBRVR.dll") ? 2 : 0; return m; }
template <typename F> static bool DrawLayer(IDirect3DDevice9* d, EndSceneFn end, F draw) {
  IDirect3DSurface9* ds = 0; d->GetDepthStencilSurface(&ds); D3DVIEWPORT9 vp{}; d->GetViewport(&vp); d->SetDepthStencilSurface(0); bool ok = false; if (SUCCEEDED(d->BeginScene())) { ok = draw(); end(d); } d->SetDepthStencilSurface(ds); d->SetViewport(&vp); if (ds) ds->Release(); return ok;
}
// Popis obrazu do zaznamu, aby slo poznat, proc se nekresli
static void DescribeGfx(IDirect3DDevice9* d, char* o, size_t n, const char* how) {
  IDirect3DSurface9 *bb = 0, *rt = 0; D3DSURFACE_DESC a{}, b{}; if (SUCCEEDED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) && bb) bb->GetDesc(&a); if (SUCCEEDED(d->GetRenderTarget(0, &rt)) && rt) rt->GetDesc(&b);
  D3DDEVICE_CREATION_PARAMETERS c{}; d->GetCreationParameters(&c); IDirect3DSwapChain9* sc = 0; D3DPRESENT_PARAMETERS pp{}; if (SUCCEEDED(d->GetSwapChain(0, &sc)) && sc) { sc->GetPresentParameters(&pp); sc->Release(); }
  _snprintf(o, n - 1, "kresleni: %s, obrazovka %ux%u format %d vyhlazeni %d, cil %ux%u %s, okno %d, priznaky %lX, rezim %s", how, a.Width, a.Height, (int)a.Format, (int)a.MultiSampleType, b.Width, b.Height, bb == rt ? "stejny" : "JINY", (int)pp.Windowed, c.BehaviorFlags, LayerMod() == 1 ? "3 monitory" : LayerMod() == 2 ? "VR" : "bezny"); o[n - 1] = 0; if (bb) bb->Release(); if (rt) rt->Release();
}
