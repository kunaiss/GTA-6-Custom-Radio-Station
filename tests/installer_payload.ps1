# Offline: exercise the candidate ZIP's copy routine, not the latest published release.
param([Parameter(Mandatory)][string]$Archive)
$ErrorActionPreference = 'Stop'
$DATA_NAME = 'gta6-custom-radio'
$root = Join-Path ([IO.Path]::GetTempPath()) ("radio-payload-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $root | Out-Null
try {
    Expand-Archive -LiteralPath $Archive -DestinationPath $root
    $package = Join-Path $root 'GTA6-Custom-Radio'
    $code = Get-Content -Raw -LiteralPath (Join-Path $package 'Install-GTA6-Custom-Radio.cmd')
    $marker = '#__GTA6CR_PS_START__'
    $pos = $code.IndexOf($marker)
    if ($pos -lt 0) { throw 'Missing installer body' }
    $tokens = $errors = $null
    $ast = [System.Management.Automation.Language.Parser]::ParseInput(
        $code.Substring($pos + $marker.Length), [ref]$tokens, [ref]$errors)
    if ($errors) { throw $errors[0] }
    foreach ($name in 'Copy-ModFiles','Get-InstalledModVersion','Get-VersionText','New-WorkDir','Find-ModPayload','Install-Mod') {
        $fn = $ast.Find({ param($node)
            $node -is [System.Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -eq $name
        }, $false)
        if (!$fn) { throw "Missing $name" }
        . ([scriptblock]::Create($fn.Extent.Text))
    }
    function Write-Ok($message) { Write-Verbose $message }
    function Write-Info($message) { Write-Verbose $message }
    function Write-Err($message) { Write-Verbose $message }
    function Write-Warn($message) { Write-Verbose $message }
    function Read-YesNo($message, $default) { return $false }
    $ScriptDir=$package
    $VERSION_FILE='.installed-version'

    # Run the standalone download path offline. Older releases (e.g. 1.6.2)
    # predate both SOURCE.txt and fonts/. Only the network calls are mocked.
    & {
        $ScriptDir = Join-Path $root 'standalone'
        $WorkRoot = Join-Path $root 'downloads'
        $MOD_ASSET = 'GTA6-Custom-Radio.zip'
        $fixture = Join-Path $root 'v162'
        $legacyData = Join-Path $fixture "plugins\$DATA_NAME"
        New-Item -ItemType Directory -Force -Path $ScriptDir,$legacyData | Out-Null
        Set-Content -LiteralPath "$fixture\plugins\$DATA_NAME.asi" -Value 'legacy' -NoNewline
        Set-Content -LiteralPath "$legacyData\radio.ini" -Value 'volume=90' -NoNewline
        Set-Content -LiteralPath "$legacyData\youtube.txt" -Value 'sample' -NoNewline
        $legacyZip = Join-Path $root 'legacy.zip'
        Compress-Archive -LiteralPath $fixture -DestinationPath $legacyZip
        function Get-LatestRelease {
            [pscustomobject]@{ tag_name='v1.6.2'; assets=@([pscustomobject]@{
                name=$MOD_ASSET; size=1; browser_download_url='fixture'
            }) }
        }
        function Get-Download($url,$dest) {
            if ($url -ne 'fixture') { throw 'Unexpected download' }
            Copy-Item -LiteralPath $legacyZip -Destination $dest
        }
        $bin = Join-Path $root 'legacy-runner'
        $userDir = Join-Path $bin "plugins\$DATA_NAME"
        if (!(Install-Mod $bin) -or (Get-Content "$bin\plugins\$DATA_NAME.asi" -Raw) -ne 'legacy' -or
            (Get-Content "$userDir\$VERSION_FILE" -Raw).Trim() -ne '1.6.2' -or (Test-Path "$userDir\fonts")) {
            throw 'Standalone install of a pre-font release failed'
        }
        $mine = @('radio.ini','youtube.txt','music\mine.mp3','fonts\Barlow-SemiBold.ttf','radio-menu-theme\body.ttf')
        New-Item -ItemType Directory -Force -Path "$userDir\fonts","$userDir\radio-menu-theme" | Out-Null
        foreach ($f in $mine) { Set-Content -LiteralPath "$userDir\$f" -Value "keep $f" -NoNewline }
        if (!(Install-Mod $bin)) { throw 'Legacy update failed' }
        foreach ($f in $mine) {
            if ((Get-Content -LiteralPath "$userDir\$f" -Raw) -cne "keep $f") { throw "Legacy update replaced $f" }
        }

        # A damaged modern package must still fail before it overwrites the ASI.
        Set-Content "$fixture\plugins\$DATA_NAME.asi" 'bad'
        Set-Content "$fixture\SOURCE.txt" 'modern'
        foreach ($case in 'missing-folder','partial','empty-font') {
            if ($case -eq 'partial') {
                New-Item -ItemType Directory -Path "$legacyData\fonts" | Out-Null
                Set-Content "$legacyData\fonts\barlow-OFL.txt" 'license'
            }
            if ($case -eq 'empty-font') {
                Set-Content "$legacyData\fonts\BarlowCondensed-Bold.ttf" 'fixture'
                New-Item -ItemType File -Path "$legacyData\fonts\Barlow-SemiBold.ttf" | Out-Null
            }
            try { Copy-ModFiles $fixture $bin; throw "Accepted $case" }
            catch { if ($_.Exception.Message -notlike 'Incomplete radio package:*') { throw } }
            if ((Get-Content "$bin\plugins\$DATA_NAME.asi" -Raw) -ne 'legacy') { throw "Replaced ASI for $case" }
        }
    }
    Write-Output 'PASS standalone: pre-font install and update, custom files preserved, damaged modern builds rejected'

    # Release ZIPs must work without personal artwork or proprietary fonts.
    $themeSource = Join-Path $package "plugins\$DATA_NAME\radio-menu-theme"
    if (Test-Path -LiteralPath $themeSource) { throw 'Personal theme included in release' }
    function Assert-Fallback([string]$folder) {
        foreach ($font in 'Barlow-SemiBold.ttf','BarlowCondensed-Bold.ttf','barlow-OFL.txt') {
            $dest = Join-Path $folder "fonts\$font"
            $source = Join-Path $package "plugins\$DATA_NAME\fonts\$font"
            if (!(Get-Item -LiteralPath $dest).Length -or
                (Get-FileHash -LiteralPath $source).Hash -ne (Get-FileHash -LiteralPath $dest).Hash) {
                throw "Missing or changed font or license: $font"
            }
        }
    }

    $target = Join-Path $root 'runner'
    $data = Join-Path $target "plugins\$DATA_NAME"
    if (Get-ChildItem -LiteralPath $package -Recurse -Filter 'radio-menu-window.exe') { throw 'Obsolete window helper in ZIP' }
    Copy-ModFiles $package $target
    $files = @('README.txt')
    foreach ($f in $files + @('radio.ini','youtube.txt','custom-index.lsix','dj-index.lsix','..\gta6-custom-radio.asi')) {
        if (!(Get-Item -LiteralPath (Join-Path $data $f)).Length) { throw "Missing or empty: $f" }
    }
    Assert-Fallback $data
    New-Item -ItemType Directory -Path "$data\radio-menu-theme\prompts" -Force | Out-Null
    $mine = @('radio-menu-theme\body.ttf','radio-menu-theme\prompts\ps-x.png','radio.ini','youtube.txt','plex.txt','logo.png','music\sample.mp3')
    foreach ($f in $mine) { Set-Content -LiteralPath (Join-Path $data $f) -NoNewline -Value "keep $f" }
    Copy-ModFiles $package $target
    foreach ($f in $mine) {
        if ((Get-Content -LiteralPath (Join-Path $data $f) -Raw) -cne "keep $f") { throw "Overwritten: $f" }
    }
    Assert-Fallback $data
    # Simulate an optional, user-supplied theme with inert fixtures.
    New-Item -ItemType Directory -Path "$themeSource\prompts" -Force | Out-Null
    try {
        foreach ($name in 'body.ttf','heading.ttf','prompts\ps-x.png','prompts\xbox-a.png') {
            Set-Content -LiteralPath (Join-Path $themeSource $name) -Value 'fixture' -NoNewline
        }
        Copy-ModFiles $package $target
        foreach ($name in 'heading.ttf','prompts\xbox-a.png') {
            if ((Get-Content -LiteralPath "$data\radio-menu-theme\$name" -Raw) -cne 'fixture') {
                throw "Optional theme failed: $name"
            }
        }
        foreach ($f in $mine) {
            if ((Get-Content -LiteralPath (Join-Path $data $f) -Raw) -cne "keep $f") { throw "Overwritten: $f" }
        }
    } finally {
        Rename-Item -LiteralPath $themeSource -NewName 'fixture-only'
    }
    Write-Output 'PASS installer: candidate ZIP, fonts and profile-preserving update'
    Write-Output 'PASS theme: clean Barlow install, optional overrides, personal files preserved'
} finally {
    if ((Split-Path -Leaf $root) -match '^radio-payload-[0-9a-f]{32}$' -and
        (Split-Path -Parent $root) -eq [IO.Path]::GetTempPath().TrimEnd('\')) {
        Remove-Item -LiteralPath $root -Recurse -Force
    }
}
