param(
    [Parameter(Mandatory = $true)][string]$Mo2Root,
    [Parameter(Mandatory = $true)][string]$ProfileName,
    [Parameter(Mandatory = $true)][string]$GameData,
    [Parameter(Mandatory = $true)][string]$OutputPlugin
)

$profilePath = Join-Path (Join-Path $Mo2Root 'profiles') $ProfileName
$modsRoot = Join-Path $Mo2Root 'mods'
$activePlugins = @{}
foreach ($line in Get-Content (Join-Path $profilePath 'plugins.txt')) {
    if ($line.StartsWith('*')) {
        $activePlugins[$line.Substring(1).Trim()] = $true
    }
}

$priorityByMod = @{}
$modPriority = 0
foreach ($line in Get-Content (Join-Path $profilePath 'modlist.txt')) {
    if ($line.StartsWith('+')) {
        $priorityByMod[$line.Substring(1).Trim()] = $modPriority
        $modPriority++
    }
}

$candidateFiles = @{}
$fileListing = & rg --files --no-ignore -g '*.esp' -g '*.esm' -g '*.esl' $modsRoot $GameData
foreach ($path in $fileListing) {
    $fullPath = [System.IO.Path]::GetFullPath($path)
    $leaf = [System.IO.Path]::GetFileName($fullPath)
    $ownerPriority = -1
    if ($fullPath.StartsWith($modsRoot, [System.StringComparison]::OrdinalIgnoreCase)) {
        $relative = [System.IO.Path]::GetRelativePath($modsRoot, $fullPath)
        $owner = $relative.Split([System.IO.Path]::DirectorySeparatorChar)[0]
        if (-not $priorityByMod.ContainsKey($owner)) { continue }
        $ownerPriority = $priorityByMod[$owner]
    }
    if (-not $candidateFiles.ContainsKey($leaf)) { $candidateFiles[$leaf] = @() }
    $candidateFiles[$leaf] += [pscustomobject]@{ Path = $fullPath; Priority = $ownerPriority }
}

$orderedSourcePaths = [System.Collections.Generic.List[string]]::new()
foreach ($line in Get-Content (Join-Path $profilePath 'loadorder.txt')) {
    $pluginName = $line.Trim()
    if (-not $activePlugins.ContainsKey($pluginName)) { continue }
    if (-not $candidateFiles.ContainsKey($pluginName)) {
        Write-Warning "Active plugin file not located: $pluginName"
        continue
    }
    $winner = $candidateFiles[$pluginName] | Sort-Object Priority | Select-Object -Last 1
    if ($winner) { $orderedSourcePaths.Add($winner.Path) }
}

$outputDirectory = Split-Path -Parent ([System.IO.Path]::GetFullPath($OutputPlugin))
New-Item -ItemType Directory -Force -Path $outputDirectory | Out-Null
$pathList = Join-Path $outputDirectory 'active-plugin-paths.txt'
$orderedSourcePaths | Set-Content -Encoding UTF8 $pathList
dotnet run --project (Join-Path $PSScriptRoot 'WaypointPluginBuilder.csproj') -- ([System.IO.Path]::GetFullPath($OutputPlugin)) $pathList
if ($LASTEXITCODE -ne 0) { throw "Waypoint plugin generation failed with exit code $LASTEXITCODE" }
Remove-Item -LiteralPath $pathList -Force
