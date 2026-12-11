param(
	[string]$Executable = (Join-Path $PSScriptRoot '..\..\build-dx12-win\Pub\LibCode\Renderer\Debug\RendererBackendSample.exe'),
	[int]$SettleMilliseconds = 1200,
	[ValidateSet('default', 'atm-v1', 'atm-textured', 'atm-multimaterial')][string]$ModelVariant = 'default'
	,[switch]$CompareDX9
	,[string]$DX9Executable = (Join-Path $PSScriptRoot '..\..\Exe\02_BasicEngine-debug.exe')
	,[string]$ModelPath = ''
	,[switch]$EngineIntegration
	,[ValidateRange(0.01, 999.99)][float]$CameraDistanceScale = 1.0
	,[ValidateRange(0, 3)][int]$LODLevel = 0
	,[ValidateSet('high', 'medium', 'low')][string]$ExpectedRendererLOD = ''
	,[switch]$ShadowReceiver
	,[switch]$LegacyModelRender
	,[switch]$LegacyNoLightingFixture
	,[switch]$LegacyLightingOverride
	,[switch]$IncludeInterfaceParity
	,[switch]$InterfaceOnly
	,[switch]$KeyframeParity
	,[ValidateRange(0, 60000)][int]$KeyframeParityMilliseconds = 0
	,[string]$EngineExecutable = (Join-Path $PSScriptRoot '..\..\Exe\02_BasicEngine-debug.exe')
	,[ValidateRange(-1.0, 255.0)][double]$MaxBackendMeanDifference = -1.0
	,[ValidateRange(-1.0, 255.0)][double]$MaxDX9MeanDifference = -1.0
)

$ErrorActionPreference = 'Stop'
$captureExecutable = if ($EngineIntegration) {
	(Resolve-Path -LiteralPath $EngineExecutable).Path
}
else {
	(Resolve-Path -LiteralPath $Executable).Path
}
$captureWorkingDirectory = if ($EngineIntegration) {
	$executableDirectory = [IO.Path]::GetDirectoryName($captureExecutable)
	$clientDirectory = Join-Path (Split-Path $executableDirectory -Parent) 'Clients'
	if (Test-Path -LiteralPath $clientDirectory -PathType Container) { $clientDirectory } else { $executableDirectory }
}
else {
	[IO.Path]::GetDirectoryName($captureExecutable)
}
if ($EngineIntegration -and $ModelVariant -ne 'default') {
	throw '-ModelVariant applies only to the standalone renderer sample. Use -ModelPath with -EngineIntegration.'
}
if (($CameraDistanceScale -ne 1.0 -or $LODLevel -gt 0) -and (-not $EngineIntegration -or -not $ModelPath)) {
	throw '-CameraDistanceScale and -LODLevel require -EngineIntegration and -ModelPath.'
}
if ($ExpectedRendererLOD -and (-not $EngineIntegration -or -not $ModelPath -or $LODLevel -gt 0)) {
	throw '-ExpectedRendererLOD requires -EngineIntegration and -ModelPath with automatic LOD selection (-LODLevel 0).'
}
if ($ShadowReceiver -and (-not $EngineIntegration -or -not $ModelPath -or $CompareDX9)) {
	throw '-ShadowReceiver requires -EngineIntegration and -ModelPath, and cannot be combined with -CompareDX9 because the ground plane is renderer-only.'
}
if ($LegacyModelRender -and (-not $EngineIntegration -or -not $ModelPath)) {
	throw '-LegacyModelRender requires -EngineIntegration and -ModelPath.'
}
if ($LegacyLightingOverride) { $LegacyNoLightingFixture = $true }
if ($LegacyNoLightingFixture -and (-not $EngineIntegration -or -not $ModelPath)) {
	throw '-LegacyNoLightingFixture and -LegacyLightingOverride require -EngineIntegration and -ModelPath.'
}
if ($LegacyNoLightingFixture) { $LegacyModelRender = $true }
if ($InterfaceOnly) { $IncludeInterfaceParity = $true }
if ($KeyframeParity -and (-not $EngineIntegration -or -not $ModelPath -or -not $CompareDX9)) {
	throw '-KeyframeParity requires -EngineIntegration, -ModelPath, and -CompareDX9.'
}
$keyframePoseMarker = if ($KeyframeParityMilliseconds -gt 0) {
	"Keyframe parity pose fixed at elapsed $KeyframeParityMilliseconds ms of ANIM_RUN"
} else {
	'Keyframe parity pose fixed at elapsed '
}
if ($IncludeInterfaceParity -and (-not $EngineIntegration -or -not $ModelPath)) {
	throw '-IncludeInterfaceParity and -InterfaceOnly require -EngineIntegration and -ModelPath.'
}
if ($ModelPath) { $ModelPath = (Resolve-Path -LiteralPath $ModelPath).Path }
if ($IncludeInterfaceParity -and $ShadowReceiver) {
	throw 'Interface parity cannot be combined with -ShadowReceiver.'
}
if ($MaxDX9MeanDifference -ge 0 -and -not $CompareDX9) {
	throw '-MaxDX9MeanDifference requires -CompareDX9.'
}
$drawingAssembly = [System.Drawing.Bitmap].Assembly.Location
$drawingPrimitivesAssembly = Join-Path (Split-Path $drawingAssembly) 'System.Drawing.Primitives.dll'
$drawingNativeAssemblies = @(Get-ChildItem (Split-Path $drawingAssembly) -Filter 'System.Private.Windows.*.dll' |
	ForEach-Object { $_.FullName })
