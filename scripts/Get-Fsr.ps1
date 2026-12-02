[CmdletBinding()]
param([string]$Source = 'https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK.git')
# Fetches the parts of AMD's FidelityFX SDK that XIris builds with and ships, into third_party\fidelityfx (not in Git):
# the API's headers, and AMD's signed loader, upscaler (FSR), frame generation and Ray Regeneration (the denoiser) DLLs.
# About 100 MB. (An older copy without the denoiser: git -C third_party\fidelityfx sparse-checkout add
# /Kits/FidelityFX/denoisers/include/ /Kits/FidelityFX/signedbin/amd_fidelityfx_denoiser_dx12.dll)
$ErrorActionPreference = 'Stop'
$tag = 'v2.4.0'
$commit = '7539ae8b6568ad29ed78a753404351daf3b5cca7'
$dest = Join-Path (Split-Path $PSScriptRoot -Parent) 'third_party\fidelityfx'
if (Test-Path $dest) { throw "$dest is already there; delete it to fetch it again" }
git -c advice.detachedHead=false clone --quiet --depth 1 --branch $tag --filter=blob:none --no-checkout $Source $dest
if ($LASTEXITCODE) { throw 'git clone failed' }
git -C $dest sparse-checkout set --no-cone /3rdpartynotice.md /Kits/FidelityFX/docs/license.md /Kits/FidelityFX/api/include/ `
    /Kits/FidelityFX/upscalers/include/ /Kits/FidelityFX/framegeneration/include/ /Kits/FidelityFX/denoisers/include/ `
    /Kits/FidelityFX/signedbin/amd_fidelityfx_loader_dx12.dll /Kits/FidelityFX/signedbin/amd_fidelityfx_upscaler_dx12.dll `
    /Kits/FidelityFX/signedbin/amd_fidelityfx_framegeneration_dx12.dll /Kits/FidelityFX/signedbin/amd_fidelityfx_denoiser_dx12.dll
if ($LASTEXITCODE) { throw 'git sparse-checkout failed' }
git -C $dest checkout --quiet
if ($LASTEXITCODE) { throw 'git checkout failed' }
$head = git -C $dest rev-parse HEAD
if ($head -ne $commit) { throw "$tag is commit $head, expected $commit" }
Write-Host "FidelityFX SDK $tag in $dest"
