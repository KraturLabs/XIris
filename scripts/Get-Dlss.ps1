[CmdletBinding()]
param([string]$Source = 'https://github.com/NVIDIA/DLSS.git')
# Fetches the parts of NVIDIA's DLSS SDK that XIris builds with and ships, into third_party\dlss (not in Git: NVIDIA's
# own licence applies to it, third_party\dlss\LICENSE.txt). About 200 MB.
$ErrorActionPreference = 'Stop'
$tag = 'v310.9.16'
$commit = '9981c6350dc58c0ce21f024fd65e31e851c31689'
$dest = Join-Path (Split-Path $PSScriptRoot -Parent) 'third_party\dlss'
if (Test-Path $dest) { throw "$dest is already there; delete it to fetch it again" }
git -c advice.detachedHead=false clone --quiet --depth 1 --branch $tag --filter=blob:none --sparse $Source $dest
if ($LASTEXITCODE) { throw 'git clone failed' }
git -C $dest sparse-checkout set include lib/Windows_x86_64/x64 lib/Windows_x86_64/rel
if ($LASTEXITCODE) { throw 'git sparse-checkout failed' }
$head = git -C $dest rev-parse HEAD
if ($head -ne $commit) { throw "$tag is commit $head, expected $commit" }
Write-Host "DLSS SDK $tag in $dest"
