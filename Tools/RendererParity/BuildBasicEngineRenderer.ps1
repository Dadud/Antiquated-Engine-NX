param(
	[string]$PlatformToolset = '',
	[switch]$VerboseATMLoader,
	[switch]$ForceConfigure
)

$ErrorActionPreference = 'Stop'
$repositoryRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$buildPath = Join-Path $repositoryRoot 'build-engine-renderer-both-win32-root'
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vcpkgToolchain = Join-Path $env:LOCALAPPDATA 'vcpkg\scripts\buildsystems\vcpkg.cmake'

if (-not (Test-Path -LiteralPath $vswhere)) { throw "Visual Studio locator not found: $vswhere" }
if (-not (Test-Path -LiteralPath $vcpkgToolchain)) { throw "vcpkg CMake toolchain not found: $vcpkgToolchain" }

$vsInstall = (& $vswhere -latest -products '*' -property installationPath | Select-Object -First 1).Trim()
$msbuild = (& $vswhere -latest -products '*' -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1)
$latestMSVC = Get-ChildItem -Path (Join-Path $vsInstall 'VC\Tools\MSVC') -Directory -ErrorAction SilentlyContinue |
	Sort-Object Name -Descending | Select-Object -First 1
$vsCmake = Join-Path $vsInstall 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$cmakeCommand = Get-Command cmake.exe -ErrorAction SilentlyContinue
$cmake = if (Test-Path -LiteralPath $vsCmake) { $vsCmake } elseif ($cmakeCommand) { $cmakeCommand.Source } else { $null }

if (-not $msbuild) { throw 'MSBuild was not found in the selected Visual Studio installation.' }
if (-not $cmake) { throw 'CMake was not found in Visual Studio or PATH.' }
if (-not $PlatformToolset) {
	if (-not $latestMSVC -or $latestMSVC.Name -notmatch '^14\.(\d+)') { throw 'Could not determine the installed MSVC platform toolset.' }
	$PlatformToolset = 'v14' + [string][math]::Floor([int]$Matches[1] / 10)
}

$buildDirectories = @(Get-ChildItem -Path (Join-Path $repositoryRoot 'build-*') -Directory -ErrorAction SilentlyContinue |
	Sort-Object FullName)
$x86DxcCandidates = @((Join-Path $buildPath 'vcpkg_installed\x86-windows\tools\directx-dxc\dxc.exe')) + @($buildDirectories |
	ForEach-Object { Join-Path $_.FullName 'vcpkg_installed\x86-windows\tools\directx-dxc\dxc.exe' } |
	Where-Object { Test-Path -LiteralPath $_ -PathType Leaf })
$dxc = $x86DxcCandidates | Select-Object -Unique | Select-Object -First 1
if (-not $dxc) {
	$dxc = $buildDirectories |
		ForEach-Object { Join-Path $_.FullName 'vcpkg_installed\x64-windows\tools\directx-dxc\dxc.exe' } |
		Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } |
		Sort-Object |
		Select-Object -First 1
}
if (-not $dxc) {
	$dxcCommand = Get-Command dxc.exe -ErrorAction SilentlyContinue
	if ($dxcCommand) { $dxc = $dxcCommand.Source }
}
if (-not $dxc) { throw 'DXC was not found in an existing x86/x64 vcpkg build or on PATH. Configure the standalone renderer once or add DXC to PATH.' }

$cmakeHelp = & $cmake --help | Out-String
$vsMajor = [int]((& $vswhere -latest -products '*' -property installationVersion | Select-Object -First 1).Split('.')[0])
$generatorMatch = [regex]::Match($cmakeHelp, "Visual Studio $vsMajor \d{4}")
if (-not $generatorMatch.Success) { throw "CMake does not list a generator for Visual Studio $vsMajor." }
$generator = $generatorMatch.Value

