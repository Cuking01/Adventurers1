param([string]$BuildDir = "$PSScriptRoot/../build/win",
      [string]$Reference = "$PSScriptRoot/../build/vm-release/linux-float.txt")

$ErrorActionPreference = 'Stop'
$dir = (Resolve-Path $BuildDir).ProviderPath
$log = Join-Path $dir 'vm-results.txt'
$dump = Join-Path $dir 'windows-float.txt'

function Invoke-VmTest([string]$Program, [string[]]$Options) {
    Write-Output "Running $Program $Options"
    & (Join-Path $dir $Program) @Options
    if ($LASTEXITCODE -ne 0) { throw "$Program failed ($LASTEXITCODE)" }
}

& {
    Invoke-VmTest 'vm/vm_test.exe'
    Invoke-VmTest 'vm_replay_test.exe'
    Invoke-VmTest 'vm/vm_float_test.exe'
    if (Test-Path $Reference) {
        & (Join-Path $dir 'vm/vm_float_test.exe') --dump | Set-Content -Encoding ascii $dump
        if ($LASTEXITCODE -ne 0) { throw 'Float dump failed' }
        $expected = [IO.File]::ReadAllText((Resolve-Path $Reference).ProviderPath)
        $actual = [IO.File]::ReadAllText($dump)
        if ($actual.Replace("`r`n", "`n") -cne $expected.Replace("`r`n", "`n")) {
            throw 'Float dump differs from Linux'
        }
        Write-Output 'Float dump matches Linux'
    } else {
        Write-Output 'Linux reference unavailable, checked digest only'
    }
    Invoke-VmTest 'vm/vm_bench.exe'
    Invoke-VmTest 'vm/vm_cache_bench.exe' @('--limit-only')
    Write-Output 'All VM checks passed'
} | Tee-Object -FilePath $log
