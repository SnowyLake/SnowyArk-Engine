# Run from an initialized MSVC developer shell: powershell -NoProfile -File Tests/Build/MsvcDependencies.ps1.
$ErrorActionPreference = 'Stop'
$engineRoot = (Resolve-Path "$PSScriptRoot/../..").Path.Replace('\', '/')
$probeRoot = "$engineRoot/Build/DependencyProbeNative"
$source = "$probeRoot/source"
$utf8 = New-Object System.Text.UTF8Encoding($false)
$originalEncoding = [Console]::OutputEncoding
$originalLanguage = $env:VSLANG

function Write-Source([string]$Path, [string]$Text) {
    [System.IO.File]::WriteAllText($Path, $Text, $utf8)
}

function Run([string]$Program, [string[]]$Arguments) {
    $ErrorActionPreference = 'Continue'
    $output = & $Program @Arguments 2>&1 | Out-String
    if ($LASTEXITCODE -ne 0) {
        throw "$Program $Arguments`n$output"
    }
    return $output
}

function Assert-Rebuilt([string]$PreviousHash) {
    if ((Get-FileHash $object).Hash -eq $PreviousHash) {
        throw "Consumer was not rebuilt in the first build: $build"
    }
    if ((Get-FileHash $unrelated).Hash -ne $unrelatedHash -or (Get-Item $unrelated).LastWriteTimeUtc -ne $unrelatedTime) {
        throw "Unrelated object was rebuilt: $build"
    }
    $output = Run ninja @('-C', $build)
    if ($output -notmatch 'no work to do') {
        throw "Second build was not a no-op: $output"
    }
}

New-Item -ItemType Directory -Force "$source/headers with spaces" | Out-Null
Write-Source "$source/unrelated.cpp" "int unrelated() { return 7; }`n"
Write-Source "$source/CMakeLists.txt" @"
cmake_minimum_required(VERSION 3.24)
set(ENV{VSLANG} 1033)
project(DependencyProbe LANGUAGES CXX)
include("$engineRoot/CMake/MsvcDependencies.cmake")
set(generated "`${CMAKE_CURRENT_BINARY_DIR}/Generated/MixedCase.h")
add_custom_command(OUTPUT "`${generated}"
    COMMAND "`${CMAKE_COMMAND}" -E make_directory "`${CMAKE_CURRENT_BINARY_DIR}/Generated"
    COMMAND "`${CMAKE_COMMAND}" -E copy_if_different "`${CMAKE_CURRENT_SOURCE_DIR}/value.txt" "`${generated}"
    DEPENDS "`${CMAKE_CURRENT_SOURCE_DIR}/value.txt")
add_library(Probe OBJECT main.cpp unrelated.cpp "`${generated}")
target_compile_options(Probe PRIVATE /utf-8)
target_include_directories(Probe PRIVATE "`${CMAKE_CURRENT_SOURCE_DIR}/headers with spaces" "`${CMAKE_CURRENT_BINARY_DIR}/Generated")
"@

try {
    # The build launcher must override an explicitly Chinese caller environment.
    $env:VSLANG = '2052'
    foreach ($unicode in @($false, $true)) {
        $headerName = if ($unicode) { [string][char]0x503c + '.h' } else { 'Value.h' }
        $header = "$source/headers with spaces/$headerName"
        Write-Source "$source/main.cpp" "#include <$headerName>`n#include <MixedCase.h>`nint value() { return VALUE + GENERATED_VALUE; }`n"
        $configurePages = if ($unicode) { @(65001) } else { @(936, 65001) }
        foreach ($configuration in @('Debug', 'Release')) {
            foreach ($responseFile in @($false, $true)) {
                foreach ($configurePage in $configurePages) {
                    $build = "$probeRoot/$configuration-rsp$responseFile-unicode$unicode-cp$configurePage"
                    Write-Source $header "#define VALUE 1`n"
                    Write-Source "$source/value.txt" "#define GENERATED_VALUE 1`n"
                    [Console]::OutputEncoding = [System.Text.Encoding]::GetEncoding($configurePage)
                    $responseOption = if ($responseFile) { '-DCMAKE_NINJA_FORCE_RESPONSE_FILE=ON' } else { '-UCMAKE_NINJA_FORCE_RESPONSE_FILE' }
                    Run cmake @('--fresh', '-S', $source, '-B', $build, '-G', 'Ninja', "-DCMAKE_BUILD_TYPE=$configuration", '-DCMAKE_CXX_COMPILER=cl', $responseOption) | Out-Null
                    $buildPages = if ($unicode) { @(65001) } elseif ($configurePage -eq 936) { @(65001, 936) } else { @(936, 65001) }
                    [Console]::OutputEncoding = [System.Text.Encoding]::GetEncoding($buildPages[0])
                    Run ninja @('-C', $build) | Out-Null
                    $object = "$build/CMakeFiles/Probe.dir/main.cpp.obj"
                    $unrelated = "$build/CMakeFiles/Probe.dir/unrelated.cpp.obj"
                    $unrelatedHash = (Get-FileHash $unrelated).Hash
                    $unrelatedTime = (Get-Item $unrelated).LastWriteTimeUtc
                    $value = 1
                    foreach ($buildPage in $buildPages) {
                        [Console]::OutputEncoding = [System.Text.Encoding]::GetEncoding($buildPage)
                        $before = (Get-FileHash $object).Hash
                        $value++
                        Write-Source $header "#define VALUE $value`n"
                        Run ninja @('-C', $build) | Out-Null
                        Assert-Rebuilt $before
                        $before = (Get-FileHash $object).Hash
                        Write-Source "$source/value.txt" "#define GENERATED_VALUE $value`n"
                        Run ninja @('-C', $build) | Out-Null
                        Assert-Rebuilt $before
                        $deps = Run ninja @('-C', $build, '-t', 'deps')
                        if ($deps -cnotmatch 'Generated[/\\]MixedCase.h' -or -not $deps.Contains($headerName)) {
                            throw "Missing or incorrectly encoded/cased dependency: $deps"
                        }
                    }
                    Write-Source $header "#error Expected compiler failure`n"
                    $failed = $false
                    try { Run ninja @('-C', $build) | Out-Null } catch {
                        if ($_ -notmatch 'Expected compiler failure') { throw }
                        $failed = $true
                    }
                    if (-not $failed) { throw "Compiler failure was hidden: $build" }
                    $before = (Get-FileHash $object).Hash
                    $value++
                    Write-Source $header "#define VALUE $value`n"
                    Run ninja @('-C', $build) | Out-Null
                    Assert-Rebuilt $before
                    Write-Host "Passed $configuration, response=$responseFile, Unicode=$unicode, configure CP$configurePage, build CP$($buildPages -join '/')."
                }
            }
        }
    }
}
finally {
    [Console]::OutputEncoding = $originalEncoding
    $env:VSLANG = $originalLanguage
}
