param(
	[ValidateSet('All', 'Fixtures', 'Matrix')][string]$Stage = 'All',
	[string]$PlatformToolset = 'v145',
	[string]$ModelPath = (Join-Path $PSScriptRoot '..\..\Exe\Data\Samples\caveman1.atm')
)

$ErrorActionPreference = 'Stop'
$repositoryRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$compareScript = Join-Path $PSScriptRoot 'CompareWindowsSample.ps1'
$modelPath = (Resolve-Path -LiteralPath $ModelPath).Path

if ($Stage -eq 'All') {
	Write-Host 'Preparing Win32 DX12/Vulkan backend, shaders, and BasicEngine fixture host.'
	& (Join-Path $PSScriptRoot 'BuildBasicEngineRenderer.ps1') -PlatformToolset $PlatformToolset
	if ($LASTEXITCODE -ne 0) { throw "Renderer preparation failed (exit $LASTEXITCODE)." }
}

if ($Stage -in @('All', 'Fixtures')) {
	if (-not ('RendererLightingFixtureMetrics' -as [type])) {
		$drawingAssembly = [System.Drawing.Bitmap].Assembly.Location
		$drawingPrimitivesAssembly = Join-Path (Split-Path $drawingAssembly) 'System.Drawing.Primitives.dll'
		$drawingNativeAssemblies = @(Get-ChildItem (Split-Path $drawingAssembly) -Filter 'System.Private.Windows.*.dll' |
			ForEach-Object { $_.FullName })
		$drawingAssemblies = @($drawingAssembly, $drawingPrimitivesAssembly) + $drawingNativeAssemblies
		Add-Type -ReferencedAssemblies $drawingAssemblies -TypeDefinition @'
using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
public static class RendererLightingFixtureMetrics
{
    public static double[] Compare(string basePath, string testPath)
    {
        using (var baseline = new Bitmap(basePath))
        using (var test = new Bitmap(testPath))
        {
            if (baseline.Width != test.Width || baseline.Height != test.Height)
                throw new InvalidOperationException("Lighting fixture capture dimensions differ.");
			var bg = baseline.GetPixel(0, 0);
			var rect = new Rectangle(0, 0, baseline.Width, baseline.Height);
            var baseData = baseline.LockBits(rect, ImageLockMode.ReadOnly, PixelFormat.Format24bppRgb);
            var testData = test.LockBits(rect, ImageLockMode.ReadOnly, PixelFormat.Format24bppRgb);
            try
            {
                var baseBytes = new byte[baseData.Stride * baseData.Height];
                var testBytes = new byte[testData.Stride * testData.Height];
                Marshal.Copy(baseData.Scan0, baseBytes, 0, baseBytes.Length);
                Marshal.Copy(testData.Scan0, testBytes, 0, testBytes.Length);
                long changed = 0, unchanged = 0, changedBackground = 0, backgroundPixels = 0;
                double effect = 0.0, weightedX = 0.0, weightedY = 0.0;
                for (int y = 0; y < baseline.Height; ++y)
                for (int x = 0; x < baseline.Width; ++x)
                {
                    int a = y * baseData.Stride + x * 3;
                    int b = y * testData.Stride + x * 3;
                    int delta = Math.Max(Math.Abs(baseBytes[a] - testBytes[b]),
                        Math.Max(Math.Abs(baseBytes[a + 1] - testBytes[b + 1]), Math.Abs(baseBytes[a + 2] - testBytes[b + 2])));
                    bool foreground = Math.Max(Math.Abs(baseBytes[a] - bg.B),
                        Math.Max(Math.Abs(baseBytes[a + 1] - bg.G), Math.Abs(baseBytes[a + 2] - bg.R))) > 8;
                    int db = testBytes[b] - baseBytes[a];
                    int dg = testBytes[b + 1] - baseBytes[a + 1];
                    int dr = testBytes[b + 2] - baseBytes[a + 2];
                    if (foreground)
                    {
                        double weight = Math.Max(0, db) + Math.Max(0, dg) + Math.Max(0, dr);
                        effect += weight;
                        weightedX += x * weight;
                        weightedY += y * weight;
                    }
                    else ++backgroundPixels;
                    if (delta >= 4) { if (foreground) ++changed; else ++changedBackground; }
                    else if (foreground) ++unchanged;
                }
                return new double[] { changed, unchanged, changedBackground, backgroundPixels, effect,
                    effect > 0 ? weightedX / effect / baseline.Width : 0,
                    effect > 0 ? weightedY / effect / baseline.Height : 0 };
            }
            finally { baseline.UnlockBits(baseData); test.UnlockBits(testData); }
        }
    }
}
'@
	}
	$fixtureDirectory = Join-Path ([IO.Path]::GetTempPath()) ('antiquated-renderer-lighting-' + [guid]::NewGuid().ToString('N'))
	New-Item -ItemType Directory -Path $fixtureDirectory | Out-Null
	$flatNormalPath = Join-Path $fixtureDirectory 'flat-normal.bmp'
	$flatNormal = [System.Drawing.Bitmap]::new(1, 1, [System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
	try { $flatNormal.SetPixel(0, 0, [System.Drawing.Color]::FromArgb(255, 128, 128, 255)); $flatNormal.Save($flatNormalPath, [System.Drawing.Imaging.ImageFormat]::Bmp) }
	finally { $flatNormal.Dispose() }
	$fixtureCaptures = @{}
	$lightingVariable = 'BASICENGINE_RENDERER_TEST_LIGHTING'
	$previousLighting = [Environment]::GetEnvironmentVariable($lightingVariable, 'Process')
	$cameraVariable = 'BASICENGINE_RENDERER_TEST_LIGHTING_CAMERA'
	$previousCamera = [Environment]::GetEnvironmentVariable($cameraVariable, 'Process')
	$normalMapVariable = 'BASICENGINE_RENDERER_TEST_FLAT_NORMAL'
	$previousNormalMap = [Environment]::GetEnvironmentVariable($normalMapVariable, 'Process')
	try {
		[Environment]::SetEnvironmentVariable($normalMapVariable, $flatNormalPath, 'Process')
		foreach ($camera in @('default', 'rotated')) {
			if ($camera -eq 'default') { [Environment]::SetEnvironmentVariable($cameraVariable, $null, 'Process') }
			else { [Environment]::SetEnvironmentVariable($cameraVariable, $camera, 'Process') }
			foreach ($fixture in @('off', 'point', 'spot-aimed', 'spot-away')) {
				$key = "$camera-$fixture"
				[Environment]::SetEnvironmentVariable($lightingVariable, $fixture, 'Process')
				Write-Host "Running $camera-camera DX9/DX12/Vulkan lighting fixture: $fixture"
				$result = @(& $compareScript -EngineIntegration -CompareDX9 -ModelPath $modelPath -MaxBackendMeanDifference 0.01)
				$dx12 = $result | Where-Object { $_.PSObject.Properties['DX12Capture'] -and $_.PSObject.Properties['VulkanCapture'] } | Select-Object -First 1
				$dx9 = $result | Where-Object { $_.PSObject.Properties['DX9Capture'] } | Select-Object -First 1
				if ($null -eq $dx12 -or $null -eq $dx9) { throw "Capture results were not returned for fixture '$key'." }
				$expectedLightState = switch ($fixture) { 'off' { 'point=0 spot=0' } 'point' { 'point=1 spot=0' } default { 'point=0 spot=1' } }
				foreach ($backendName in @('dx12', 'vulkan')) {
					$logPath = Join-Path ([IO.Path]::GetTempPath()) "renderer-gpu-$backendName-caveman1.log"
					$log = Get-Content -LiteralPath $logPath -Raw
					if (-not $log.Contains("Lighting fixture state: $expectedLightState")) {
						throw "$backendName $key scene did not capture expected Engine light state '$expectedLightState'.`n$log"
					}
				}
				$fixtureCaptures[$key] = @{}
				foreach ($entry in @(@('dx12', $dx12.DX12Capture), @('vulkan', $dx12.VulkanCapture), @('dx9', $dx9.DX9Capture))) {
					$copy = Join-Path $fixtureDirectory "$key-$($entry[0]).bmp"
					Copy-Item -LiteralPath $entry[1] -Destination $copy -Force
					$fixtureCaptures[$key][$entry[0]] = $copy
				}
			}
		}
	}
	finally {
		[Environment]::SetEnvironmentVariable($lightingVariable, $previousLighting, 'Process')
		[Environment]::SetEnvironmentVariable($cameraVariable, $previousCamera, 'Process')
		[Environment]::SetEnvironmentVariable($normalMapVariable, $previousNormalMap, 'Process')
	}

	$fixtureReport = @()
	foreach ($camera in @('default', 'rotated')) {
		foreach ($backend in @('dx12', 'vulkan', 'dx9')) {
			foreach ($fixture in @('point', 'spot-aimed', 'spot-away')) {
				$offKey = "$camera-off"
				$fixtureKey = "$camera-$fixture"
				$delta = [RendererLightingFixtureMetrics]::Compare($fixtureCaptures[$offKey][$backend], $fixtureCaptures[$fixtureKey][$backend])
			if ($fixture -in @('point', 'spot-aimed') -and $delta[0] -lt 100) {
				throw "$backend $fixture fixture changed only $($delta[0]) foreground pixels; expected visible local-light impact."
			}
			$awayTolerance = if ($backend -eq 'dx9') { 100 } else { 0 }
			if ($fixture -eq 'spot-away' -and ($delta[0] -gt $awayTolerance -or $delta[2] -gt $awayTolerance)) {
				throw "$backend spot-away fixture changed $($delta[0]) foreground and $($delta[2]) background pixels; the away-facing cone should contribute no visible light."
			}
			if (($delta[1] + $delta[3] - $delta[2]) -lt 100) { throw "$backend $fixture fixture has no unaffected pixels." }
				$fixtureReport += [pscustomobject]@{ Camera = $camera; Backend = $backend; Fixture = $fixture; AffectedForegroundPixels = $delta[0]; UnaffectedPixels = ($delta[1] + $delta[3] - $delta[2]); ChangedBackgroundPixels = $delta[2]; PositiveLightDelta = [Math]::Round($delta[4], 0); CentroidX = [Math]::Round($delta[5], 4); CentroidY = [Math]::Round($delta[6], 4) }
			}
		}
	}
	foreach ($camera in @('default', 'rotated')) {
		foreach ($fixture in @('point', 'spot-aimed')) {
			$reference = [RendererLightingFixtureMetrics]::Compare($fixtureCaptures["$camera-off"].dx9, $fixtureCaptures["$camera-$fixture"].dx9)
			if ($reference[4] -lt 100) { throw "DX9 $camera $fixture reference did not produce a measurable signed lighting change." }
			foreach ($backend in @('dx12', 'vulkan')) {
				$native = [RendererLightingFixtureMetrics]::Compare($fixtureCaptures["$camera-off"][$backend], $fixtureCaptures["$camera-$fixture"][$backend])
			if ($native[4] -lt 100) { throw "$backend $fixture did not produce a measurable signed lighting change." }
				if ([Math]::Abs($native[5] - $reference[5]) -gt 0.08 -or [Math]::Abs($native[6] - $reference[6]) -gt 0.08) {
					throw "$backend $camera $fixture effect centroid ($($native[5]), $($native[6])) differs from DX9 ($($reference[5]), $($reference[6])) beyond 8% of the frame."
				}
			}
		}
	}
	$fixtureReport | Format-Table -AutoSize
	Write-Host "Lighting captures: $fixtureDirectory"
}

if ($Stage -in @('All', 'Matrix')) {
	$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
	$msbuild = & $vswhere -latest -products '*' -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
	if (-not $msbuild) { throw 'MSBuild was not found.' }
	$matrix = @(
		@('Pub\Libraries.sln', 'Debug'), @('Pub\Libraries.sln', 'Release'),
		@('Samples\Samples.sln', 'Debug DX9'), @('Samples\Samples.sln', 'Release DX9'),
		@('Tools\Tools.sln', 'Debug'), @('Tools\Tools.sln', 'Release'),
		@('Samples\04_MilkdropPlayer.vcxproj', 'Debug DX9'), @('Samples\04_MilkdropPlayer.vcxproj', 'Release DX9')
	)
	foreach ($entry in $matrix) {
		$solution = Join-Path $repositoryRoot $entry[0]
		Write-Host "Building $($entry[0]) $($entry[1])|Win32 with $PlatformToolset."
		& $msbuild $solution "/p:Configuration=$($entry[1])" /p:Platform=Win32 "/p:PlatformToolset=$PlatformToolset" /m
		if ($LASTEXITCODE -ne 0) { throw "Build failed: $($entry[0]) $($entry[1])|Win32 (exit $LASTEXITCODE)." }
	}
	$rendererBuild = Join-Path $repositoryRoot 'build-engine-renderer-both-win32-root'
	foreach ($configuration in @('Debug', 'Release')) {
		Write-Host "Building DX12/Vulkan renderer shaders and backend $configuration|Win32."
		& cmake --build $rendererBuild --config $configuration --target AntiquatedRendererBackend EngineModelBasicShaders -- /m
		if ($LASTEXITCODE -ne 0) { throw "Renderer $configuration build failed (exit $LASTEXITCODE)." }
	}
}
