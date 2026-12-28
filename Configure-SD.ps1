$ErrorActionPreference = "Stop"
$letter = (Read-Host "Wii U SD drive letter (for example E)").Trim().TrimEnd(':')
if ($letter -notmatch '^[a-zA-Z]$') { throw "Invalid drive letter" }
$root = $letter + ':\wiiu'
if (-not (Test-Path -LiteralPath "$root\environments\aroma" -PathType Container)) {
    throw "Aroma was not found on this drive. No changes made."
}
$dir = Join-Path $root 'screenshot-discord'
$config = Join-Path $dir 'config.ini'
$seed = Join-Path $dir 'seed.bin'
if ((Test-Path -LiteralPath $config) -or (Test-Path -LiteralPath $seed)) {
    throw "Existing setup found. Edit config.ini locally to change the destination. For a new seed, first move the old files to a private backup."
}
$secret = Read-Host "Paste a ScreenUploader destination ID or Discord webhook URL (hidden)" -AsSecureString
$pointer = [Runtime.InteropServices.Marshal]::SecureStringToBSTR($secret)
try {
    $url = [Runtime.InteropServices.Marshal]::PtrToStringBSTR($pointer).Trim()
    if ($url -notmatch '\A[0-9a-f]{8}-(?:[0-9a-f]{4}-){3}[0-9a-f]{12}\z' -and $url -cnotmatch '\Ahttps://discord\.com/api/webhooks/[0-9]{1,20}/[A-Za-z0-9_.-]{1,200}\z') {
        throw "Use a ScreenUploader destination UUID or a standard Discord webhook URL."
    }
    $template = Join-Path $PSScriptRoot 'sd\wiiu\screenshot-discord\config.example.ini'
    $text = [IO.File]::ReadAllText($template).Replace('PASTE_DISCORD_WEBHOOK_URL_HERE', $url)
    if (-not $text.Contains("default = $url")) { throw "Missing destination placeholder in template." }
    $bytes = New-Object byte[] 64
    $rng = [Security.Cryptography.RandomNumberGenerator]::Create()
    try { $rng.GetBytes($bytes) } finally { $rng.Dispose() }
    [IO.Directory]::CreateDirectory($dir) | Out-Null
    [IO.File]::WriteAllBytes($seed, $bytes)
    [IO.File]::WriteAllText($config, $text, [Text.Encoding]::ASCII)
    if (-not [string]::Equals([IO.File]::ReadAllText($config), $text, [StringComparison]::Ordinal)) {
        throw "Read-back check failed. Check config.ini on the card."
    }
    Write-Host "Created config.ini and seed.bin on the SD. Install screenshot.wps separately."
} finally {
    [Runtime.InteropServices.Marshal]::ZeroFreeBSTR($pointer)
    $secret.Dispose()
    $url = $null
    $text = $null
    if ($bytes) { [Array]::Clear($bytes, 0, $bytes.Length) }
}
