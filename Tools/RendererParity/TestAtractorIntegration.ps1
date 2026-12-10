param(
	[Parameter(Mandatory = $true)]
	[string]$TestDirectory,
	[string]$BuiltExecutable = (Join-Path $PSScriptRoot '..\..\Exe\02_BasicEngine-debug.exe'),
	[int]$TimeoutSeconds = 30,
	[string]$ModelPath = 'Data\Models\Vhcls\atTractor.atm',
	[switch]$ExerciseTurretAttachments
)

$ErrorActionPreference = 'Stop'
$TestDirectory = (Resolve-Path -LiteralPath $TestDirectory).Path
$BuiltExecutable = (Resolve-Path -LiteralPath $BuiltExecutable).Path
$testExe = Join-Path $TestDirectory 'BasicEngineRendererTest.exe'
$logPath = Join-Path $TestDirectory 'RendererIntegration.log'
$shaderDirectory = Join-Path $TestDirectory 'Shaders'
$archivePath = Join-Path $TestDirectory '..\Clients\Data\ContentArchive.tua'
$resolvedArchive = (Resolve-Path -LiteralPath $archivePath).Path
$originalEnvironment = @{}

Copy-Item -LiteralPath $BuiltExecutable -Destination $testExe -Force
$environmentValues = @{
	BASICENGINE_RENDERER_SHADER_DIR = $shaderDirectory
	BASICENGINE_RENDERER_LOG = $logPath
	BASICENGINE_RENDERER_CAPTURE_ENGINE_LOG = '1'
	BASICENGINE_RENDERER_ARCHIVE = $resolvedArchive
}
if ($ExerciseTurretAttachments) { $environmentValues.BASICENGINE_RENDERER_TEST_TURRETS = '1' }

function Read-IntegrationLog
{
	for ($attempt = 0; $attempt -lt 8; ++$attempt) {
		try { return Get-Content -LiteralPath $logPath -Raw -ErrorAction Stop }
		catch [System.IO.IOException] {
			if ($attempt -eq 7) { throw }
			Start-Sleep -Milliseconds 40
		}
	}
	return ''
}

foreach ($name in $environmentValues.Keys) {
	$originalEnvironment[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
	[Environment]::SetEnvironmentVariable($name, $environmentValues[$name], 'Process')
}
$originalPath = $env:Path
$env:Path = "$TestDirectory;$originalPath"

try {
	foreach ($backend in @('dx12', 'vulkan')) {
		Set-Content -LiteralPath $logPath -Value '' -Encoding Ascii
		$arguments = "-renderer-$backend -parity `"$ModelPath`""
		$process = Start-Process -FilePath $testExe -ArgumentList $arguments -WorkingDirectory (Join-Path $TestDirectory '..\Clients') -PassThru
		try {
			$deadline = [DateTime]::UtcNow.AddSeconds($TimeoutSeconds)
			$log = ''
			while ([DateTime]::UtcNow -lt $deadline) {
				if (Test-Path -LiteralPath $logPath) { $log = Read-IntegrationLog }
				if ($log -match 'First frame: provider/draw=true present=true') { break }
				$process.Refresh()
				if ($process.HasExited) { throw "$backend executable exited early (code $($process.ExitCode)).`n$log" }
				Start-Sleep -Milliseconds 150
			}
			if ($log -notmatch 'First frame: provider/draw=true present=true') {
				$tail = ((Read-IntegrationLog) -split "`r?`n" | Select-Object -Last 35) -join "`n"
				throw "$backend did not draw and present the first model frame within $TimeoutSeconds seconds.`n$tail"
			}
			$requiredEvidence = @('Renderer texture archive ', 'mounted (handle ', 'Renderer 2D overlay pass completed')
			if ($ExerciseTurretAttachments) {
				$requiredEvidence += @(
					'Configured synthetic horizontal and nested vertical turret attachments',
					'Registered horizontal turret model handle ',
					'Registered vertical turret model handle ',
					'Turret attachment draw pass completed'
				)
			}
			if ($ModelPath -eq 'Data\Models\Vhcls\atTractor.atm') {
				$requiredEvidence += @(
					'[ATM] loaded file=Data\Models\Vhcls\atTractor.atm vertices=499 indices=936 materials=3 submodels=2',
					'Registered 4 attached wheel instances (mode 6)',
					'Shadow pass: completed'
				)
			}
			elseif ($log -notmatch "\[ATM\] loaded file=$([regex]::Escape($ModelPath)) vertices=\d+ indices=\d+ materials=\d+ submodels=\d+") {
				$tail = ((Read-IntegrationLog) -split "`r?`n" | Select-Object -Last 35) -join "`n"
				throw "$backend run reached first frame but lacked the Engine ATM geometry summary for '$ModelPath'.`n$tail"
			}
			foreach ($evidence in $requiredEvidence) {
				if (-not $log.Contains($evidence)) {
					$tail = ((Read-IntegrationLog) -split "`r?`n" | Select-Object -Last 35) -join "`n"
					throw "$backend run reached first frame but lacked required log evidence '$evidence'.`n$tail"
				}
			}
			Start-Sleep -Milliseconds 1000
			$process.Refresh()
			if ($process.HasExited) { throw "$backend exited after its first successful frame (code $($process.ExitCode))." }
			if ($ModelPath -eq 'Data\Models\Vhcls\atTractor.atm') {
				$attachmentMode = if ($ExerciseTurretAttachments) { 'four wheels, synthetic horizontal/vertical turrets' } else { 'four attached wheels' }
				Write-Host "$backend passed: Engine model load, $attachmentMode, shadow pass, archive mount, 2D overlay, draw and present."
			}
			else {
				Write-Host "$backend passed: Engine model load for '$ModelPath', archive mount, draw and present."
			}
		}
		finally {
			$process.Refresh()
			if (-not $process.HasExited) { Stop-Process -Id $process.Id -Force }
		}
	}
}
finally {
	$env:Path = $originalPath
	foreach ($name in $environmentValues.Keys) {
		[Environment]::SetEnvironmentVariable($name, $originalEnvironment[$name], 'Process')
	}
}
