<#
.SYNOPSIS
    Run clang-tidy on SeaEngine sources.

.DESCRIPTION
    By default only C++ files changed relative to -Base are checked, and only
    diagnostics on the changed lines are reported. This keeps the existing
    naming backlog from blocking new work.

    Use -Files to audit whole files, or -All to audit every tracked project
    .cpp (headers are checked through their includers).

    The build directory must already contain compile_commands.json.

.PARAMETER Base
    Git revision used for the changed-file diff. Defaults to HEAD (working
    tree changes). For CI use something like origin/main...HEAD.

.PARAMETER BuildDir
    CMake build directory that contains compile_commands.json.
    Defaults to build/windows.

.PARAMETER Files
    Explicit files to check in full. Headers are checked through a .cpp that
    includes them.

.PARAMETER All
    Check every tracked project .cpp in full.

.PARAMETER ClangTidy
    Explicit path to clang-tidy.exe. Otherwise PATH and common LLVM/VS
    locations are searched.

.PARAMETER NoWarningsAsErrors
    Report violations but do not fail on readability-identifier-naming.

.PARAMETER DryRun
    Print what would be checked without running clang-tidy.

.EXAMPLE
    .\scripts\tidy.ps1

.EXAMPLE
    .\scripts\tidy.ps1 -Base origin/main...HEAD

.EXAMPLE
    .\scripts\tidy.ps1 -Files seaengine/src/scenes/main_scene.cpp
#>
[CmdletBinding()]
param(
    [string]$Base = "HEAD",
    [string]$BuildDir = "build/windows",
    [string[]]$Files = @(),
    [switch]$All,
    [string]$ClangTidy = "",
    [switch]$NoWarningsAsErrors,
    [switch]$DryRun
)

$ErrorActionPreference = "Stop"

function Get-RepoRoot
{
    $root = & git rev-parse --show-toplevel 2>$null
    if ($LASTEXITCODE -ne 0 -or -not $root)
    {
        throw "Not inside a git repository."
    }
    return $root.Trim()
}

function Find-ClangTidy
{
    param([string]$Explicit)

    if ($Explicit)
    {
        if (-not (Test-Path -LiteralPath $Explicit))
        {
            throw "clang-tidy not found: $Explicit"
        }
        return (Resolve-Path -LiteralPath $Explicit).Path
    }

    $command = Get-Command clang-tidy -ErrorAction SilentlyContinue
    if ($command)
    {
        return $command.Source
    }

    $patterns = @(
        "$env:ProgramFiles\Microsoft Visual Studio\*\*\VC\Tools\Llvm\x64\bin\clang-tidy.exe",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\*\*\VC\Tools\Llvm\x64\bin\clang-tidy.exe",
        "$env:ProgramFiles\LLVM\bin\clang-tidy.exe",
        "C:\tools\LLVM\bin\clang-tidy.exe"
    )
    foreach ($pattern in $patterns)
    {
        $found = Get-ChildItem -Path $pattern -ErrorAction SilentlyContinue |
            Sort-Object FullName -Descending |
            Select-Object -First 1
        if ($found)
        {
            return $found.FullName
        }
    }

    throw "clang-tidy not found. Put it on PATH or pass -ClangTidy <path>."
}

