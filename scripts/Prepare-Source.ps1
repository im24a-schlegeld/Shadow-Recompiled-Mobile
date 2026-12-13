[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$source = Join-Path $root 'work/ShadowRecomp'
$commit = 'f9054fdda1be71f983050d337e64216f861cb01f'
function Run-Git([string[]]$Arguments) {
    & git @Arguments
    if ($LASTEXITCODE -ne 0) { throw "Git failed: $($Arguments -join ' ')" }
}
if (!(Test-Path (Join-Path $source '.git'))) {
    if (Test-Path $source) { throw 'Workspace already exists without Git metadata.' }
    New-Item -ItemType Directory -Force (Split-Path $source -Parent) | Out-Null
    Run-Git @('clone','--no-checkout','https://github.com/FoxWorkshop/ShadowRecomp.git',$source)
    Run-Git @('-C',$source,'config','core.longpaths','true')
    Run-Git @('-C',$source,'checkout','--detach',$commit)
}
$actual = (& git -C $source rev-parse HEAD | Out-String).Trim()
if ($LASTEXITCODE -ne 0 -or $actual -ne $commit) { throw 'Unexpected upstream revision. Use a new work directory.' }
Run-Git @('-C',$source,'-c','core.longpaths=true','submodule','update','--init','--recursive')
$overlay = Join-Path $root 'overlay'
foreach ($file in Get-ChildItem -LiteralPath $overlay -Recurse -File -Force) {
    $relative = $file.FullName.Substring($overlay.Length + 1)
    if ($relative -eq '.gitignore.mobile') { continue }
    $target = Join-Path $source $relative
    New-Item -ItemType Directory -Force (Split-Path $target -Parent) | Out-Null
    Copy-Item -LiteralPath $file.FullName -Destination $target -Force
}
$ignore = Join-Path $source '.git/info/exclude'
if (!(Select-String -LiteralPath $ignore -SimpleMatch '# Mobile local build inputs' -Quiet)) {
    Get-Content (Join-Path $overlay '.gitignore.mobile') | Add-Content -LiteralPath $ignore
}
Write-Host "Source workspace: $source"
