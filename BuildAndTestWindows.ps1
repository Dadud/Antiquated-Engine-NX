param(
	[string]$MSBuildPath = "",
	[string]$PlatformToolset = "",
	[string]$DXSDKDir = "",
	[switch]$SkipSamples,
	[switch]$SkipHTTPTests,
	[switch]$SkipPythonTests,
	[switch]$BuildOnly
)

$ErrorActionPreference = "Stop"
$repo = (Resolve-Path $PSScriptRoot).Path

if ([string]::IsNullOrWhiteSpace($MSBuildPath)) {
	$msbuildCommand = Get-Command msbuild.exe -ErrorAction SilentlyContinue
	if ($msbuildCommand) { $MSBuildPath = $msbuildCommand.Source }
}
if ([string]::IsNullOrWhiteSpace($MSBuildPath)) {
	$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
	if (Test-Path $vswhere) {
		$foundMSBuild = & $vswhere -latest -products "*" -requires Microsoft.Component.MSBuild -find "MSBuild\**\Bin\MSBuild.exe" | Select-Object -First 1
		if ($foundMSBuild) { $MSBuildPath = $foundMSBuild }
	}
}
if ([string]::IsNullOrWhiteSpace($MSBuildPath) -or -not (Test-Path $MSBuildPath)) {
	throw "MSBuild not found. Install Visual Studio Build Tools, add msbuild.exe to PATH, or pass -MSBuildPath."
}

