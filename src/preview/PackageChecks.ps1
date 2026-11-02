param([Parameter(Mandatory = $true)][string]$BuildDirectory)

$ErrorActionPreference = 'Stop'
$build = (Resolve-Path -LiteralPath $BuildDirectory).Path
$root = Join-Path $build ('package-checks-' + [Guid]::NewGuid().ToString('N'))
$program = Join-Path $root 'single exe'
$profile = Join-Path $root 'profile'
New-Item -ItemType Directory -Path $program, $profile -Force | Out-Null
$executable = Join-Path $program 'GlassDockbar.exe'
Copy-Item -LiteralPath (Join-Path $build 'dist/GlassDockbar.exe') -Destination $executable

function Require([bool]$Condition, [string]$Message) {
    if (-not $Condition) { throw $Message }
}

function FileHash([string]$Path) {
    $hash = [Security.Cryptography.SHA256]::Create()
    $file = [IO.File]::OpenRead($Path)
    try { return [BitConverter]::ToString($hash.ComputeHash($file)).Replace('-', '').ToLowerInvariant() }
    finally { $file.Dispose(); $hash.Dispose() }
}

function Start-Verification([string]$Name) {
    $process = Start-Process -FilePath $executable -ArgumentList '--verify' -WindowStyle Hidden -PassThru `
        -WorkingDirectory $program -RedirectStandardOutput (Join-Path $root ($Name + '.out.log')) `
        -RedirectStandardError (Join-Path $root ($Name + '.err.log'))
    $null = $process.Handle
    return $process
}

function Complete-Verification($Process, [int]$Expected = 0) {
    $null = $Process.Handle
    Require ($Process.WaitForExit(20000)) 'Packaged executable verification timed out.'
    Require ($Process.ExitCode -eq $Expected) "Unexpected verification exit code: $($Process.ExitCode)"
    $Process.Dispose()
}

if (-not ('GlassBundleCheck.NativeImage' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
namespace GlassBundleCheck {
    public static class NativeImage {
        [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
        public static extern IntPtr LoadLibraryExW(string path, IntPtr file, uint flags);
        [DllImport("kernel32.dll", CharSet=CharSet.Ansi, ExactSpelling=true)]
        public static extern IntPtr GetProcAddress(IntPtr module, string name);
        [DllImport("kernel32.dll")]
        public static extern bool FreeLibrary(IntPtr module);
    }
}
'@
}

$previousProfile = $env:LOCALAPPDATA
try {
    $env:LOCALAPPDATA = $profile
    $processes = @(1..4 | ForEach-Object { Start-Verification ('concurrent-' + $_) })
    foreach ($process in $processes) { Complete-Verification $process }
    $modules = @(
        @{Name='GlassDockbar.Hook.dll'; Export='DllGetClassObject'},
        @{Name='GlassExplorer.Hook.dll'; Export='ExplorerHook'},
        @{Name='GlassMenu.Hook.dll'; Export='MenuHook'}
    )
    $snapshots = @()
    foreach ($module in $modules) {
        $hash = FileHash (Join-Path $build $module.Name)
        $filename = [IO.Path]::GetFileNameWithoutExtension($module.Name) + '.' + $hash + '.dll'
        $cached = Join-Path $profile ('GlassDockbar/modules/' + $filename)
        Require ((FileHash $cached) -eq $hash) 'Embedded DLL differs from build output.'
        $image = [GlassBundleCheck.NativeImage]::LoadLibraryExW($cached, [IntPtr]::Zero, 1)
        Require ($image -ne [IntPtr]::Zero) 'Released DLL is not a loadable native image.'
        try {
            Require ([GlassBundleCheck.NativeImage]::GetProcAddress($image, $module.Export) -ne [IntPtr]::Zero) 'Required module export is missing.'
        } finally { [void][GlassBundleCheck.NativeImage]::FreeLibrary($image) }
        $snapshots += @{Path=$cached; Hash=$hash; Time=(Get-Item -LiteralPath $cached).LastWriteTimeUtc}
    }
    Require (@(Get-ChildItem -LiteralPath $program -File).Count -eq 1) 'Program directory must contain only the EXE.'
    Require (@(Get-ChildItem -LiteralPath (Join-Path $profile 'GlassDockbar/modules') -File).Count -eq 3) 'Concurrent publication left extra files.'
    Complete-Verification (Start-Verification 'repeated')
    foreach ($snapshot in $snapshots) {
        Require ((Get-Item -LiteralPath $snapshot.Path).LastWriteTimeUtc -eq $snapshot.Time) 'Valid cache should be reused.'
    }
    $sidecar = Join-Path $program 'GlassDockbar.Hook.dll'
    [IO.File]::WriteAllText($sidecar, 'unrelated old sidecar')
    Complete-Verification (Start-Verification 'old-sidecar')
    Remove-Item -LiteralPath $sidecar
    $damaged = $snapshots[0].Path
    $bytes = [IO.File]::ReadAllBytes($damaged)
    $bytes[$bytes.Length - 1] = $bytes[$bytes.Length - 1] -bxor 1
    [IO.File]::WriteAllBytes($damaged, $bytes)
    Complete-Verification (Start-Verification 'corrupt-cache') 1
    Require ((FileHash $damaged) -ne $snapshots[0].Hash) 'Corrupt cache must not be silently overwritten.'
    Remove-Item -LiteralPath $damaged
    Complete-Verification (Start-Verification 'recover-cache')
    Require ((FileHash $damaged) -eq $snapshots[0].Hash) 'Cache recovery differs from embedded module.'
    $snapshots | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $root 'modules.json')
    Write-Host 'PASS: EXE-only directory, four concurrent extractions, module hashes/exports, cache reuse, old sidecar isolation and corruption rejection.'
    Write-Host "Artifacts: $root"
} finally {
    $env:LOCALAPPDATA = $previousProfile
}
