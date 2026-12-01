param(
    [ValidateSet('Release', 'RelWithDebInfo')]
    [string]$Configuration = 'Release',
    [string]$BuildDirectory = 'out/build/vs2026-x64',
    [string]$PackageDirectory = 'out/package',
    [string]$CMake
)

$ErrorActionPreference = 'Stop'
$repository = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$buildRoot = [IO.Path]::GetFullPath((Join-Path $repository $BuildDirectory))
$packageRoot = [IO.Path]::GetFullPath((Join-Path $repository $PackageDirectory))
$allowedPackageRoot = [IO.Path]::GetFullPath((Join-Path $repository 'out/package'))
$allowedPackagePrefix = $allowedPackageRoot.TrimEnd([IO.Path]::DirectorySeparatorChar,
    [IO.Path]::AltDirectorySeparatorChar) + [IO.Path]::DirectorySeparatorChar

if (-not $CMake) {
    $cache = Join-Path $buildRoot 'CMakeCache.txt'
    $entry = Select-String -LiteralPath $cache -Pattern '^CMAKE_COMMAND:INTERNAL=(.+)$' | Select-Object -First 1
    if (-not $entry) { throw "CMake executable not recorded in: $cache" }
    $CMake = $entry.Matches[0].Groups[1].Value
}

if (-not $packageRoot.Equals($allowedPackageRoot, [StringComparison]::OrdinalIgnoreCase) -and
    -not $packageRoot.StartsWith($allowedPackagePrefix, [StringComparison]::OrdinalIgnoreCase)) {
    throw "PackageDirectory must remain under $allowedPackageRoot"
}

New-Item -ItemType Directory -Path $packageRoot -Force | Out-Null
for ($directory = Get-Item -LiteralPath $packageRoot; $directory.FullName -ne $repository;
     $directory = $directory.Parent) {
    if ($directory.Attributes -band [IO.FileAttributes]::ReparsePoint) {
        throw "PackageDirectory cannot pass through a junction or symlink: $($directory.FullName)"
    }
}

$stage = Join-Path $packageRoot ('stage-' + [Guid]::NewGuid().ToString('N'))
$zipPath = Join-Path $packageRoot 'VizRack-win-x64.zip'
$shaPath = "$zipPath.sha256"
New-Item -ItemType Directory -Path $stage | Out-Null
try {
    $destination = Join-Path $stage 'VizRack'
    & $CMake --install $buildRoot --config $Configuration --prefix $destination
    if ($LASTEXITCODE -ne 0) { throw "CMake install failed ($LASTEXITCODE): $buildRoot" }

    $stagedZip = Join-Path $stage 'VizRack-win-x64.zip'
    Compress-Archive -Path (Join-Path $destination '*') -DestinationPath $stagedZip -CompressionLevel Optimal
    $hash = (Get-FileHash -LiteralPath $stagedZip -Algorithm SHA256).Hash.ToLowerInvariant()
    Move-Item -LiteralPath $stagedZip -Destination $zipPath -Force
    [IO.File]::WriteAllText($shaPath, "$hash  VizRack-win-x64.zip`n", [Text.UTF8Encoding]::new($false))
} finally {
    $stageDirectory = Get-Item -LiteralPath $stage
    if ($stageDirectory.FullName -eq $stage -and $stageDirectory.Parent.FullName -eq $packageRoot -and
        -not ($stageDirectory.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        Remove-Item -LiteralPath $stage -Recurse -Force
    }
}

Write-Host "Portable ZIP:    $zipPath"
Write-Host "SHA-256:         $hash"
Write-Host "SHA-256 file:    $shaPath"
Write-Host 'No third-party plug-in binary or runtime data was included.'
