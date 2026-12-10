param(
	[Parameter(Mandatory = $true)]
	[string]$TestDirectory,
	[string]$BuiltExecutable = (Join-Path $PSScriptRoot '..\..\Exe\02_BasicEngine-debug.exe'),
	[int]$TimeoutSeconds = 30,
	[string]$ModelPath = 'Data\Models\Vhcls\atTractor.atm',
	[switch]$ExerciseTurretAttachments,
	[switch]$ExerciseWheelMotion,
	[switch]$ExerciseMultipleModels,
	[switch]$ExerciseArchiveTexture,
	[switch]$ExerciseExternalTexture,
	[switch]$ExerciseCrossModelTransparency,
	[switch]$ExerciseLOD,
	[switch]$ExerciseShadowReceiver,
	[switch]$ExerciseLegacyModelRender,
	[switch]$ExerciseLegacyModelAttachments,
	[switch]$ExerciseLegacyMaterialOnly,
	[switch]$ExerciseLegacyWheelsOnly,
	[switch]$ExerciseLegacyForceShadowcast,
	[switch]$ExerciseLegacyShadowPass,
	[switch]$ExerciseKeyframeAnimation,
	[switch]$ExerciseSkinnedAnimation,
	[switch]$ExerciseAllFixtures
)

$ErrorActionPreference = 'Stop'
if ($ExerciseAllFixtures) {
	$ExerciseTurretAttachments = $true
	$ExerciseWheelMotion = $true
	$ExerciseMultipleModels = $true
	$ExerciseArchiveTexture = $true
	$ExerciseExternalTexture = $true
	$ExerciseCrossModelTransparency = $true
	$ExerciseLegacyModelRender = $true
}
if ($ExerciseKeyframeAnimation -and $ExerciseSkinnedAnimation) {
	throw 'Choose one animation fixture per run: -ExerciseKeyframeAnimation or -ExerciseSkinnedAnimation.'
}
if ($ExerciseLegacyModelAttachments) { $ExerciseLegacyModelRender = $true }
if ($ExerciseLegacyMaterialOnly) { $ExerciseLegacyModelRender = $true }
if ($ExerciseLegacyWheelsOnly) { $ExerciseLegacyModelRender = $true }
if ($ExerciseLegacyForceShadowcast) { $ExerciseLegacyModelRender = $true }
if ($ExerciseLegacyWheelsOnly -and ($ExerciseAllFixtures -or $ExerciseLegacyModelAttachments -or
	$ExerciseLegacyMaterialOnly -or $ExerciseTurretAttachments -or $ExerciseMultipleModels -or
	$ExerciseCrossModelTransparency -or $ExerciseArchiveTexture -or $ExerciseExternalTexture)) {
	throw 'Run -ExerciseLegacyWheelsOnly by itself so its wheel-only draw pass remains isolated.'
}
if ($ExerciseLegacyForceShadowcast -and ($ExerciseAllFixtures -or $ExerciseLegacyModelAttachments -or
	$ExerciseLegacyMaterialOnly -or $ExerciseLegacyWheelsOnly)) {
	throw 'Run -ExerciseLegacyForceShadowcast by itself so its flag reaches the queued base mesh.'
}
if ($ExerciseLegacyShadowPass -and ($ExerciseAllFixtures -or $ExerciseLegacyModelAttachments -or
	$ExerciseLegacyMaterialOnly -or $ExerciseLegacyWheelsOnly -or $ExerciseLegacyForceShadowcast)) {
	throw 'Run -ExerciseLegacyShadowPass by itself so its flag reaches the queued base mesh.'
}
$TestDirectory = (Resolve-Path -LiteralPath $TestDirectory).Path
$BuiltExecutable = (Resolve-Path -LiteralPath $BuiltExecutable).Path
$testExe = Join-Path $TestDirectory 'BasicEngineRendererTest.exe'
$logPath = Join-Path $TestDirectory 'RendererIntegration-dx12.log'
$shaderDirectory = Join-Path $TestDirectory 'Shaders'
$builtShaderDirectory = Join-Path $PSScriptRoot '..\..\build-engine-renderer-both-win32-root\Pub\LibCode\Renderer\renderer_sample_shaders'
$archivePath = Join-Path $TestDirectory '..\Clients\Data\ContentArchive.tua'
$resolvedArchive = (Resolve-Path -LiteralPath $archivePath).Path
$externalTexturePath = ''
if ($ExerciseExternalTexture) {
	$clientDataDirectory = (Resolve-Path -LiteralPath (Join-Path $TestDirectory '..\Clients\Data')).Path
	$externalTexture = Get-ChildItem -LiteralPath $clientDataDirectory -Recurse -File |
		Where-Object { $_.Extension -match '^\.(bmp|jpe?g|png|tiff?)$' } | Sort-Object FullName | Select-Object -First 1
	if ($externalTexture -eq $null) { throw "No filesystem image was found under $clientDataDirectory." }
	$externalTexturePath = $externalTexture.FullName
}
$originalEnvironment = @{}

