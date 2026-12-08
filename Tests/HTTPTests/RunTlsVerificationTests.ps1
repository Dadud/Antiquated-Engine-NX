param(
	[string]$VcVarsPath = ""
)

$ErrorActionPreference = "Stop"
$repo = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path

if ($VcVarsPath -eq "") {
	$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
	if (Test-Path $vswhere) {
		$VcVarsPath = (& $vswhere -latest -products '*' -find "VC\Auxiliary\Build\vcvars32.bat" | Select-Object -First 1)
	}
}
if (-not (Test-Path $VcVarsPath)) {
	throw "Visual Studio x86 build environment not found. Pass -VcVarsPath with the path to vcvars32.bat."
}

$testRoot = Join-Path $env:TEMP ("AntiquatedEngine-http-tls-" + [guid]::NewGuid().ToString("N"))
$null = New-Item -ItemType Directory -Path $testRoot
$env:HTTP_TEST_VCVARS = $VcVarsPath
$env:HTTP_TEST_OUT = $testRoot
$env:HTTP_TEST_REPO = $repo

$serverType = @"
using System;
using System.IO;
using System.Net;
using System.Net.Security;
using System.Net.Sockets;
using System.Security.Authentication;
using System.Security.Cryptography.X509Certificates;
using System.Text;
using System.Threading.Tasks;

public sealed class LoopbackTlsServer : IDisposable
{
    private readonly TcpListener ipv4;
    private readonly TcpListener ipv6;
    private readonly X509Certificate2 certificate;
    private readonly Task worker;
    public int Port { get; private set; }
    public bool ReceivedRequest { get; private set; }
    public string Error { get; private set; }

    public LoopbackTlsServer(X509Certificate2 serverCertificate)
    {
        certificate = serverCertificate;
        ipv4 = new TcpListener(IPAddress.Loopback, 0);
        ipv4.Start();
        Port = ((IPEndPoint)ipv4.LocalEndpoint).Port;
        ipv6 = new TcpListener(IPAddress.IPv6Loopback, Port);
        ipv6.Server.DualMode = false;
        ipv6.Start();
        worker = Task.Run((Action)Serve);
    }

    private void Serve()
    {
        try
        {
            Task<TcpClient> accept4 = ipv4.AcceptTcpClientAsync();
            Task<TcpClient> accept6 = ipv6.AcceptTcpClientAsync();
            Task<TcpClient> completed = Task.WhenAny(accept4, accept6).GetAwaiter().GetResult();
            TcpClient client = completed.GetAwaiter().GetResult();
            ipv4.Stop();
            ipv6.Stop();
            using (client)
            using (SslStream stream = new SslStream(client.GetStream(), false))
            {
                stream.AuthenticateAsServer(certificate, false, SslProtocols.Tls12, false);
                byte[] request = new byte[4096];
                ReceivedRequest = stream.Read(request, 0, request.Length) > 0;
                byte[] response = Encoding.ASCII.GetBytes("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nok");
                stream.Write(response, 0, response.Length);
                stream.Flush();
            }
        }
        catch (Exception ex)
        {
            // A rejected certificate closes the TLS handshake; that is expected in two cases.
            Error = ex.ToString();
        }
    }

    public bool WaitForServer()
    {
        return worker.Wait(TimeSpan.FromSeconds(5));
    }

    public void Dispose()
    {
        ipv4.Stop();
        ipv6.Stop();
    }
}
"@

$certificateThumbprints = @()
$oldCaBundle = $env:ANTIQUE_HTTP_CA_BUNDLE
$rootPath = Join-Path $testRoot "test-root.cer"
$rootPemPath = Join-Path $testRoot "test-root.pem"