Add-Type -AssemblyName System.Drawing

if (-not ('RendererParityNative' -as [type])) {
	$rendererParityHelperSource = @'
using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
public static class RendererParityNative
{
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
    [DllImport("user32.dll", SetLastError=true)] public static extern bool GetClientRect(IntPtr hwnd, out RECT rect);
    [DllImport("user32.dll", SetLastError=true)] public static extern bool ClientToScreen(IntPtr hwnd, ref POINT point);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern bool AllowSetForegroundWindow(int processId);
    [DllImport("user32.dll", SetLastError=true)] private static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint processId);
    [DllImport("user32.dll", SetLastError=true)] private static extern bool AttachThreadInput(uint attach, uint attachTo, bool attachState);
    [DllImport("user32.dll", SetLastError=true)] private static extern bool BringWindowToTop(IntPtr hwnd);
    [DllImport("user32.dll", SetLastError=true)] private static extern IntPtr SetActiveWindow(IntPtr hwnd);
    [DllImport("kernel32.dll")] private static extern uint GetCurrentThreadId();
    public static bool ActivateForCapture(IntPtr hwnd)
    {
        IntPtr foreground = GetForegroundWindow();
        uint foregroundProcess, targetProcess;
        uint foregroundThread = GetWindowThreadProcessId(foreground, out foregroundProcess);
        uint targetThread = GetWindowThreadProcessId(hwnd, out targetProcess);
        uint currentThread = GetCurrentThreadId();
        bool attachedForeground = foregroundThread != 0 && foregroundThread != currentThread &&
            AttachThreadInput(currentThread, foregroundThread, true);
        bool attachedTarget = targetThread != 0 && targetThread != currentThread &&
            AttachThreadInput(currentThread, targetThread, true);
        try
        {
            BringWindowToTop(hwnd);
            SetActiveWindow(hwnd);
            SetForegroundWindow(hwnd);
            return GetForegroundWindow() == hwnd;
        }
        finally
        {
            if (attachedTarget) AttachThreadInput(currentThread, targetThread, false);
            if (attachedForeground) AttachThreadInput(currentThread, foregroundThread, false);
        }
    }
    [DllImport("user32.dll", SetLastError=true)] public static extern bool SetWindowPos(IntPtr hwnd, IntPtr insertAfter, int x, int y, int width, int height, uint flags);
    [DllImport("user32.dll", SetLastError=true)] public static extern bool SetCursorPos(int x, int y);
    private static byte[] CopyRgbBytes(Bitmap bitmap, out int bytesPerPixel)
    {
        // Compare the decoded BGR channels in place: drawing a 32bpp RGB BMP into a 24bpp surface
        // can treat its unused high byte as alpha and composite RGB values before measurement.
        PixelFormat format = bitmap.PixelFormat;
        if (format != PixelFormat.Format24bppRgb && format != PixelFormat.Format32bppRgb &&
            format != PixelFormat.Format32bppArgb)
            throw new ArgumentException("Unsupported capture pixel format: " + format);
        bytesPerPixel = Image.GetPixelFormatSize(format) / 8;
        int rowBytes = bitmap.Width * bytesPerPixel;
        byte[] pixels = new byte[rowBytes * bitmap.Height];
        Rectangle bounds = new Rectangle(0, 0, bitmap.Width, bitmap.Height);
        BitmapData data = bitmap.LockBits(bounds, ImageLockMode.ReadOnly, format);
        try
        {
            for (int y = 0; y < bitmap.Height; ++y)
                Marshal.Copy(IntPtr.Add(data.Scan0, y * data.Stride), pixels, y * rowBytes, rowBytes);
        }
        finally { bitmap.UnlockBits(data); }
        return pixels;
    }
    public static long[] CompareBitmaps(string firstPath, string secondPath)
    {
        using (Bitmap firstSource = new Bitmap(firstPath))
        using (Bitmap secondSource = new Bitmap(secondPath))
        {
            if (firstSource.Width != secondSource.Width || firstSource.Height != secondSource.Height)
                throw new ArgumentException("Capture dimensions differ.");
            int firstBytesPerPixel, secondBytesPerPixel;
            byte[] firstPixels = CopyRgbBytes(firstSource, out firstBytesPerPixel);
            byte[] secondPixels = CopyRgbBytes(secondSource, out secondBytesPerPixel);
            long sum = 0, overOne = 0, overTen = 0;
            for (int y = 0; y < firstSource.Height; ++y)
            {
                int firstRow = y * firstSource.Width * firstBytesPerPixel;
                int secondRow = y * secondSource.Width * secondBytesPerPixel;
                for (int x = 0; x < firstSource.Width; ++x)
                {
                    int firstPixel = firstRow + x * firstBytesPerPixel;
                    int secondPixel = secondRow + x * secondBytesPerPixel;
                    int d0 = Math.Abs((int)firstPixels[firstPixel] - secondPixels[secondPixel]);
                    int d1 = Math.Abs((int)firstPixels[firstPixel + 1] - secondPixels[secondPixel + 1]);
                    int d2 = Math.Abs((int)firstPixels[firstPixel + 2] - secondPixels[secondPixel + 2]);
                    sum += d0 + d1 + d2;
                    int maximum = Math.Max(d0, Math.Max(d1, d2));
                    if (maximum > 1) ++overOne;
                    if (maximum > 10) ++overTen;
                }
            }
            return new long[] { sum, overOne, overTen, (long)firstSource.Width * firstSource.Height };
        }
    }
    public static long[] GetBitmapForegroundPixelCount(string path)
    {
        using (Bitmap bitmap = new Bitmap(path))
        {
            int bytesPerPixel;
            byte[] pixels = CopyRgbBytes(bitmap, out bytesPerPixel);
            long foreground = 0;
            for (int y = 0; y < bitmap.Height; ++y)
            {
                int row = y * bitmap.Width * bytesPerPixel;
                for (int x = 0; x < bitmap.Width; ++x)
                {
                    int pixel = row + x * bytesPerPixel;
                    if (pixels[pixel] < 245 || pixels[pixel + 1] < 245 || pixels[pixel + 2] < 245) ++foreground;
                }
            }
            return new long[] { foreground, (long)bitmap.Width * bitmap.Height };
        }
    }
}
'@
	Add-Type -TypeDefinition $rendererParityHelperSource -ReferencedAssemblies (@($drawingAssembly, $drawingPrimitivesAssembly) + $drawingNativeAssemblies)
}

