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
	,[switch]$ShadowReceiver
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
	[IO.Path]::GetDirectoryName($captureExecutable)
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
if ($ShadowReceiver -and (-not $EngineIntegration -or -not $ModelPath -or $CompareDX9)) {
	throw '-ShadowReceiver requires -EngineIntegration and -ModelPath, and cannot be combined with -CompareDX9 because the ground plane is renderer-only.'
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
    public static long[] CompareBitmaps(string firstPath, string secondPath)
    {
        using (Bitmap firstSource = new Bitmap(firstPath))
        using (Bitmap secondSource = new Bitmap(secondPath))
        using (Bitmap first = new Bitmap(firstSource.Width, firstSource.Height, PixelFormat.Format24bppRgb))
        using (Bitmap second = new Bitmap(secondSource.Width, secondSource.Height, PixelFormat.Format24bppRgb))
        {
            if (first.Width != second.Width || first.Height != second.Height)
                throw new ArgumentException("Capture dimensions differ.");
            using (Graphics graphics = Graphics.FromImage(first)) graphics.DrawImageUnscaled(firstSource, 0, 0);
            using (Graphics graphics = Graphics.FromImage(second)) graphics.DrawImageUnscaled(secondSource, 0, 0);
            Rectangle bounds = new Rectangle(0, 0, first.Width, first.Height);
            BitmapData firstData = first.LockBits(bounds, ImageLockMode.ReadOnly, PixelFormat.Format24bppRgb);
            BitmapData secondData = second.LockBits(bounds, ImageLockMode.ReadOnly, PixelFormat.Format24bppRgb);
            try
            {
                int rowBytes = first.Width * 3;
                byte[] firstRow = new byte[rowBytes];
                byte[] secondRow = new byte[rowBytes];
                long sum = 0, overOne = 0, overTen = 0;
                for (int y = 0; y < first.Height; ++y)
                {
                    Marshal.Copy(IntPtr.Add(firstData.Scan0, y * firstData.Stride), firstRow, 0, rowBytes);
                    Marshal.Copy(IntPtr.Add(secondData.Scan0, y * secondData.Stride), secondRow, 0, rowBytes);
                    for (int x = 0; x < rowBytes; x += 3)
                    {
                        int d0 = Math.Abs((int)firstRow[x] - secondRow[x]);
                        int d1 = Math.Abs((int)firstRow[x + 1] - secondRow[x + 1]);
                        int d2 = Math.Abs((int)firstRow[x + 2] - secondRow[x + 2]);
                        sum += d0 + d1 + d2;
                        int maximum = Math.Max(d0, Math.Max(d1, d2));
                        if (maximum > 1) ++overOne;
                        if (maximum > 10) ++overTen;
                    }
                }
                return new long[] { sum, overOne, overTen, (long)first.Width * first.Height };
            }
            finally
            {
                first.UnlockBits(firstData);
                second.UnlockBits(secondData);
            }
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

function Save-BackendCapture([string]$Backend) {
	if ($EngineIntegration) {
		$arguments = @("-renderer-$Backend")
		if ($ModelPath) { $arguments += @('-parity', ('"' + $ModelPath + '"')) }
		if ($ModelPath) { $arguments += '-parity-3d' }
		if ($ModelPath -and $ShadowReceiver) { $arguments += '-parity-shadow-receiver' }
		if ($ModelPath -and $CameraDistanceScale -ne 1.0) { $arguments += @('-parity-zoom', $CameraDistanceScale.ToString([Globalization.CultureInfo]::InvariantCulture)) }
		if ($ModelPath -and $LODLevel -gt 0) { $arguments += @('-parity-lod', $LODLevel) }
	}
	else {
		$arguments = @($Backend)
		if ($ModelPath) { $arguments += @('atm-file', ('"' + $ModelPath + '"')) }
		elseif ($ModelVariant -ne 'default') { $arguments += $ModelVariant }
	}
	$process = Start-Process -FilePath $captureExecutable -ArgumentList ($arguments -join ' ') -PassThru -WorkingDirectory $captureWorkingDirectory
	$bitmap = $null
	try {
		$deadline = [DateTime]::UtcNow.AddSeconds(30)
		while ($process.MainWindowHandle -eq [IntPtr]::Zero -and [DateTime]::UtcNow -lt $deadline) {
			Start-Sleep -Milliseconds 100
			$process.Refresh()
			if ($process.HasExited) { throw "$Backend sample exited before creating its window (code $($process.ExitCode))." }
		}
		$handle = $process.MainWindowHandle
		if ($handle -eq [IntPtr]::Zero) { throw "$Backend sample window did not appear within 30 seconds." }
		[void][RendererParityNative]::SetWindowPos($handle, [IntPtr]::new(-1), 40, 40, 0, 0, 0x0001 -bor 0x0040)
		if (-not (Set-CaptureForeground $handle $process.Id)) { throw "$Backend sample could not be brought to the foreground for a trusted capture." }
		[void][RendererParityNative]::SetCursorPos(0, 0)
		Start-Sleep -Milliseconds $SettleMilliseconds
		if ([RendererParityNative]::GetForegroundWindow() -ne $handle) { throw "$Backend sample is obscured by another foreground window; capture was not trusted." }
		$rect = New-Object RendererParityNative+RECT
		if (-not [RendererParityNative]::GetClientRect($handle, [ref]$rect)) { throw "Could not read $Backend client rectangle." }
		$width = $rect.Right - $rect.Left
		$height = $rect.Bottom - $rect.Top
		if ($width -le 0 -or $height -le 0) { throw "$Backend client area is empty ($width x $height)." }
		$point = New-Object RendererParityNative+POINT
		$point.X = $rect.Left
		$point.Y = $rect.Top
		if (-not [RendererParityNative]::ClientToScreen($handle, [ref]$point)) { throw "Could not locate $Backend client area on screen." }
		$bitmap = New-Object System.Drawing.Bitmap($width, $height, [System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
		$graphics = [System.Drawing.Graphics]::FromImage($bitmap)
		try { $graphics.CopyFromScreen($point.X, $point.Y, 0, 0, $bitmap.Size) }
		finally { $graphics.Dispose() }
		$modeName = if ($ModelPath) { [IO.Path]::GetFileNameWithoutExtension($ModelPath) } else { $ModelVariant }
		$path = Join-Path ([IO.Path]::GetTempPath()) "renderer-parity-$Backend-$modeName.png"
		$bitmap.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
		return $path
	}
	finally {
		if ($bitmap -ne $null) { $bitmap.Dispose() }
		if (-not $process.HasExited) { $process.Kill(); [void]$process.WaitForExit(5000) }
		$process.Dispose()
	}
}

function Save-DX9Capture {
	$legacyExecutable = if ($EngineIntegration) { $captureExecutable } else { (Resolve-Path -LiteralPath $DX9Executable).Path }
	$dx9Arguments = '-parity'
	if ($ModelPath) { $dx9Arguments += ' "' + $ModelPath + '" -parity-3d' }
	if ($ModelPath -and $CameraDistanceScale -ne 1.0) { $dx9Arguments += ' -parity-zoom ' + $CameraDistanceScale.ToString([Globalization.CultureInfo]::InvariantCulture) }
	if ($ModelPath -and $LODLevel -gt 0) { $dx9Arguments += ' -parity-lod ' + $LODLevel }
	$process = Start-Process -FilePath $legacyExecutable -ArgumentList $dx9Arguments -PassThru -WorkingDirectory ([IO.Path]::GetDirectoryName($legacyExecutable))
	$bitmap = $null
	try {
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