try {
	Add-Type -TypeDefinition $serverType -Language CSharp
	$rootCert = New-SelfSignedCertificate -Subject "CN=Antiquated Engine TLS Test Root" -CertStoreLocation Cert:\CurrentUser\My -KeyAlgorithm RSA -KeyLength 2048 -HashAlgorithm SHA256 -KeyExportPolicy Exportable -KeyUsage CertSign,CRLSign,DigitalSignature -NotAfter (Get-Date).AddDays(2) -TextExtension @("2.5.29.19={critical}{text}ca=1")
	$certificateThumbprints += $rootCert.Thumbprint
	$trustedCert = New-SelfSignedCertificate -DnsName "localhost" -CertStoreLocation Cert:\CurrentUser\My -Signer $rootCert -KeyAlgorithm RSA -KeyLength 2048 -HashAlgorithm SHA256 -KeyExportPolicy Exportable -NotAfter (Get-Date).AddDays(2) -TextExtension @("2.5.29.19={critical}{text}ca=0", "2.5.29.37={text}1.3.6.1.5.5.7.3.1")
	$certificateThumbprints += $trustedCert.Thumbprint
	$wrongHostCert = New-SelfSignedCertificate -DnsName "wrong-host.invalid" -CertStoreLocation Cert:\CurrentUser\My -Signer $rootCert -KeyAlgorithm RSA -KeyLength 2048 -HashAlgorithm SHA256 -KeyExportPolicy Exportable -NotAfter (Get-Date).AddDays(2) -TextExtension @("2.5.29.19={critical}{text}ca=0", "2.5.29.37={text}1.3.6.1.5.5.7.3.1")
	$certificateThumbprints += $wrongHostCert.Thumbprint

	Export-Certificate -Cert $rootCert -FilePath $rootPath -Type CERT | Out-Null
	$rootBase64 = [Convert]::ToBase64String([IO.File]::ReadAllBytes($rootPath))
	$rootLines = for ($offset = 0; $offset -lt $rootBase64.Length; $offset += 64) { $rootBase64.Substring($offset, [Math]::Min(64, $rootBase64.Length - $offset)) }
	$rootPem = "-----BEGIN CERTIFICATE-----`r`n" + ($rootLines -join "`r`n") + "`r`n-----END CERTIFICATE-----`r`n"
	[IO.File]::WriteAllText($rootPemPath, $rootPem, [Text.Encoding]::ASCII)
	Push-Location $repo
	try {
		& "$PSScriptRoot\build_tls_probe.cmd"
		if ($LASTEXITCODE -ne 0) { throw "TLS probe build failed with exit code $LASTEXITCODE." }
	} finally {
		Pop-Location
	}

	$probe = Join-Path $testRoot "HTTPFetchTlsProbe.exe"
	$env:ANTIQUE_HTTP_CA_BUNDLE = $rootPemPath
	$trustedServer = [LoopbackTlsServer]::new($trustedCert)
	try {
		$probeOutput = & $probe "https://localhost:$($trustedServer.Port)/" 200 2>&1
		$probeExitCode = $LASTEXITCODE
		$serverFinished = $trustedServer.WaitForServer()
		if ($probeExitCode -ne 0 -or -not $serverFinished -or -not $trustedServer.ReceivedRequest) { throw "Trusted local certificate check failed (exit=$probeExitCode, serverFinished=$serverFinished, receivedRequest=$($trustedServer.ReceivedRequest), serverError=$($trustedServer.Error), output=$probeOutput)." }
	} finally { $trustedServer.Dispose() }

	$wrongHostServer = [LoopbackTlsServer]::new($wrongHostCert)
	try {
		& $probe "https://localhost:$($wrongHostServer.Port)/" -3
		if ($LASTEXITCODE -ne 0) { throw "A trusted certificate for the wrong hostname was accepted." }
		$null = $wrongHostServer.WaitForServer()
	} finally { $wrongHostServer.Dispose() }

	Remove-Item Env:ANTIQUE_HTTP_CA_BUNDLE -ErrorAction SilentlyContinue
	$untrustedServer = [LoopbackTlsServer]::new($trustedCert)
	try {
		& $probe "https://localhost:$($untrustedServer.Port)/" -3
		if ($LASTEXITCODE -ne 0) { throw "An untrusted certificate was accepted." }
		$null = $untrustedServer.WaitForServer()
	} finally { $untrustedServer.Dispose() }

	Write-Output "HTTP TLS verification tests passed (trusted CA, hostname mismatch, untrusted CA)."
} finally {
	if ($null -ne $oldCaBundle) { $env:ANTIQUE_HTTP_CA_BUNDLE = $oldCaBundle } else { Remove-Item Env:ANTIQUE_HTTP_CA_BUNDLE -ErrorAction SilentlyContinue }
	foreach ($thumbprint in $certificateThumbprints) {
		Remove-Item -LiteralPath ("Cert:\CurrentUser\My\" + $thumbprint) -Force -ErrorAction SilentlyContinue
	}
	if (Test-Path $testRoot) {
		$resolvedRoot = (Resolve-Path -LiteralPath $testRoot).Path
		$tempRoot = (Resolve-Path -LiteralPath $env:TEMP).Path.TrimEnd('\') + '\'
		if (-not $resolvedRoot.StartsWith($tempRoot, [StringComparison]::OrdinalIgnoreCase)) { throw "Refusing to remove test files outside TEMP: $resolvedRoot" }
		Remove-Item -LiteralPath $resolvedRoot -Recurse -Force
	}
}