for ($copyAttempt = 0; $copyAttempt -lt 20; ++$copyAttempt) {
	try {
		Copy-Item -LiteralPath $BuiltExecutable -Destination $testExe -Force -ErrorAction Stop
		break
	}
	catch [System.IO.IOException] {
		if ($copyAttempt -eq 19) { throw "Could not replace the copied test executable after 2 seconds: $testExe. Make sure no test instance is still running. $_" }
		Start-Sleep -Milliseconds 100
	}
}
if (-not (Test-Path -LiteralPath $builtShaderDirectory -PathType Container)) {
	throw "Built renderer shader directory not found: $builtShaderDirectory. Build the combined Win32 renderer first."
}
New-Item -ItemType Directory -Path $shaderDirectory -Force | Out-Null
Get-ChildItem -LiteralPath $builtShaderDirectory -File -Recurse | Copy-Item -Destination $shaderDirectory -Force
$environmentValues = @{
	BASICENGINE_RENDERER_SHADER_DIR = $shaderDirectory
	BASICENGINE_RENDERER_LOG = $logPath
	BASICENGINE_RENDERER_CAPTURE_ENGINE_LOG = '1'
	BASICENGINE_RENDERER_ARCHIVE = $resolvedArchive
}
if ($ExerciseTurretAttachments) { $environmentValues.BASICENGINE_RENDERER_TEST_TURRETS = '1' }
if ($ExerciseWheelMotion) { $environmentValues.BASICENGINE_RENDERER_TEST_WHEEL_MOTION = '1' }
if ($ExerciseMultipleModels) { $environmentValues.BASICENGINE_RENDERER_TEST_MULTI_INSTANCE = '1' }
if ($ExerciseCrossModelTransparency) {
	$environmentValues.BASICENGINE_RENDERER_TEST_MULTI_INSTANCE = '2'
}
if ($ExerciseArchiveTexture) { $environmentValues.BASICENGINE_RENDERER_TEST_ARCHIVE_TEXTURE = '1' }
if ($ExerciseExternalTexture) { $environmentValues.BASICENGINE_RENDERER_TEST_EXTERNAL_TEXTURE_FILE = $externalTexturePath }
if ($ExerciseLegacyModelRender) { $environmentValues.BASICENGINE_RENDERER_TEST_LEGACY_MODEL_RENDER = '1' }
if ($ExerciseLegacyModelAttachments) { $environmentValues.BASICENGINE_RENDERER_TEST_LEGACY_MODEL_ATTACHMENTS = '1' }
if ($ExerciseLegacyMaterialOnly) { $environmentValues.BASICENGINE_RENDERER_TEST_LEGACY_MATERIAL_ONLY = '1' }
if ($ExerciseLegacyWheelsOnly) { $environmentValues.BASICENGINE_RENDERER_TEST_LEGACY_WHEELS_ONLY = '1' }
if ($ExerciseLegacyForceShadowcast) { $environmentValues.BASICENGINE_RENDERER_TEST_LEGACY_FORCE_SHADOWCAST = '1' }
if ($ExerciseLegacyShadowPass) { $environmentValues.BASICENGINE_RENDERER_TEST_LEGACY_SHADOW_PASS = '1' }
if ($ExerciseLOD) { $environmentValues.BASICENGINE_RENDERER_TEST_LOD = '1' }
if ($ExerciseKeyframeAnimation) { $environmentValues.BASICENGINE_RENDERER_TEST_KEYFRAME = '1' }
if ($ExerciseSkinnedAnimation) { $environmentValues.BASICENGINE_RENDERER_TEST_SKINNED = '1' }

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
		$logPath = Join-Path $TestDirectory "RendererIntegration-$backend.log"
		[Environment]::SetEnvironmentVariable('BASICENGINE_RENDERER_LOG', $logPath, 'Process')
		Set-Content -LiteralPath $logPath -Value '' -Encoding Ascii
		$arguments = "-renderer-$backend -parity `"$ModelPath`""
		if ($ExerciseShadowReceiver) { $arguments += ' -parity-shadow-receiver' }
		$process = Start-Process -FilePath $testExe -ArgumentList $arguments -WorkingDirectory (Join-Path $TestDirectory '..\Clients') -PassThru
		try {
			$deadline = [DateTime]::UtcNow.AddSeconds($TimeoutSeconds)
			$log = ''
			while ([DateTime]::UtcNow -lt $deadline) {
				if (Test-Path -LiteralPath $logPath) { $log = Read-IntegrationLog }
				if ($log -match 'First frame: provider/draw=true present=true') { break }
				if ($log -match 'First frame: provider/draw=false') {
					$tail = (($log -split "`r?`n") | Select-Object -Last 35) -join "`n"
					throw "$backend reached its first frame but draw/present integration failed.`n$tail"
				}
				$process.Refresh()
				if ($process.HasExited) { throw "$backend executable exited early (code $($process.ExitCode)).`n$log" }
				Start-Sleep -Milliseconds 150
			}
			if ($log -notmatch 'First frame: provider/draw=true present=true') {
				$tail = ((Read-IntegrationLog) -split "`r?`n" | Select-Object -Last 35) -join "`n"
				throw "$backend did not draw and present the first model frame within $TimeoutSeconds seconds.`n$tail"
			}
			$requiredEvidence = @('Renderer texture archive ', 'mounted (handle ', 'Renderer 2D overlay pass completed',
				'Interface command sink pass completed', 'Interface font sink pass completed',
				'Interface textured overlay sink pass completed', 'Interface buffered JPEG sink pass completed',
				'Interface transform handoff completed')
			if ($ExerciseTurretAttachments) {
				$requiredEvidence += @(
					'Configured synthetic horizontal and nested vertical turret attachments',
					'Registered horizontal turret model handle ',
					'Registered vertical turret model handle ',
					'Turret attachment draw pass completed'
				)
			}
			if ($ExerciseLOD) {
				$lodDistances = [regex]::Match($log, 'LOD fixture configured using .*authored thresholds high=([0-9.]+) med=([0-9.]+)')
				if ($lodDistances.Success -and [float]$lodDistances.Groups[1].Value -gt 0 -and
					[float]$lodDistances.Groups[2].Value -gt [float]$lodDistances.Groups[1].Value) {
					$lodSelectionEvidence = @(
						'Automatic high/medium/low LOD selection verified at authored ATM distances in shadow pass',
						'Automatic high/medium/low LOD selection verified at authored ATM distances in main pass')
				}
				elseif ($log -match 'Automatic high/medium/low LOD selection verified with synthetic fallback distances') {
					$lodSelectionEvidence = @(
						'Automatic high/medium/low LOD distance selection verified with synthetic fallback distances in shadow pass',
						'Automatic high/medium/low LOD distance selection verified with synthetic fallback distances in main pass')
				}
				else { throw "$backend LOD fixture has no valid authored thresholds or explicit synthetic fallback evidence.`n$log" }
				$requiredEvidence += @('LOD fixture configured using ') + $lodSelectionEvidence +
					'Forced LOD child selected in shadow and main scene passes'
			}
			if ($ExerciseShadowReceiver) { $requiredEvidence += @('Parity shadow receiver initialized', 'Parity shadow receiver draw completed') }
			if ($ExerciseKeyframeAnimation) {
				$requiredEvidence += @('Keyframe animation fixture selected ANIM_RUN', 'Renderer submitted changed keyframe pose')
			}
			if ($ExerciseSkinnedAnimation) {
				$requiredEvidence += @('Skinned model fixture selected ANIM_RUN', 'Renderer submitted changed skeletal skin pose')
			}
			if ($ModelPath -eq 'Data\Models\Vhcls\atTractor.atm') {
				$wheelEvidence = if ($ExerciseMultipleModels -or $ExerciseCrossModelTransparency) { 'Registered 8 attached wheel instances (mode 6)' } else { 'Registered 4 attached wheel instances (mode 6)' }
				$requiredEvidence += @(
					$wheelEvidence,
					'Shadow pass: completed'
				)
			}
			if ($ExerciseWheelMotion) {
				$requiredEvidence += 'Applied synthetic nonzero front wheel steering and wheel spin rotations'
			}
			if ($ExerciseMultipleModels) {
				$requiredEvidence += @('Registered translated second top-level model instance', 'Multi-instance scene draw pass completed')
			}
			if ($ExerciseCrossModelTransparency) {
				$requiredEvidence += @('Configured separated transparent subsets on two model roots',
					'Cross-model opaque and back-to-front blend ordering verified')
			}
			if ($ExerciseArchiveTexture) {
				$requiredEvidence += @('Read texture from archive:', 'Archive texture decoded and uploaded:',
					'Archive texture bound to model material channel', 'Archive-backed material channel submitted in model draw')
			}
			if ($ExerciseExternalTexture) {
				$requiredEvidence += @('External texture decoded and uploaded:',
					'External filesystem texture bound to model material channel',
					'External filesystem material channel submitted in model draw')
			}
			if ($ExerciseLegacyModelRender) {
				$requiredEvidence += @('Legacy Engine ModelRender interception enabled',
					'Legacy Engine ModelRender calls submitted in shadow pass',
					'Legacy Engine ModelRender calls submitted in main pass')
			}
			if ($ExerciseLegacyModelAttachments) {
				$requiredEvidence += 'Legacy attached ModelRender submissions verified:'
			}
			if ($ExerciseLegacyMaterialOnly) { $requiredEvidence += 'Legacy material-only subset flag verified' }
			if ($ExerciseLegacyWheelsOnly) { $requiredEvidence += 'Legacy WHEELS_ONLY attached submissions verified:' }
			if ($ExerciseLegacyForceShadowcast) { $requiredEvidence += 'Legacy FORCE_SHADOWCAST flag preserved in renderer submission' }
			if ($ExerciseLegacyShadowPass) { $requiredEvidence += 'Legacy SHADOW_PASS flag accepted by renderer queue' }
			$geometryPattern = "\[EngineModel\] loaded file=$([regex]::Escape($ModelPath)) vertices=(\d+) indices=(\d+) materials=(\d+) submodels=(\d+)"
			$evidenceDeadline = [DateTime]::UtcNow.AddSeconds([Math]::Min(2, $TimeoutSeconds))
			$geometryValid = $false
			$missingEvidence = @($requiredEvidence)
			while ([DateTime]::UtcNow -lt $evidenceDeadline) {
				$log = Read-IntegrationLog
				if ($log -match $geometryPattern) {
					$geometryValid = [int]$Matches[1] -gt 0 -and [int]$Matches[2] -gt 0 -and [int]$Matches[3] -gt 0
				}
				$missingEvidence = @($requiredEvidence | Where-Object { -not $log.Contains($_) })
				if ($geometryValid -and $missingEvidence.Count -eq 0) { break }
				Start-Sleep -Milliseconds 60
			}
			if ($log -notmatch $geometryPattern -or [int]$Matches[1] -le 0 -or [int]$Matches[2] -le 0 -or
				[int]$Matches[3] -le 0) {
				$tail = ((Read-IntegrationLog) -split "`r?`n" | Select-Object -Last 35) -join "`n"
				throw "$backend run reached first frame but lacked valid Engine model geometry statistics for '$ModelPath'.`n$tail"
			}
			if ($missingEvidence.Count -gt 0) {
				$evidence = $missingEvidence[0]
				$tail = ((Read-IntegrationLog) -split "`r?`n" | Select-Object -Last 35) -join "`n"
				throw "$backend run reached first frame but lacked required log evidence '$evidence'.`n$tail"
			}
			Start-Sleep -Milliseconds 200
			$process.Refresh()
			if ($process.HasExited) { throw "$backend exited after its first successful frame (code $($process.ExitCode))." }
			if ($ModelPath -eq 'Data\Models\Vhcls\atTractor.atm') {
				$wheelMode = if ($ExerciseMultipleModels -or $ExerciseCrossModelTransparency) { 'eight attached wheels across two roots' } else { 'four attached wheels' }
				$attachmentMode = if ($ExerciseTurretAttachments) { "$wheelMode, synthetic horizontal/vertical turrets" } else { $wheelMode }
				if ($ExerciseWheelMotion) { $attachmentMode += ', nonzero steering/spin fixture' }
				if ($ExerciseMultipleModels) { $attachmentMode += ', translated second model instance' }
				if ($ExerciseCrossModelTransparency) { $attachmentMode += ', cross-model transparency ordering' }
				if ($ExerciseArchiveTexture) { $attachmentMode += ', archive texture decode/upload' }
				if ($ExerciseExternalTexture) { $attachmentMode += ', external filesystem texture decode/upload' }
				if ($ExerciseLOD) { $attachmentMode += ', near/medium/far and forced LOD selection' }
				if ($ExerciseShadowReceiver) { $attachmentMode += ', visible shadow receiver setup/draw' }
				if ($ExerciseLegacyModelRender) { $attachmentMode += ', legacy Engine ModelRender scene submission' }
				if ($ExerciseLegacyModelAttachments) { $attachmentMode += ', recursive legacy ModelRender wheel submissions' }
				if ($ExerciseLegacyMaterialOnly) { $attachmentMode += ', material-only ModelRender subset' }
				if ($ExerciseLegacyWheelsOnly) { $attachmentMode += ', WHEELS_ONLY recursive wheel submission' }
				if ($ExerciseLegacyForceShadowcast) { $attachmentMode += ', FORCE_SHADOWCAST flag submission' }
				if ($ExerciseLegacyShadowPass) { $attachmentMode += ', SHADOW_PASS flag submission' }
				if ($ExerciseKeyframeAnimation) { $attachmentMode += ', Engine keyframe animation' }
				if ($ExerciseSkinnedAnimation) { $attachmentMode += ', Engine skeletal skin animation' }
				Write-Host "$backend passed: Interface geometry, font, texture/JPEG sinks and transforms, Engine model load, $attachmentMode, shadow pass, archive mount, draw and present. Log: $logPath"
			}
			else {
				$assetMode = if ($ExerciseKeyframeAnimation) { ', Engine keyframe animation' } elseif ($ExerciseSkinnedAnimation) { ', Engine skeletal skin animation' } else { '' }
				if ($ExerciseExternalTexture) { $assetMode += ', external filesystem texture decode/upload' }
				if ($ExerciseLegacyModelRender) { $assetMode += ', legacy Engine ModelRender scene submission' }
				if ($ExerciseLegacyModelAttachments) { $assetMode += ', recursive legacy ModelRender attachments' }
				if ($ExerciseLegacyMaterialOnly) { $assetMode += ', material-only ModelRender subset' }
				if ($ExerciseLegacyWheelsOnly) { $assetMode += ', WHEELS_ONLY recursive attachment submission' }
				if ($ExerciseLegacyForceShadowcast) { $assetMode += ', FORCE_SHADOWCAST flag submission' }
				Write-Host "$backend passed: Interface geometry, font, texture/JPEG sinks and transforms, Engine model load for '$ModelPath'$assetMode, archive mount, draw and present. Log: $logPath"
			}
		}
		finally {
			$process.Refresh()
			if (-not $process.HasExited) {
				Stop-Process -Id $process.Id -Force
				Wait-Process -Id $process.Id -Timeout 5 -ErrorAction SilentlyContinue
			}
		}
	}
}
finally {
	$env:Path = $originalPath
	foreach ($name in $environmentValues.Keys) {
		[Environment]::SetEnvironmentVariable($name, $originalEnvironment[$name], 'Process')
	}
}
