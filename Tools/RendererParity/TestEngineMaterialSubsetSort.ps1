param(
	[string]$Executable = (Join-Path $PSScriptRoot '..\..\build-dx12-win\Pub\LibCode\Renderer\Debug\RendererBackendSample.exe')
)

$ErrorActionPreference = 'Stop'
$Executable = (Resolve-Path -LiteralPath $Executable).Path
	$workingDirectory = Split-Path -Parent $Executable
	Push-Location $workingDirectory
	try {
		foreach ($backend in @('dx12', 'vulkan')) {
			$output = & $Executable $backend blend-sort-smoke 2>&1 | Out-String
			$exitCode = $LASTEXITCODE
			if ($exitCode -ne 0 -or $output -notmatch 'Engine transparent subset sort smoke passed\.') {
				throw "$backend material subset sort smoke failed (exit $exitCode).`n$output"
			}
			Write-Host "$backend passed: opaque and two depth-overlapping blended Engine subsets submitted."
		}
	}
	finally {
		Pop-Location
	}