if ([string]::IsNullOrWhiteSpace($DXSDKDir)) { $DXSDKDir = $env:DXSDK_DIR }
if ([string]::IsNullOrWhiteSpace($DXSDKDir)) {
	$localDXSDK = Join-Path $env:LOCALAPPDATA "AntiquatedEngine\DXSDK-9.29.952.8"
	if (Test-Path (Join-Path $localDXSDK "Include\d3dx9.h")) { $DXSDKDir = $localDXSDK }
}
if (-not [string]::IsNullOrWhiteSpace($DXSDKDir)) {
	$DXSDKDir = (Resolve-Path $DXSDKDir).Path.TrimEnd('\') + '\'
}

function Invoke-SolutionBuild( [string]$Name, [string]$Solution, [string]$Configuration, [string[]]$ExtraProperties = @() ) {
	$solutionPath = Join-Path $repo $Solution
	if (-not (Test-Path $solutionPath)) { throw "Solution not found: $solutionPath" }
	Write-Output "== Building $Name ($Configuration|Win32) =="
	$arguments = @($solutionPath, "/m", "/nologo", "/v:minimal", "/p:Configuration=$Configuration", "/p:Platform=Win32")
	if (-not [string]::IsNullOrWhiteSpace($PlatformToolset)) { $arguments += "/p:PlatformToolset=$PlatformToolset" }
	$arguments += $ExtraProperties
	& $MSBuildPath @arguments
	if ($LASTEXITCODE -ne 0) { throw "$Name build failed with exit code $LASTEXITCODE." }
}

Invoke-SolutionBuild "Pub libraries" "Pub\Libraries.sln" "Debug"
Write-Output "== Building and running GameCommon utilities tests =="
$utilitiesProject = Join-Path $repo "Tests\GameCommonUtilities\GameCommonUtilitiesTests.vcxproj"
$utilitiesArguments = @($utilitiesProject, "/m", "/nologo", "/v:minimal", "/p:Configuration=Debug", "/p:Platform=Win32")
if (-not [string]::IsNullOrWhiteSpace($PlatformToolset)) { $utilitiesArguments += "/p:PlatformToolset=$PlatformToolset" }
& $MSBuildPath @utilitiesArguments
if ($LASTEXITCODE -ne 0) { throw "GameCommon utilities test build failed with exit code $LASTEXITCODE." }
& (Join-Path $repo "Tests\GameCommonUtilities\Out\GameCommonUtilitiesTests.exe")
if ($LASTEXITCODE -ne 0) { throw "GameCommon utilities tests failed with exit code $LASTEXITCODE." }
Invoke-SolutionBuild "Tools" "Tools\Tools.sln" "Debug"
if (-not $SkipSamples) {
	$sampleProperties = @()
	if (-not [string]::IsNullOrWhiteSpace($DXSDKDir)) { $sampleProperties += "/p:DXSDK_DIR=$DXSDKDir" }
	Invoke-SolutionBuild "DX9 samples" "Samples\Samples.sln" "Debug DX9" $sampleProperties
} else {
	Write-Output "== Skipping samples by request =="
}

if (-not $BuildOnly) {
	if (-not [string]::IsNullOrWhiteSpace($DXSDKDir)) {
		$d3dxRuntimeDirs = @(
			(Join-Path $DXSDKDir "debug\bin\x86"),
			(Join-Path $DXSDKDir "release\bin\x86")
		) | Where-Object { Test-Path $_ }
		if ($d3dxRuntimeDirs.Count -gt 0) { $env:PATH = (@($d3dxRuntimeDirs) + @($env:PATH -split ';')) -join ';' }
	}

	$abiProject = Join-Path $repo "Tests\Compatibility\AbiLayoutTests.vcxproj"
	$abiOut = Join-Path $env:TEMP ("AntiquatedEngine-abi-tests-" + [guid]::NewGuid().ToString("N"))
	$null = New-Item -ItemType Directory -Path $abiOut
	try {
		$abiArguments = @($abiProject, "/m", "/nologo", "/v:minimal", "/p:Configuration=Debug", "/p:Platform=Win32", "/p:AbiOutputRoot=$abiOut")
		if (-not [string]::IsNullOrWhiteSpace($PlatformToolset)) { $abiArguments += "/p:PlatformToolset=$PlatformToolset" }
		Write-Output "== Building and running Win32 ABI layout tests =="
		& $MSBuildPath @abiArguments
		if ($LASTEXITCODE -ne 0) { throw "ABI layout test build failed with exit code $LASTEXITCODE." }
		& (Join-Path $abiOut "bin\AbiLayoutTests.exe")
		if ($LASTEXITCODE -ne 0) { throw "ABI layout tests failed with exit code $LASTEXITCODE." }
	} finally {
		$resolvedAbiOut = (Resolve-Path -LiteralPath $abiOut).Path
		$tempRoot = (Resolve-Path -LiteralPath $env:TEMP).Path.TrimEnd('\') + '\'
		if (-not $resolvedAbiOut.StartsWith($tempRoot, [StringComparison]::OrdinalIgnoreCase)) { throw "Refusing to remove ABI test output outside TEMP: $resolvedAbiOut" }
		Remove-Item -LiteralPath $resolvedAbiOut -Recurse -Force
	}
	$abiOutX64 = Join-Path $env:TEMP ("AntiquatedEngine-abi-x64-tests-" + [guid]::NewGuid().ToString("N"))
	$null = New-Item -ItemType Directory -Path $abiOutX64
	try {
		$abiX64Arguments = @($abiProject, "/m", "/nologo", "/v:minimal", "/p:Configuration=Debug", "/p:Platform=x64", "/p:AbiOutputRoot=$abiOutX64")
		if (-not [string]::IsNullOrWhiteSpace($PlatformToolset)) { $abiX64Arguments += "/p:PlatformToolset=$PlatformToolset" }
		Write-Output "== Building and running x64 ABI layout report =="
		& $MSBuildPath @abiX64Arguments
		if ($LASTEXITCODE -ne 0) { throw "x64 ABI report build failed with exit code $LASTEXITCODE." }
		& (Join-Path $abiOutX64 "bin\AbiLayoutTestsX64.exe")
		if ($LASTEXITCODE -ne 0) { throw "x64 ABI report failed with exit code $LASTEXITCODE." }
	} finally {
		$resolvedAbiOutX64 = (Resolve-Path -LiteralPath $abiOutX64).Path
		$tempRoot = (Resolve-Path -LiteralPath $env:TEMP).Path.TrimEnd('\') + '\'
		if (-not $resolvedAbiOutX64.StartsWith($tempRoot, [StringComparison]::OrdinalIgnoreCase)) { throw "Refusing to remove x64 ABI output outside TEMP: $resolvedAbiOutX64" }
		Remove-Item -LiteralPath $resolvedAbiOutX64 -Recurse -Force
	}

	$uixRunner = Join-Path $repo "Tests\UIXTests\RunUIXTests.ps1"
	$uixParameters = @{ MSBuildPath = $MSBuildPath }
	if (-not [string]::IsNullOrWhiteSpace($PlatformToolset)) { $uixParameters.PlatformToolset = $PlatformToolset }
	Write-Output "== Building and running UIX tests =="
	& $uixRunner @uixParameters
	if ($LASTEXITCODE -ne 0) { throw "UIX tests failed with exit code $LASTEXITCODE." }

	if (-not $SkipHTTPTests) {
		Write-Output "== Building and running HTTP TLS tests =="
		& (Join-Path $repo "Tests\HTTPTests\RunTlsVerificationTests.ps1")
		if ($LASTEXITCODE -ne 0) { throw "HTTP TLS tests failed with exit code $LASTEXITCODE." }
	}
	if (-not $SkipPythonTests) {
		$pythonLauncher = Get-Command py.exe -ErrorAction SilentlyContinue
		$pythonCommand = Get-Command python.exe -ErrorAction SilentlyContinue
		if (-not $pythonLauncher -and -not $pythonCommand) { throw "Python 3 not found; install Python or pass it on PATH." }
		$testOut = Join-Path $env:TEMP ("AntiquatedEngine-atm-tests-" + [guid]::NewGuid().ToString("N"))
		$null = New-Item -ItemType Directory -Path $testOut
		try {
			Write-Output "== Running MaxATM exporter tests =="
			$pythonTest = Join-Path $repo "Tools\MaxATMExporter\test_atm_writer.py"
			if ($pythonLauncher) { & $pythonLauncher.Source -3 $pythonTest $testOut }
			else { & $pythonCommand.Source $pythonTest $testOut }
			if ($LASTEXITCODE -ne 0) { throw "MaxATM exporter tests failed with exit code $LASTEXITCODE." }
		} finally {
			$resolvedOut = (Resolve-Path -LiteralPath $testOut).Path
			$tempRoot = (Resolve-Path -LiteralPath $env:TEMP).Path.TrimEnd('\') + '\'
			if (-not $resolvedOut.StartsWith($tempRoot, [StringComparison]::OrdinalIgnoreCase)) { throw "Refusing to remove test output outside TEMP: $resolvedOut" }
			Remove-Item -LiteralPath $resolvedOut -Recurse -Force
		}
	}
}

Write-Output "Windows build/test workflow passed."
