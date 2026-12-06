// GLM_ENABLE_EXPERIMENTAL is passed via target_compile_definitions in CMakeLists.txt.
// Do NOT redefine it here -- that causes -Wmacro-redefined with Clang.

#include "d3dx8core.h"
#include <cstdint>	// GeneralsX @bugfix Android port 16/09/2026 uint16_t/uint32_t
						// used by the surface helpers below.

// GeneralsZH-Android-Perf v0.2.1: surface blits go through the upstream
// d3dx8surface helpers (DXT decode, format conversion, sub-rect copy/scale).
// The GLI mip-generation path that used to live here only handled
// same-format copies and rejected every cross-format blit, which silently
// emptied the particle texture atlas on device (see D3DXLoadSurfaceFromSurface).
#include "d3dx8_surface.h"

HRESULT WINAPID3DXGetErrorStringA(HRESULT hr, LPSTR pBuffer, UINT BufferLen)
{
	return D3DERR_INVALIDCALL;
}

HRESULT WINAPI
D3DXCreateTexture(LPDIRECT3DDEVICE8 pDevice,
	UINT Width,
	UINT Height,
	UINT MipLevels,
	DWORD Usage,
	D3DFORMAT Format,
	D3DPOOL Pool,
	LPDIRECT3DTEXTURE8 *ppTexture)
{
	// GeneralsX @bugfix fbraz 04/05/2026 Headless replay can request texture creation before DX8 device initialization.
	if (ppTexture == nullptr || pDevice == nullptr)
	{
		if (ppTexture != nullptr)
		{
			*ppTexture = nullptr;
		}

		return D3DERR_INVALIDCALL;
	}

	return pDevice->CreateTexture(Width, Height, MipLevels, Usage, Format, Pool, ppTexture);
}

#include <iostream>

HRESULT WINAPI
D3DXCreateTextureFromFileExA(
	LPDIRECT3DDEVICE8 pDevice,
	LPCSTR pSrcFile,
	UINT Width,
	UINT Height,
	UINT MipLevels,
	DWORD Usage,
	D3DFORMAT Format,
	D3DPOOL Pool,

	DWORD Filter,
	DWORD MipFilter,
	D3DCOLOR ColorKey,
	D3DXIMAGE_INFO *pSrcInfo,
	PALETTEENTRY *pPalette,

	LPDIRECT3DTEXTURE8 *ppTexture)
{
	HRESULT hr;

	return D3DERR_INVALIDCALL;
}

// GeneralsZH-Android-Perf v0.2.1: rewired to the upstream d3dx8surface
// blit (d3dx8_surface.h). The previous implementation returned
// D3DERR_INVALIDCALL for every cross-format copy and ignored sub-rects,
// which silently emptied every particle-atlas cell (DXT source into an
// A8R8G8B8 page) and left v0.2 particles invisible on device.
// blitSurface covers the cases this engine needs: exact sub-rect copies,
// DXT1-5 decode into uncompressed destinations, format conversion, and
// scaling (2:1 box reduction for mip generation, bilinear otherwise).
// ColorKey is not applied (the previous implementation ignored it too;
// all callers pass 0).
namespace
{

d3dx8surface::Format MapD3DFormat(D3DFORMAT format)
{
	switch (format)
	{
		case D3DFMT_A8R8G8B8: return d3dx8surface::FMT_A8R8G8B8;
		case D3DFMT_X8R8G8B8: return d3dx8surface::FMT_X8R8G8B8;
		case D3DFMT_R8G8B8: return d3dx8surface::FMT_R8G8B8;
		case D3DFMT_R5G6B5: return d3dx8surface::FMT_R5G6B5;
		case D3DFMT_A1R5G5B5: return d3dx8surface::FMT_A1R5G5B5;
		case D3DFMT_X1R5G5B5: return d3dx8surface::FMT_X1R5G5B5;
		case D3DFMT_A4R4G4B4: return d3dx8surface::FMT_A4R4G4B4;
		case D3DFMT_X4R4G4B4: return d3dx8surface::FMT_X4R4G4B4;
		case D3DFMT_A8: return d3dx8surface::FMT_A8;
		case D3DFMT_L8: return d3dx8surface::FMT_L8;
		case D3DFMT_A8L8: return d3dx8surface::FMT_A8L8;
		case D3DFMT_DXT1: return d3dx8surface::FMT_DXT1;
		case D3DFMT_DXT2: return d3dx8surface::FMT_DXT2;
		case D3DFMT_DXT3: return d3dx8surface::FMT_DXT3;
		case D3DFMT_DXT4: return d3dx8surface::FMT_DXT4;
		case D3DFMT_DXT5: return d3dx8surface::FMT_DXT5;
		default: return d3dx8surface::FMT_UNKNOWN;
	}
}

d3dx8surface::Rect MapRect(const RECT *rect, UINT width, UINT height)
{
	d3dx8surface::Rect mapped;
	if (rect != nullptr)
	{
		mapped.left = rect->left < 0 ? 0u : (uint32_t)rect->left;
		mapped.top = rect->top < 0 ? 0u : (uint32_t)rect->top;
		mapped.right = rect->right < 0 ? 0u : (uint32_t)rect->right;
		mapped.bottom = rect->bottom < 0 ? 0u : (uint32_t)rect->bottom;
	}
	else
	{
		mapped.left = 0;
		mapped.top = 0;
		mapped.right = width;
		mapped.bottom = height;
	}
	if (mapped.right > width)
	{
		mapped.right = width;
	}
	if (mapped.bottom > height)
	{
		mapped.bottom = height;
	}
	return mapped;
}

} // namespace