function Get-ProjectRelativePath
{
    param([string]$Root, [string]$Path)

    $rootFull = (Resolve-Path -LiteralPath $Root).Path.TrimEnd('\')
    $full = [System.IO.Path]::GetFullPath($Path)
    if (-not $full.StartsWith($rootFull, [System.StringComparison]::OrdinalIgnoreCase))
    {
        return $null
    }

    $relative = $full.Substring($rootFull.Length).TrimStart([char[]]@('\', '/'))
    return $relative.Replace('\', '/')
}

function Test-ProjectFile
{
    param([string]$Rel)

    if (-not $Rel)
    {
        return $false
    }
    if ($Rel -notmatch '^(ncore|seaengine|tools)/')
    {
        return $false
    }
    if ($Rel -match '(^|/)(external|generated|build|legacy|graphify-out|\.git)(/|$)')
    {
        return $false
    }
    return $Rel -match '\.(cpp|cc|cxx|h|hpp|inl)$'
}

function Test-SourceFile
{
    param([string]$Rel)
    return $Rel -match '\.(cpp|cc|cxx)$'
}

function Get-ChangedFiles
{
    param([string]$Root, [string]$BaseRef)

    $diff = & git -C $Root diff --name-only --diff-filter=ACMR $BaseRef -- `
        '*.cpp' '*.cc' '*.cxx' '*.h' '*.hpp' '*.inl'
    if ($LASTEXITCODE -ne 0)
    {
        throw "git diff failed for base '$BaseRef'."
    }

    $untracked = & git -C $Root ls-files --others --exclude-standard -- `
        '*.cpp' '*.cc' '*.cxx' '*.h' '*.hpp' '*.inl'

    $result = @()
    foreach ($rel in @($diff) + @($untracked))
    {
        $rel = $rel.Trim().Replace('\', '/')
        if (Test-ProjectFile $rel)
        {
            $result += $rel
        }
    }

    return @($result | Sort-Object -Unique)
}

function Get-ChangedLineRanges
{
    param([string]$Root, [string]$BaseRef, [string]$Rel)

    & git -C $Root ls-files --error-unmatch -- $Rel 2>$null | Out-Null
    if ($LASTEXITCODE -ne 0)
    {
        $path = Join-Path $Root $Rel
        $count = @(Get-Content -LiteralPath $path -ErrorAction SilentlyContinue).Count
        if ($count -gt 0)
        {
            return [pscustomobject]@{ Start = 1; End = $count }
        }
        return @()
    }

    $ranges = New-Object System.Collections.Generic.List[object]
    $diff = & git -C $Root diff --unified=0 $BaseRef -- $Rel
    foreach ($line in $diff)
    {
        if ($line -match '^@@ -[0-9]+(?:,[0-9]+)? \+([0-9]+)(?:,([0-9]+))? @@')
        {
            $start = [int]$Matches[1]
            $count = 1
            if ($Matches[2])
            {
                $count = [int]$Matches[2]
            }
            if ($count -gt 0)
            {
                $ranges.Add([pscustomobject]@{ Start = $start; End = $start + $count - 1 })
            }
        }
    }

    return $ranges.ToArray()
}

function Find-Includer
{
    param([string]$Root, [string]$RelHeader)

    $name = Split-Path -Path $RelHeader -Leaf
    $candidates = & git -C $Root grep -l -F -- $name -- '*.cpp' '*.cc' '*.cxx' 2>$null
    if ($LASTEXITCODE -ne 0)
    {
        return $null
    }

    foreach ($candidate in @($candidates))
    {
        $rel = $candidate.Trim().Replace('\', '/')
        if (Test-ProjectFile $rel)
        {
            return $rel
        }
    }

    return $null
}

function New-LineFilter
{
    param(
        [string]$Root,
        [string]$Rel,
        [object[]]$Ranges
    )

    $abs = (Join-Path $Root $Rel).Replace('/', '\')
    $names = @(
        $abs,
        $abs.Replace('\', '/'),
        $Rel,
        $Rel.Replace('/', '\')
    ) | Select-Object -Unique

    $lines = (($Ranges | ForEach-Object { "[$($_.Start),$($_.End)]" }) -join ',')
    $entries = foreach ($name in $names)
    {
        $escaped = $name.Replace('\', '\\').Replace('"', '\"')
        '{"name":"' + $escaped + '","lines":[' + $lines + ']}'
    }

    return '[' + ($entries -join ',') + ']'
}

$root = Get-RepoRoot
Set-Location -LiteralPath $root

$tidy = Find-ClangTidy $ClangTidy
$buildPath = $BuildDir
if (-not [System.IO.Path]::IsPathRooted($buildPath))
{
    $buildPath = Join-Path $root $buildPath
}
if (-not (Test-Path -LiteralPath $buildPath))
{
    throw "Build directory not found: $buildPath"
}
$buildPath = (Resolve-Path -LiteralPath $buildPath).Path
if (-not (Test-Path -LiteralPath (Join-Path $buildPath 'compile_commands.json')))
{
    throw "compile_commands.json not found in $buildPath. Configure the build first."
}

$targets = New-Object System.Collections.Generic.List[object]

if ($Files.Count -gt 0)
{
    foreach ($file in $Files)
    {
        $rel = Get-ProjectRelativePath $root $file
        if (-not (Test-ProjectFile $rel))
        {
            throw "Not a project C++ file: $file"
        }

        $tu = $rel
        if (-not (Test-SourceFile $rel))
        {
            $tu = Find-Includer $root $rel
            if (-not $tu)
            {
                Write-Warning "No project .cpp includes $rel; skipping."
                continue
            }
        }

        $targets.Add([pscustomobject]@{
            DiagRel = $rel
            TuRel   = $tu
            Ranges  = @()
        })
    }
}
elseif ($All)
{
    $tracked = & git -C $root ls-files -- '*.cpp' '*.cc' '*.cxx'
    foreach ($rel in @($tracked))
    {
        if (-not (Test-ProjectFile $rel))
        {
            continue
        }
        if (-not (Test-Path -LiteralPath (Join-Path $root $rel)))
        {
            continue
        }
        $targets.Add([pscustomobject]@{
            DiagRel = $rel
            TuRel   = $rel
            Ranges  = @()
        })
    }
}
else
{
    foreach ($rel in (Get-ChangedFiles $root $Base))
    {
        $ranges = @(Get-ChangedLineRanges $root $Base $rel)
        if ($ranges.Count -eq 0)
        {
            continue
        }

        $tu = $rel
        if (-not (Test-SourceFile $rel))
        {
            $tu = Find-Includer $root $rel
            if (-not $tu)
            {
                Write-Warning "No project .cpp includes $rel; skipping."
                continue
            }
        }

        $targets.Add([pscustomobject]@{
            DiagRel = $rel
            TuRel   = $tu
            Ranges  = $ranges
        })
    }
}

if ($targets.Count -eq 0)
{
    Write-Host "No project C++ files to check." -ForegroundColor Green
    exit 0
}

$targets = @($targets | Sort-Object TuRel, DiagRel)

if ($DryRun)
{
    foreach ($target in $targets)
    {
        $lines = if ($target.Ranges.Count -gt 0)
        {
            ($target.Ranges | ForEach-Object { "$($_.Start)-$($_.End)" }) -join ','
        }
        else
        {
            'all'
        }
        Write-Host "$($target.DiagRel) -> $($target.TuRel) [$lines]"
    }
    exit 0
}

$failures = New-Object System.Collections.Generic.List[string]
foreach ($target in $targets)
{
    $tidyArgs = @('-p', $buildPath)
    if ($target.Ranges.Count -gt 0)
    {
        $filter = New-LineFilter -Root $root -Rel $target.DiagRel -Ranges $target.Ranges
        $tidyArgs += "--line-filter=$filter"
    }
    if (-not $NoWarningsAsErrors)
    {
        $tidyArgs += '--warnings-as-errors=readability-identifier-naming'
    }
    $tidyArgs += (Join-Path $root $target.TuRel).Replace('/', '\')

    if ($target.DiagRel -eq $target.TuRel)
    {
        Write-Host "tidy: $($target.DiagRel)" -ForegroundColor Cyan
    }
    else
    {
        Write-Host "tidy: $($target.DiagRel) (via $($target.TuRel))" -ForegroundColor Cyan
    }

    & $tidy @tidyArgs
    if ($LASTEXITCODE -ne 0)
    {
        $failures.Add($target.DiagRel)
    }
}

if ($failures.Count -gt 0)
{
    Write-Host ""
    Write-Host "clang-tidy reported problems in:" -ForegroundColor Red
    foreach ($failure in ($failures | Sort-Object -Unique))
    {
        Write-Host "  $failure" -ForegroundColor Red
    }
    exit 1
}

Write-Host "clang-tidy passed." -ForegroundColor Green