function Set-CaptureForeground([IntPtr]$WindowHandle, [int]$ProcessId) {
	for ($attempt = 0; $attempt -lt 20; ++$attempt) {
		[void][RendererParityNative]::AllowSetForegroundWindow($ProcessId)
		if ([RendererParityNative]::ActivateForCapture($WindowHandle) -and
			[RendererParityNative]::GetForegroundWindow() -eq $WindowHandle) { return $true }
		Start-Sleep -Milliseconds 100
	}
	return $false
}

function Read-GPUCaptureLog([string]$Path) {
	for ($attempt = 0; $attempt -lt 8; ++$attempt) {
		try {
			if (Test-Path -LiteralPath $Path) { return [IO.File]::ReadAllText($Path) }
			return ''
		}
		catch [System.IO.IOException] {
			if ($attempt -eq 7) { throw }
			Start-Sleep -Milliseconds 40
		}
	}
	return ''
}

function Save-BackendCapture([string]$Backend) {
	$modeName = if ($ModelPath) { [IO.Path]::GetFileNameWithoutExtension($ModelPath) } else { $ModelVariant }
	$gpuCapturePath = Join-Path ([IO.Path]::GetTempPath()) "renderer-gpu-$Backend-$modeName.bmp"
	$gpuCaptureLogPath = Join-Path ([IO.Path]::GetTempPath()) "renderer-gpu-$Backend-$modeName.log"
	if ($EngineIntegration) {
		$arguments = @("-renderer-$Backend")
		if ($ModelPath) { $arguments += @('-parity', ('"' + $ModelPath + '"')) }
		if ($ModelPath -and -not $IncludeInterfaceParity) { $arguments += '-parity-3d' }
		if ($IncludeInterfaceParity) { $arguments += '-parity-ui' }
		if ($InterfaceOnly) { $arguments += '-parity-ui-only' }
		if ($ModelPath -and $ShadowReceiver) { $arguments += '-parity-shadow-receiver' }
		if ($ModelPath -and $CameraDistanceScale -ne 1.0) { $arguments += @('-parity-zoom', $CameraDistanceScale.ToString([Globalization.CultureInfo]::InvariantCulture)) }
		if ($ModelPath -and $LODLevel -gt 0) { $arguments += @('-parity-lod', $LODLevel) }
	}
	else {
		$arguments = @($Backend)
		if ($ModelPath) { $arguments += @('atm-file', ('"' + $ModelPath + '"')) }
		elseif ($ModelVariant -ne 'default') { $arguments += $ModelVariant }
	}
	$legacyModelRenderVariable = 'BASICENGINE_RENDERER_TEST_LEGACY_MODEL_RENDER'
	$previousLegacyModelRender = [Environment]::GetEnvironmentVariable($legacyModelRenderVariable, 'Process')
	$capturePathVariable = 'BASICENGINE_RENDERER_GPU_CAPTURE_PATH'
	$previousCapturePath = [Environment]::GetEnvironmentVariable($capturePathVariable, 'Process')
	$logVariable = 'BASICENGINE_RENDERER_LOG'
	$previousLogPath = [Environment]::GetEnvironmentVariable($logVariable, 'Process')
	$shaderVariable = 'BASICENGINE_RENDERER_SHADER_DIR'
	$previousShaderPath = [Environment]::GetEnvironmentVariable($shaderVariable, 'Process')
	$archiveVariable = 'BASICENGINE_RENDERER_ARCHIVE'
	$previousArchivePath = [Environment]::GetEnvironmentVariable($archiveVariable, 'Process')
	$noLightingFixtureVariable = 'BASICENGINE_RENDERER_TEST_LEGACY_NO_LIGHTING'
	$previousNoLightingFixture = [Environment]::GetEnvironmentVariable($noLightingFixtureVariable, 'Process')
	$lightingOverrideVariable = 'BASICENGINE_RENDERER_TEST_LEGACY_LIGHTING_OVERRIDE'
	$previousLightingOverride = [Environment]::GetEnvironmentVariable($lightingOverrideVariable, 'Process')
	$keyframeParityVariable = 'BASICENGINE_RENDERER_TEST_KEYFRAME_PARITY'
	$previousKeyframeParity = [Environment]::GetEnvironmentVariable($keyframeParityVariable, 'Process')
	$keyframeParityMillisecondsVariable = 'BASICENGINE_RENDERER_TEST_KEYFRAME_PARITY_MS'
	$previousKeyframeParityMilliseconds = [Environment]::GetEnvironmentVariable($keyframeParityMillisecondsVariable, 'Process')
	try {
		if ($LegacyModelRender) { [Environment]::SetEnvironmentVariable($legacyModelRenderVariable, '1', 'Process') }
		if ($LegacyNoLightingFixture) {
			[Environment]::SetEnvironmentVariable($noLightingFixtureVariable, '1', 'Process')
			$overrideValue = if ($LegacyLightingOverride) { '1' } else { '0' }
			[Environment]::SetEnvironmentVariable($lightingOverrideVariable, $overrideValue, 'Process')
		}
		if ($KeyframeParity) {
			[Environment]::SetEnvironmentVariable($keyframeParityVariable, '1', 'Process')
			[Environment]::SetEnvironmentVariable($keyframeParityMillisecondsVariable, [string]$KeyframeParityMilliseconds, 'Process')
		}
		Remove-Item -LiteralPath $gpuCapturePath, $gpuCaptureLogPath -Force -ErrorAction SilentlyContinue
		Set-Content -LiteralPath $gpuCaptureLogPath -Value '' -Encoding Ascii
		[Environment]::SetEnvironmentVariable($capturePathVariable, $gpuCapturePath, 'Process')
		[Environment]::SetEnvironmentVariable($logVariable, $gpuCaptureLogPath, 'Process')
		if ($EngineIntegration) {
			$shaderPath = Join-Path ([IO.Path]::GetDirectoryName($captureExecutable)) 'Shaders'
			if (-not (Test-Path -LiteralPath $shaderPath -PathType Container)) {
				$shaderPath = Join-Path $PSScriptRoot '..\..\build-engine-renderer-both-win32-root\Pub\LibCode\Renderer\renderer_sample_shaders'
			}
			if (-not (Test-Path -LiteralPath $shaderPath -PathType Container)) { throw "Renderer shaders not found: $shaderPath" }
			[Environment]::SetEnvironmentVariable($shaderVariable, (Resolve-Path -LiteralPath $shaderPath).Path, 'Process')
			$archivePath = Join-Path $captureWorkingDirectory 'Data\ContentArchive.tua'
			if (Test-Path -LiteralPath $archivePath -PathType Leaf) {
				[Environment]::SetEnvironmentVariable($archiveVariable, (Resolve-Path -LiteralPath $archivePath).Path, 'Process')
			}
		}
		$process = Start-Process -FilePath $captureExecutable -ArgumentList ($arguments -join ' ') -PassThru -WorkingDirectory $captureWorkingDirectory
	}
	finally {
		[Environment]::SetEnvironmentVariable($legacyModelRenderVariable, $previousLegacyModelRender, 'Process')
		[Environment]::SetEnvironmentVariable($capturePathVariable, $previousCapturePath, 'Process')
		[Environment]::SetEnvironmentVariable($logVariable, $previousLogPath, 'Process')
		[Environment]::SetEnvironmentVariable($shaderVariable, $previousShaderPath, 'Process')
		[Environment]::SetEnvironmentVariable($archiveVariable, $previousArchivePath, 'Process')
		[Environment]::SetEnvironmentVariable($noLightingFixtureVariable, $previousNoLightingFixture, 'Process')
		[Environment]::SetEnvironmentVariable($lightingOverrideVariable, $previousLightingOverride, 'Process')
		[Environment]::SetEnvironmentVariable($keyframeParityVariable, $previousKeyframeParity, 'Process')
		[Environment]::SetEnvironmentVariable($keyframeParityMillisecondsVariable, $previousKeyframeParityMilliseconds, 'Process')
	}
	try {
		$deadline = [DateTime]::UtcNow.AddSeconds(30)
		while ([DateTime]::UtcNow -lt $deadline) {
			$process.Refresh()
			if ($process.HasExited) { throw "$Backend sample exited before GPU frame readback (code $($process.ExitCode))." }
			$log = Read-GPUCaptureLog $gpuCaptureLogPath
			if ($log.Contains('Interface renderer command capture failed')) {
				throw "$Backend Interface command capture failed before GPU readback.`n$log"
			}
			if ($EngineIntegration -and $log.Contains('First frame: provider/draw=false')) {
				throw "$Backend Engine integration frame reported a failed model draw.`n$log"
			}
			if ($EngineIntegration -and -not $InterfaceOnly -and $log.Contains('Shadow pass: failed')) {
				throw "$Backend Engine integration shadow pass failed.`n$log"
			}
			$integrationFrameComplete = -not $EngineIntegration -or
				($log.Contains('First frame: provider/draw=true present=true') -and
				($InterfaceOnly -or $log.Contains('Shadow pass: completed')))
			if ((Test-Path -LiteralPath $gpuCapturePath) -and $log.Contains('GPU frame readback capture written') -and
				$integrationFrameComplete) {
				if ($KeyframeParity -and -not $log.Contains($keyframePoseMarker)) {
					throw "$Backend did not establish the fixed keyframe parity pose.`n$log"
				}
				$coverage = [RendererParityNative]::GetBitmapForegroundPixelCount($gpuCapturePath)
				if ($coverage[0] -lt ($coverage[1] * 0.001)) { throw "$Backend GPU readback is nearly blank ($($coverage[0]) non-background pixels of $($coverage[1])): $gpuCapturePath" }
				if ($ExpectedRendererLOD) {
					$sceneState = [regex]::Match($log, 'Scene draw state: .*highLOD=(\d+) mediumLOD=(\d+) lowLOD=(\d+)')
					if (-not $sceneState.Success) { throw "$Backend GPU capture log has no renderer LOD counters.`n$log" }
					$lodIndex = switch ($ExpectedRendererLOD) { 'high' { 1 } 'medium' { 2 } 'low' { 3 } }
					$selectedCount = [int]$sceneState.Groups[$lodIndex].Value
					$otherCount = 0
					for ($groupIndex = 1; $groupIndex -le 3; ++$groupIndex) {
						if ($groupIndex -ne $lodIndex) { $otherCount += [int]$sceneState.Groups[$groupIndex].Value }
					}
					if ($selectedCount -eq 0 -or $otherCount -ne 0) {
						throw "$Backend selected a different LOD than expected ($ExpectedRendererLOD).`n$($sceneState.Value)"
					}
				}
				return $gpuCapturePath
			}
			Start-Sleep -Milliseconds 50
		}
		$log = Read-GPUCaptureLog $gpuCaptureLogPath
		throw "$Backend sample did not produce a GPU readback within 30 seconds.`n$log"
	}
	finally {
		if (-not $process.HasExited) { $process.Kill(); [void]$process.WaitForExit(5000) }
		$process.Dispose()
	}
}