HRESULT WINAPI
D3DXLoadSurfaceFromSurface(
	LPDIRECT3DSURFACE8 pDestSurface,
	CONST PALETTEENTRY *pDestPalette,
	CONST RECT *pDestRect,
	LPDIRECT3DSURFACE8 pSrcSurface,
	CONST PALETTEENTRY *pSrcPalette,
	CONST RECT *pSrcRect,
	DWORD Filter,
	D3DCOLOR ColorKey)
{
	if (pDestSurface == nullptr || pSrcSurface == nullptr)
	{
		return D3DERR_INVALIDCALL;
	}

	D3DSURFACE_DESC descSrc;
	D3DSURFACE_DESC descDest;
	pSrcSurface->GetDesc(&descSrc);
	pDestSurface->GetDesc(&descDest);

	const d3dx8surface::Format srcFmt = MapD3DFormat(descSrc.Format);
	const d3dx8surface::Format dstFmt = MapD3DFormat(descDest.Format);
	if (srcFmt == d3dx8surface::FMT_UNKNOWN || dstFmt == d3dx8surface::FMT_UNKNOWN)
	{
		static bool warned = false;
		if (!warned)
		{
			warned = true;
			fprintf(stderr, "[d3dx8] D3DXLoadSurfaceFromSurface: unsupported format src=%d dst=%d\n",
				(int)descSrc.Format, (int)descDest.Format);
		}
		return D3DERR_INVALIDCALL;
	}

	const d3dx8surface::Rect srcRect = MapRect(pSrcRect, descSrc.Width, descSrc.Height);
	const d3dx8surface::Rect destRect = MapRect(pDestRect, descDest.Width, descDest.Height);

	D3DLOCKED_RECT srcLock;
	D3DLOCKED_RECT destLock;
	if (FAILED(pSrcSurface->LockRect(&srcLock, NULL, 0)))
	{
		return D3DERR_INVALIDCALL;
	}
	if (FAILED(pDestSurface->LockRect(&destLock, NULL, 0)))
	{
		pSrcSurface->UnlockRect();
		return D3DERR_INVALIDCALL;
	}

	const bool ok = d3dx8surface::blitSurface(srcFmt, srcLock.pBits, (uint32_t)srcLock.Pitch, srcRect,
		dstFmt, destLock.pBits, (uint32_t)destLock.Pitch, destRect, false);

	pDestSurface->UnlockRect();
	pSrcSurface->UnlockRect();

	if (!ok)
	{
		static bool warned = false;
		if (!warned)
		{
			warned = true;
			fprintf(stderr, "[d3dx8] D3DXLoadSurfaceFromSurface: blit failed srcFmt=%d dstFmt=%d src=%ux%u dst=%ux%u\n",
				(int)descSrc.Format, (int)descDest.Format,
				(unsigned)descSrc.Width, (unsigned)descSrc.Height,
				(unsigned)descDest.Width, (unsigned)descDest.Height);
		}
		return D3DERR_INVALIDCALL;
	}

	return D3D_OK;
}

HRESULT WINAPI
D3DXGetErrorStringA(
	HRESULT hr,
	LPSTR pBuffer,
	UINT BufferLen)
{
	return D3DERR_INVALIDCALL;
}

