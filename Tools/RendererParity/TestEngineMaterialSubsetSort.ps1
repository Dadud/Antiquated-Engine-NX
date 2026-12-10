param(
	[string]$Executable = (Join-Path $PSScriptRoot '..\..\build-dx12-win\Pub\LibCode\Renderer\Debug\RendererBackendSample.exe')
)

$ErrorActionPreference = 'Stop'
$Executable = (Resolve-Path -LiteralPath $Executable).Path
$workingDirectory = Split-Path -Parent $Executable
$captureDirectory = Join-Path ([IO.Path]::GetTempPath()) 'renderer-material-subset-sort'
New-Item -ItemType Directory -Path $captureDirectory -Force | Out-Null
$oldCapturePath = [Environment]::GetEnvironmentVariable('BASICENGINE_RENDERER_GPU_CAPTURE_PATH', 'Process')
$oldLogPath = [Environment]::GetEnvironmentVariable('BASICENGINE_RENDERER_LOG', 'Process')
Add-Type -AssemblyName System.Drawing
$drawingAssembly = [System.Drawing.Bitmap].Assembly.Location
$drawingPrimitivesAssembly = Join-Path (Split-Path $drawingAssembly) 'System.Drawing.Primitives.dll'
$drawingNativeAssemblies = @(Get-ChildItem (Split-Path $drawingAssembly) -Filter 'System.Private.Windows.*.dll' |
	ForEach-Object { $_.FullName })
if (-not ('MaterialSortImageCompare' -as [type])) {
	Add-Type -ReferencedAssemblies (@($drawingAssembly, $drawingPrimitivesAssembly) + $drawingNativeAssemblies) -TypeDefinition @'
using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
public static class MaterialSortImageCompare
{
	public static double MeanDifference(string firstPath, string secondPath)
	{
		using (Bitmap first = new Bitmap(firstPath))
		using (Bitmap second = new Bitmap(secondPath))
		{
			if (first.Width != second.Width || first.Height != second.Height)
				throw new ArgumentException("Backend capture dimensions differ.");
			Rectangle rect = new Rectangle(0, 0, first.Width, first.Height);
			BitmapData a = first.LockBits(rect, ImageLockMode.ReadOnly, PixelFormat.Format32bppRgb);
			BitmapData b = second.LockBits(rect, ImageLockMode.ReadOnly, PixelFormat.Format32bppRgb);
			try
			{
				byte[] ap = new byte[first.Width * first.Height * 4];
				byte[] bp = new byte[ap.Length];
				for (int y = 0; y < first.Height; ++y)
				{
					Marshal.Copy(IntPtr.Add(a.Scan0, y * a.Stride), ap, y * first.Width * 4, first.Width * 4);
					Marshal.Copy(IntPtr.Add(b.Scan0, y * b.Stride), bp, y * first.Width * 4, first.Width * 4);
				}
				long sum = 0;
				for (int i = 0; i < ap.Length; i += 4)
					sum += Math.Abs((int)ap[i] - bp[i]) + Math.Abs((int)ap[i + 1] - bp[i + 1]) + Math.Abs((int)ap[i + 2] - bp[i + 2]);
				return (double)sum / (first.Width * first.Height * 3);
			}
			finally { first.UnlockBits(a); second.UnlockBits(b); }
		}
	}
}
'@
}
Push-Location $workingDirectory
try {
	$captures = @{}
	foreach ($backend in @('dx12', 'vulkan')) {
		$capture = Join-Path $captureDirectory "$backend.bmp"
		$log = Join-Path $captureDirectory "$backend.log"
		Remove-Item -LiteralPath $capture, $log -Force -ErrorAction SilentlyContinue
		[Environment]::SetEnvironmentVariable('BASICENGINE_RENDERER_GPU_CAPTURE_PATH', $capture, 'Process')
		[Environment]::SetEnvironmentVariable('BASICENGINE_RENDERER_LOG', $log, 'Process')
		$output = & $Executable $backend blend-sort-smoke 2>&1 | Out-String
		$exitCode = $LASTEXITCODE
		$logText = if (Test-Path -LiteralPath $log) { Get-Content -LiteralPath $log -Raw } else { '' }
		if ($exitCode -ne 0 -or $output -notmatch 'Engine transparent subset sort smoke passed\.' -or
			$logText -notmatch 'GPU frame readback capture written' -or -not (Test-Path -LiteralPath $capture)) {
			throw "$backend material subset sort smoke or GPU capture failed (exit $exitCode).`n$output`n$logText"
		}
		$captures[$backend] = $capture
		Write-Host "$backend passed: opaque and two depth-overlapping blended Engine subsets rendered and captured."
	}
	$meanDifference = [MaterialSortImageCompare]::MeanDifference($captures.dx12, $captures.vulkan)
	Write-Host ("DX12/Vulkan mean RGB difference: {0:F4}" -f $meanDifference)
	if ($meanDifference -gt 0.01) { throw "Material subset sort backend image difference $meanDifference exceeds 0.01." }
}
finally {
	[Environment]::SetEnvironmentVariable('BASICENGINE_RENDERER_GPU_CAPTURE_PATH', $oldCapturePath, 'Process')
	[Environment]::SetEnvironmentVariable('BASICENGINE_RENDERER_LOG', $oldLogPath, 'Process')
	Pop-Location
}