function Save-DX9Capture {
	$legacyExecutable = if ($EngineIntegration) { $captureExecutable } else { (Resolve-Path -LiteralPath $DX9Executable).Path }
	$dx9Arguments = '-parity'
	if ($ModelPath) {
		$dx9Arguments += ' "' + $ModelPath + '"'
		if (-not $IncludeInterfaceParity) { $dx9Arguments += ' -parity-3d' }
	}
	if ($IncludeInterfaceParity) { $dx9Arguments += ' -parity-ui' }
	if ($InterfaceOnly) { $dx9Arguments += ' -parity-ui-only' }
	if ($ModelPath -and $CameraDistanceScale -ne 1.0) { $dx9Arguments += ' -parity-zoom ' + $CameraDistanceScale.ToString([Globalization.CultureInfo]::InvariantCulture) }
	if ($ModelPath -and $LODLevel -gt 0) { $dx9Arguments += ' -parity-lod ' + $LODLevel }
	$legacyWorkingDirectory = if ($EngineIntegration) { $captureWorkingDirectory } else { [IO.Path]::GetDirectoryName($legacyExecutable) }
	$modeName = if ($ModelPath) { [IO.Path]::GetFileNameWithoutExtension($ModelPath) } else { $ModelVariant }
	$gpuCapturePath = Join-Path ([IO.Path]::GetTempPath()) "renderer-gpu-dx9-$modeName.bmp"
	$gpuCaptureLogPath = Join-Path ([IO.Path]::GetTempPath()) "renderer-gpu-dx9-$modeName.log"
	$capturePathVariable = 'BASICENGINE_RENDERER_GPU_CAPTURE_PATH'
	$previousCapturePath = [Environment]::GetEnvironmentVariable($capturePathVariable, 'Process')
	$logVariable = 'BASICENGINE_RENDERER_LOG'
	$previousLogPath = [Environment]::GetEnvironmentVariable($logVariable, 'Process')
	$keyframeParityVariable = 'BASICENGINE_RENDERER_TEST_KEYFRAME_PARITY'
	$previousKeyframeParity = [Environment]::GetEnvironmentVariable($keyframeParityVariable, 'Process')
	$keyframeParityMillisecondsVariable = 'BASICENGINE_RENDERER_TEST_KEYFRAME_PARITY_MS'
	$previousKeyframeParityMilliseconds = [Environment]::GetEnvironmentVariable($keyframeParityMillisecondsVariable, 'Process')
	try {
		if ($EngineIntegration) {
			Remove-Item -LiteralPath $gpuCapturePath, $gpuCaptureLogPath -Force -ErrorAction SilentlyContinue
			[Environment]::SetEnvironmentVariable($capturePathVariable, $gpuCapturePath, 'Process')
			Set-Content -LiteralPath $gpuCaptureLogPath -Value '' -Encoding Ascii
			[Environment]::SetEnvironmentVariable($logVariable, $gpuCaptureLogPath, 'Process')
		}
		if ($KeyframeParity) {
			[Environment]::SetEnvironmentVariable($keyframeParityVariable, '1', 'Process')
			[Environment]::SetEnvironmentVariable($keyframeParityMillisecondsVariable, [string]$KeyframeParityMilliseconds, 'Process')
		}
		$process = Start-Process -FilePath $legacyExecutable -ArgumentList $dx9Arguments -PassThru -WorkingDirectory $legacyWorkingDirectory
	}
	finally {
		[Environment]::SetEnvironmentVariable($capturePathVariable, $previousCapturePath, 'Process')
		[Environment]::SetEnvironmentVariable($logVariable, $previousLogPath, 'Process')
		[Environment]::SetEnvironmentVariable($keyframeParityVariable, $previousKeyframeParity, 'Process')
		[Environment]::SetEnvironmentVariable($keyframeParityMillisecondsVariable, $previousKeyframeParityMilliseconds, 'Process')
	}
	$bitmap = $null
	try {
		if ($EngineIntegration) {
			$deadline = [DateTime]::UtcNow.AddSeconds(30)
			$interfaceDrawStallDeadline = $null
			$dx9ReadbackFailureLimit = 180
			while (-not (Test-Path -LiteralPath $gpuCapturePath -PathType Leaf) -and [DateTime]::UtcNow -lt $deadline) {
				$process.Refresh()
				if ($process.HasExited) { throw "DX9 renderer exited before GPU frame readback (code $($process.ExitCode))." }
				$log = Read-GPUCaptureLog $gpuCaptureLogPath
				if ($log.Contains('DX9 parity backbuffer readback failed')) {
					$failedReadbacks = [regex]::Matches($log, 'DX9 parity backbuffer readback failed').Count
					if ($failedReadbacks -ge $dx9ReadbackFailureLimit) { throw "DX9 backbuffer readback failed $failedReadbacks times.`n$log" }
				}
				if ($log.Contains('DX9 parity InterfaceDraw started') -and -not $log.Contains('DX9 parity InterfaceDraw completed')) {
					if ($interfaceDrawStallDeadline -eq $null) { $interfaceDrawStallDeadline = [DateTime]::UtcNow.AddSeconds(8) }
					elseif ([DateTime]::UtcNow -ge $interfaceDrawStallDeadline) { throw "DX9 InterfaceDraw stalled for 8 seconds.`n$log" }
				}
				else { $interfaceDrawStallDeadline = $null }
				Start-Sleep -Milliseconds 50
			}
			if (-not (Test-Path -LiteralPath $gpuCapturePath -PathType Leaf)) {
				$log = Read-GPUCaptureLog $gpuCaptureLogPath
				throw "DX9 renderer did not produce a GPU readback within 30 seconds.`n$log"
			}
			$coverage = [RendererParityNative]::GetBitmapForegroundPixelCount($gpuCapturePath)
			if ($coverage[0] -lt ($coverage[1] * 0.001)) { throw "DX9 GPU readback is nearly blank ($($coverage[0]) non-background pixels of $($coverage[1])): $gpuCapturePath" }
			if ($KeyframeParity) {
				$log = Read-GPUCaptureLog $gpuCaptureLogPath
				if (-not $log.Contains($keyframePoseMarker)) {
					throw "DX9 did not establish the fixed keyframe parity pose.`n$log"
				}
			}
			return $gpuCapturePath
		}
		$deadline = [DateTime]::UtcNow.AddSeconds(30)
		while ($process.MainWindowHandle -eq [IntPtr]::Zero -and [DateTime]::UtcNow -lt $deadline) {
			Start-Sleep -Milliseconds 100
			$process.Refresh()
			if ($process.HasExited) { throw "DX9 sample exited before creating its window (code $($process.ExitCode))." }
		}
		$handle = $process.MainWindowHandle
		if ($handle -eq [IntPtr]::Zero) { throw 'DX9 sample window did not appear within 30 seconds.' }
		[void][RendererParityNative]::SetWindowPos($handle, [IntPtr]::new(-1), 40, 40, 0, 0, 0x0001 -bor 0x0040)
		if (-not (Set-CaptureForeground $handle $process.Id)) { throw 'DX9 sample could not be brought to the foreground for a trusted capture.' }
		[void][RendererParityNative]::SetCursorPos(0, 0)
		Start-Sleep -Milliseconds $SettleMilliseconds
		if ([RendererParityNative]::GetForegroundWindow() -ne $handle) { throw 'DX9 sample is obscured by another foreground window; capture was not trusted.' }
		$rect = New-Object RendererParityNative+RECT
		if (-not [RendererParityNative]::GetClientRect($handle, [ref]$rect)) { throw 'Could not read DX9 client rectangle.' }
		$width = $rect.Right - $rect.Left
		$height = $rect.Bottom - $rect.Top
		if ($width -le 0 -or $height -le 0) { throw "DX9 client area is empty ($width x $height)." }
		$point = New-Object RendererParityNative+POINT
		$point.X = $rect.Left
		$point.Y = $rect.Top
		if (-not [RendererParityNative]::ClientToScreen($handle, [ref]$point)) { throw 'Could not locate DX9 client area on screen.' }
		$bitmap = New-Object System.Drawing.Bitmap($width, $height, [System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
		$graphics = [System.Drawing.Graphics]::FromImage($bitmap)
		try { $graphics.CopyFromScreen($point.X, $point.Y, 0, 0, $bitmap.Size) }
		finally { $graphics.Dispose() }
		$path = Join-Path ([IO.Path]::GetTempPath()) 'renderer-parity-dx9.png'
		$bitmap.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
		$coverage = [RendererParityNative]::GetBitmapForegroundPixelCount($path)
		if ($coverage[0] -lt ($coverage[1] * 0.001)) { throw "DX9 capture is nearly blank ($($coverage[0]) non-background pixels of $($coverage[1])): $path" }
		return $path
	}
	finally {
		if ($bitmap -ne $null) { $bitmap.Dispose() }
		if (-not $process.HasExited) { $process.Kill(); [void]$process.WaitForExit(5000) }
		$process.Dispose()
	}
}

$dx12Path = Save-BackendCapture 'dx12'
$vulkanPath = Save-BackendCapture 'vulkan'
$dx12 = [System.Drawing.Bitmap]::new($dx12Path)
$vulkan = [System.Drawing.Bitmap]::new($vulkanPath)
try {
	if ($dx12.Width -ne $vulkan.Width -or $dx12.Height -ne $vulkan.Height) {
		throw "Capture dimensions differ: DX12 $($dx12.Width)x$($dx12.Height), Vulkan $($vulkan.Width)x$($vulkan.Height)."
	}
	$metrics = [RendererParityNative]::CompareBitmaps($dx12Path, $vulkanPath)
	$sum = $metrics[0]
	$overOne = $metrics[1]
	$overTen = $metrics[2]
	$pixelCount = $metrics[3]
	$meanDifference = $sum / (3.0 * $pixelCount)
	[pscustomobject]@{
		Width = $dx12.Width
		Height = $dx12.Height
		Pixels = $pixelCount
		MeanAbsoluteRGBDifference = [Math]::Round($sum / (3.0 * $pixelCount), 4)
		PixelsOver1ChannelDifferencePercent = [Math]::Round(100.0 * $overOne / $pixelCount, 4)
		PixelsOver10ChannelDifferencePercent = [Math]::Round(100.0 * $overTen / $pixelCount, 4)
		DX12Capture = $dx12Path
		VulkanCapture = $vulkanPath
	}
	if ($MaxBackendMeanDifference -ge 0 -and $meanDifference -gt $MaxBackendMeanDifference) {
		throw "DX12/Vulkan mean RGB difference $([Math]::Round($meanDifference, 4)) exceeds limit $MaxBackendMeanDifference."
	}
}
finally {
	$dx12.Dispose()
	$vulkan.Dispose()
}

if ($CompareDX9) {
	$dx9Path = Save-DX9Capture
	$dx9 = [System.Drawing.Bitmap]::new($dx9Path)
	$dx12 = [System.Drawing.Bitmap]::new($dx12Path)
	try {
		if ($dx12.Width -ne $dx9.Width -or $dx12.Height -ne $dx9.Height) {
			throw "Capture dimensions differ: DX12 $($dx12.Width)x$($dx12.Height), DX9 $($dx9.Width)x$($dx9.Height)."
		}
		$metrics = [RendererParityNative]::CompareBitmaps($dx12Path, $dx9Path)
		$sum = $metrics[0]
		$overOne = $metrics[1]
		$overTen = $metrics[2]
		$pixelCount = $metrics[3]
		$meanDifference = $sum / (3.0 * $pixelCount)
		[pscustomobject]@{
			Comparison = 'DX12 versus DX9'
			Width = $dx12.Width
			Height = $dx12.Height
			Pixels = $pixelCount
			MeanAbsoluteRGBDifference = [Math]::Round($sum / (3.0 * $pixelCount), 4)
			PixelsOver1ChannelDifferencePercent = [Math]::Round(100.0 * $overOne / $pixelCount, 4)
			PixelsOver10ChannelDifferencePercent = [Math]::Round(100.0 * $overTen / $pixelCount, 4)
			DX12Capture = $dx12Path
			DX9Capture = $dx9Path
		}
		if ($MaxDX9MeanDifference -ge 0 -and $meanDifference -gt $MaxDX9MeanDifference) {
			throw "DX12/DX9 mean RGB difference $([Math]::Round($meanDifference, 4)) exceeds limit $MaxDX9MeanDifference."
		}
	}
	finally {
		$dx12.Dispose()
		$dx9.Dispose()
	}
}