// Taken and adopted from Wine 3.21
HRESULT WINAPI
D3DXFilterTexture(
	LPDIRECT3DBASETEXTURE8 pBaseTexture,
	CONST PALETTEENTRY *pPalette,
	UINT SrcLevel,
	DWORD Filter)
{
	HRESULT hr = D3DERR_INVALIDCALL;
	if (SrcLevel == D3DX_DEFAULT)
	{
		SrcLevel = 0;
	}
	else if (SrcLevel >= pBaseTexture->GetLevelCount())
	{
		return D3DERR_INVALIDCALL;
	}

	D3DRESOURCETYPE type;
	switch (type = pBaseTexture->GetType())
	{
		case D3DRTYPE_TEXTURE:
		{
			IDirect3DTexture8 *tex = (IDirect3DTexture8 *)pBaseTexture;
			IDirect3DSurface8 *topsurf, *mipsurf;
			D3DSURFACE_DESC desc;
			int i;

			tex->GetLevelDesc(SrcLevel, &desc);
			if (Filter == D3DX_DEFAULT)
			{
				Filter = D3DX_FILTER_BOX;
			}

			int Level = SrcLevel + 1;
			hr = tex->GetSurfaceLevel(SrcLevel, &topsurf);
			if (FAILED(hr))
			{
				return hr;
			}

			while (tex->GetSurfaceLevel(Level, &mipsurf) == D3D_OK)
			{
				// Copy the data
				D3DXLoadSurfaceFromSurface(mipsurf, NULL, NULL, topsurf, NULL, NULL, Filter, 0);

				// Release the surface
				mipsurf->Release();
				topsurf = mipsurf;

				Level++;
			}

			topsurf->Release();
			if (FAILED(hr))
			{
				return hr;
			}
		}
		return D3D_OK;
	}

	return D3D_OK;
}

HRESULT WINAPI
D3DXCreateCubeTexture(
	LPDIRECT3DDEVICE8 pDevice,
	UINT Size,
	UINT MipLevels,
	DWORD Usage,
	D3DFORMAT Format,
	D3DPOOL Pool,
	LPDIRECT3DCUBETEXTURE8 *ppCubeTexture)
{
	// Also unused by the game
	return D3DERR_INVALIDCALL;
}

HRESULT WINAPI
D3DXCreateVolumeTexture(
	LPDIRECT3DDEVICE8 pDevice,
	UINT Width,
	UINT Height,
	UINT Depth,
	UINT MipLevels,
	DWORD Usage,
	D3DFORMAT Format,
	D3DPOOL Pool,
	LPDIRECT3DVOLUMETEXTURE8 *ppVolumeTexture)
{
	// Used to create volume textures by the texture loader
	// Actually not used in the game
	return D3DERR_INVALIDCALL;
}

HRESULT WINAPI
D3DXAssembleShader(
	LPCVOID pSrcData,
	UINT SrcDataLen,
	DWORD Flags,
	LPD3DXBUFFER *ppConstants,
	LPD3DXBUFFER *ppCompiledShader,
	LPD3DXBUFFER *ppCompilationErrors)
{
	// Called to create water shader amongst other things
	// Code seems to be handle assembly failing
	return D3DERR_INVALIDCALL;
}

HRESULT WINAPI
D3DXAssembleShaderFromFileA(
	LPCSTR pSrcFile,
	DWORD Flags,
	LPD3DXBUFFER *ppConstants,
	LPD3DXBUFFER *ppCompiledShader,
	LPD3DXBUFFER *ppCompilationErrors)
{
	// Not required by the game
	return D3DERR_INVALIDCALL;
}

// Taken from Wine at ca46949
static UINT Get_TexCoord_Size_From_FVF(DWORD FVF, int tex_num)
{
    return (((((FVF) >> (16 + (2 * (tex_num)))) + 1) & 0x03) + 1);
}

UINT WINAPI D3DXGetFVFVertexSize(DWORD FVF)
{
    DWORD size = 0;
    UINT i;
    UINT numTextures = (FVF & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT;

    if (FVF & D3DFVF_NORMAL) size += sizeof(D3DVECTOR);
    if (FVF & D3DFVF_DIFFUSE) size += sizeof(DWORD);
    if (FVF & D3DFVF_SPECULAR) size += sizeof(DWORD);
    if (FVF & D3DFVF_PSIZE) size += sizeof(DWORD);

    switch (FVF & D3DFVF_POSITION_MASK)
    {
        case D3DFVF_XYZ:    size += sizeof(D3DVECTOR); break;
        case D3DFVF_XYZRHW: size += 4 * sizeof(FLOAT); break;
        case D3DFVF_XYZB1:  size += 4 * sizeof(FLOAT); break;
        case D3DFVF_XYZB2:  size += 5 * sizeof(FLOAT); break;
        case D3DFVF_XYZB3:  size += 6 * sizeof(FLOAT); break;
        case D3DFVF_XYZB4:  size += 7 * sizeof(FLOAT); break;
        case D3DFVF_XYZB5:  size += 8 * sizeof(FLOAT); break;
		// Not present in D3D8, thus uncommented
        //case D3DFVF_XYZW:   size += 4 * sizeof(FLOAT); break;
    }

    for (i = 0; i < numTextures; i++)
    {
        size += Get_TexCoord_Size_From_FVF(FVF, i) * sizeof(FLOAT);
    }

    return size;
}
