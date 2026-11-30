param(
	[Parameter(Mandatory = $true)]
	[string] $Exe
)

$ErrorActionPreference = 'Stop'
if (-not (Test-Path -LiteralPath $Exe -PathType Leaf))
{
	throw "Executable not found: $Exe"
}

$companyName = ([string](Read-Host 'Company name for the signing certificate')).Trim()
if ([string]::IsNullOrWhiteSpace($companyName))
{
	throw 'Enter a company name to sign the executable.'
}

$distinguishedName = [System.Security.Cryptography.X509Certificates.X500DistinguishedName]::new(('CN="{0}"' -f $companyName.Replace('"', '""')))
$subject = $distinguishedName.Decode([System.Security.Cryptography.X509Certificates.X500DistinguishedNameFlags]::UseCommas)
$now = Get-Date
$certificate = Get-ChildItem Cert:\CurrentUser\My -CodeSigningCert | Where-Object { $_.Subject -eq $subject -and $_.HasPrivateKey -and $_.NotBefore -le $now -and $_.NotAfter -gt $now } | Select-Object -First 1
if (-not $certificate)
{
	$certificate = New-SelfSignedCertificate -Type CodeSigningCert -Subject $subject -FriendlyName "$companyName code signing" -CertStoreLocation Cert:\CurrentUser\My -NotAfter $now.AddYears(10) -KeyAlgorithm RSA -KeyLength 3072 -HashAlgorithm SHA256
	Write-Output "Created signing certificate $($certificate.Thumbprint)."
}

$timestamp = 'http://timestamp.digicert.com'
$signTool = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\signtool.exe" -ErrorAction SilentlyContinue | Sort-Object FullName | Select-Object -Last 1
if ($signTool)
{
	& $signTool.FullName sign /fd sha256 /sha1 $certificate.Thumbprint /tr $timestamp /td sha256 $Exe
	if ($LASTEXITCODE -ne 0)
	{
		exit $LASTEXITCODE
	}

	$signature = Get-AuthenticodeSignature -LiteralPath $Exe
}
else
{
	$signature = Set-AuthenticodeSignature -LiteralPath $Exe -Certificate $certificate -HashAlgorithm SHA256 -TimestampServer $timestamp
}

if ($signature.Status -notin @('Valid', 'NotTrusted', 'UnknownError') -or $signature.SignerCertificate.Thumbprint -ne $certificate.Thumbprint -or -not $signature.TimeStamperCertificate)
{
	throw "Could not verify the expected signature and timestamp for $Exe ($($signature.Status))."
}

Write-Output "Signed $Exe as $($signature.SignerCertificate.Subject)."
