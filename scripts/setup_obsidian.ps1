# Optional helper script to check for Obsidian on Windows and download
# the latest official installer from GitHub if it is not installed yet.

$ErrorActionPreference = "Stop"

Write-Host "Checking if Obsidian is already installed..."

$existingCmd = Get-Command obsidian -ErrorAction SilentlyContinue
$possiblePaths = @(
    "$env:LOCALAPPDATA\Programs\Obsidian\Obsidian.exe",
    "$env:LOCALAPPDATA\Obsidian\Obsidian.exe",
    "$env:ProgramFiles\Obsidian\Obsidian.exe"
)

foreach ($path in $possiblePaths) {
    if (Test-Path $path) {
        Write-Host "Obsidian is already installed at: $path"
        exit 0
    }
}

if ($existingCmd) {
    Write-Host "Obsidian is already installed on PATH: $($existingCmd.Source)"
    exit 0
}

$apiUrl = "https://api.github.com/repos/obsidianmd/obsidian-releases/releases/latest"
Write-Host "Fetching latest Obsidian release metadata from GitHub..."

$headers = @{ "User-Agent" = "BookShore-Setup" }
$release = Invoke-RestMethod -Uri $apiUrl -Headers $headers

$arch = $env:PROCESSOR_ARCHITECTURE
if ($arch -eq "ARM64") {
    $asset = $release.assets | Where-Object { $_.name -match "arm64.*\.exe$" } | Select-Object -First 1
} else {
    $asset = $release.assets | Where-Object { $_.name -match "\.exe$" -and $_.name -notmatch "arm64" } | Select-Object -First 1
}

if (-not $asset) {
    Write-Error "Could not find a matching Windows .exe installer in the latest Obsidian release."
    exit 1
}

$installerPath = Join-Path $env:TEMP $asset.name
Write-Host "Downloading $($asset.name) from $($asset.browser_download_url)..."
Invoke-WebRequest -Uri $asset.browser_download_url -OutFile $installerPath

Write-Host "Launching Obsidian installer: $installerPath"
Start-Process -FilePath $installerPath
Write-Host "Complete the installer prompts, then click [Open in Obsidian] inside BookShore."