$configureArgs = @(
	'-S', $repositoryRoot,
	'-B', $buildPath,
	'-G', $generator,
	'-A', 'Win32',
	'-DANTIQUE_ENABLE_DX12=ON',
	'-DANTIQUE_ENABLE_VULKAN=ON',
	'-DANTIQUE_BUILD_RENDERER_SAMPLE=OFF',
	"-DCMAKE_TOOLCHAIN_FILE=$vcpkgToolchain",
	'-DVCPKG_TARGET_TRIPLET=x86-windows',
	"-DDXC_EXECUTABLE=$dxc",
	'-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded$<$<CONFIG:Debug>:Debug>'
)
$cachePath = Join-Path $buildPath 'CMakeCache.txt'
$cacheText = if (Test-Path -LiteralPath $cachePath) { Get-Content -LiteralPath $cachePath -Raw } else { '' }
function Test-CMakeCacheValue([string]$Name, [string]$Expected)
{
	$match = [regex]::Match($cacheText, "(?m)^$([regex]::Escape($Name)):[^=]*=(.*)$")
	if (-not $match.Success) { return $false }
	$actualValue = $match.Groups[1].Value.Trim().Replace('/', '\')
	$expectedValue = $Expected.Trim().Replace('/', '\')
	return [string]::Equals($actualValue, $expectedValue, [StringComparison]::OrdinalIgnoreCase)
}
$cacheMatchesConfiguration =
	(Test-CMakeCacheValue 'CMAKE_GENERATOR' $generator) -and
	(Test-CMakeCacheValue 'CMAKE_GENERATOR_PLATFORM' 'Win32') -and
	(Test-CMakeCacheValue 'CMAKE_TOOLCHAIN_FILE' $vcpkgToolchain) -and
	(Test-CMakeCacheValue 'VCPKG_TARGET_TRIPLET' 'x86-windows') -and
	(Test-CMakeCacheValue 'ANTIQUE_ENABLE_DX12' 'ON') -and
	(Test-CMakeCacheValue 'ANTIQUE_ENABLE_VULKAN' 'ON') -and
	(Test-CMakeCacheValue 'ANTIQUE_BUILD_RENDERER_SAMPLE' 'OFF') -and
	(Test-CMakeCacheValue 'DXC_EXECUTABLE' $dxc)
if ($ForceConfigure -or -not $cacheMatchesConfiguration) {
	Write-Host "Configuring the combined Win32 DX12/Vulkan backend with $generator."
	& $cmake @configureArgs
	if ($LASTEXITCODE -ne 0) { throw "CMake configure failed with exit code $LASTEXITCODE." }
}
else {
	Write-Host 'Reusing the matching Win32 DX12/Vulkan CMake cache. Pass -ForceConfigure to rerun CMake and vcpkg.'
}

Write-Host 'Building the renderer library and Engine model shader formats.'
& $cmake --build $buildPath --config Debug --target AntiquatedRendererBackend EngineModelBasicShaders -- /m
if ($LASTEXITCODE -ne 0) { throw "Renderer build failed with exit code $LASTEXITCODE." }

$engineProject = Join-Path $repositoryRoot 'Pub\Projects\Engine.vcxproj'
$interfaceProject = Join-Path $repositoryRoot 'Pub\Projects\Interface.vcxproj'
$interfaceBuildArgs = @('/p:Configuration=Debug DX9', '/p:Platform=Win32', "/p:PlatformToolset=$PlatformToolset", '/m')
Write-Host "Building the Interface command sink with platform toolset $PlatformToolset."
& $msbuild $interfaceProject @interfaceBuildArgs
if ($LASTEXITCODE -ne 0) { throw "Interface build failed with exit code $LASTEXITCODE." }

Write-Host "Building the Engine with retained ATM source assets and platform toolset $PlatformToolset."
$engineBuildArgs = @('/p:Configuration=Debug DX9', '/p:Platform=Win32', "/p:PlatformToolset=$PlatformToolset", '/p:EngineRendererRetainCPUAssets=true', '/m')
if ($VerboseATMLoader) { $engineBuildArgs += '/p:EngineRendererLoaderVerbose=true' }
& $msbuild $engineProject @engineBuildArgs
if ($LASTEXITCODE -ne 0) { throw "Engine build failed with exit code $LASTEXITCODE." }

$basicEngineProject = Join-Path $repositoryRoot 'Samples\02_BasicEngine.vcxproj'
Write-Host "Building BasicEngine with platform toolset $PlatformToolset."
& $msbuild $basicEngineProject '/p:Configuration=Debug DX9' '/p:Platform=Win32' "/p:PlatformToolset=$PlatformToolset" '/p:EnableEngineRenderer=true' '/p:EnableEngineRendererVulkan=true' '/m'
if ($LASTEXITCODE -ne 0) { throw "BasicEngine build failed with exit code $LASTEXITCODE." }

Write-Host "Built $repositoryRoot\Exe\02_BasicEngine-debug.exe"
Write-Host "DXIL and SPIR-V shaders are in $buildPath\Pub\LibCode\Renderer\renderer_sample_shaders"
