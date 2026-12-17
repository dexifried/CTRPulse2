param([string]$DevkitPro = 'C:\devkitPro')
$ErrorActionPreference = 'Stop'
$bash = Join-Path $DevkitPro 'msys2\usr\bin\bash.exe'
if (-not (Test-Path -LiteralPath $bash)) { throw 'Pass -DevkitPro with the devkitPro root containing msys2.' }
$old = $env:CTRPULSE_BUILD
try {
    $env:CTRPULSE_BUILD = (Join-Path $PSScriptRoot native)
    & $bash -lc 'cd "$(cygpath -u "$CTRPULSE_BUILD")" && make -j4'
    if ($LASTEXITCODE -ne 0) { throw 'The native build failed.' }
} finally {
    $env:CTRPULSE_BUILD = $old
}
$source = Join-Path $PSScriptRoot 'native\CTRPulse22.3dsx'
$dir = Join-Path $PSScriptRoot 'sd\3ds\CTRPulse22'
New-Item -ItemType Directory -Path $dir -Force | Out-Null
Copy-Item -LiteralPath $source -Destination $dir -Force
Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $dir 'CTRPulse22.3dsx')
