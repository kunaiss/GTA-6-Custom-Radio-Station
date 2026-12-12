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
    foreach ($name in 'Copy-ModFiles','Get-InstalledModVersion','Get-VersionText','New-WorkDir','Find-ModPayload','Get-RadioLayout','Test-RadioLayout','Install-Mod','Get-InstalledViseVersion','Set-LarpMnk',
            'Invoke-Install','Invoke-Uninstall','Resolve-RunnerDir','Get-RunnerExesInDir') {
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
    $files = @('LICENSE-NativeUI.txt','NOTICE-NativeUI.md','LICENSE-MinHook.txt','SOURCE.txt','README.txt')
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
    Write-Output 'PASS installer: candidate ZIP, fonts, notices and profile-preserving update'
    # Drive both entry points with inert runner files. A preflight failure must
    # precede any installer, profile write or plugin removal.
    $RUNNER_EXES = @('larp.exe')
    function Show-Banner {}
    function Wait-RunnerClosed($dir) { return $true }
    function Install-Vise($dir) { throw 'Attempted a second VISE install' }
    function Set-ViseOverlay($dir) { throw 'Unexpected VISE configuration change' }
    foreach ($case in 'profiles-only','data-only','empty','wrong-type','no-host','local-build') {
        $top = Join-Path $root $case
        $partial = Join-Path $top 'bin'
        $hostDir = Join-Path $partial 'script-host'
        New-Item -ItemType Directory -Path "$partial\plugins" -Force | Out-Null
        Set-Content "$partial\larp.exe" 'fixture'
        Set-Content "$partial\plugins\$DATA_NAME.asi" 'keep'
        Set-Content "$top\mods.ini" 'radio.custom=0'
        switch ($case) {
            'profiles-only' { New-Item -ItemType Directory -Path "$hostDir\profiles" -Force | Out-Null }
            'data-only'     { New-Item -ItemType Directory -Path "$hostDir\$DATA_NAME" -Force | Out-Null }
            'empty'         { New-Item -ItemType Directory -Path $hostDir | Out-Null }
            'wrong-type'    { Set-Content $hostDir 'not a directory' }
            'no-host'       { Set-Content "$top\BUILD.txt" 'larp-frontier release fixture' }
            'local-build'   { Set-Content "$top\BUILD.txt" @('larp.exe built locally','(larp frontier; local build)') }
        }
        $partialLayout = Get-RadioLayout $partial
        if (!$partialLayout.Incomplete -or (Test-RadioLayout $partialLayout)) { throw "Accepted $case" }
        if ((Invoke-Install $top) -ne 1 -or (Invoke-Uninstall "$partial\larp.exe") -ne 1) {
            throw "Expected a refusal for $case"
        }
        if ((Get-Content "$partial\plugins\$DATA_NAME.asi") -ne 'keep' -or
            (Test-Path "$partial\plugins\$DATA_NAME") -or (Test-Path "$hostDir\plugins")) {
            throw "Unexpected change in $case"
        }
    }
    $missingExe = Join-Path $root 'missing-exe'
    New-Item -ItemType Directory -Path "$missingExe\bin\script-host\profiles" -Force | Out-Null
    if ((Invoke-Install $missingExe) -ne 1) { throw 'Treated a broken runner root as standalone' }
    Write-Output 'PASS incomplete Frontier: install and uninstall stopped before changing files'
    $bin = Join-Path $root 'Frontier\bin'
    $shared = Join-Path $bin "script-host\$DATA_NAME"
    New-Item -ItemType Directory -Path "$bin\script-host\profiles","$shared\music" -Force | Out-Null
    Set-Content "$shared\radio.ini" 'volume=62'
    Set-Content "$shared\music\song.mp3" 'untouched'
    Set-Content "$root\Frontier\BUILD.txt" 'larp-frontier release fixture'
    $layout = Get-RadioLayout $bin
    if ($layout.Incomplete -or !$layout.Integrated -or (Test-RadioLayout $layout)) { throw 'Bundled radio not detected' }
    Set-Content "$root\Frontier\mods.ini" 'radio.custom = 0'
    if (!(Test-RadioLayout $layout) -or !(Install-Mod $layout.Target $layout.Data)) { throw 'Integrated install rejected' }
    if (!(Test-Path "$bin\script-host\plugins\$DATA_NAME.asi") -or (Test-Path "$bin\plugins") -or
        (Test-Path "$bin\script-host\plugins\$DATA_NAME\radio.ini") -or
        (Get-Content "$shared\radio.ini") -ne 'volume=62' -or (Get-Content "$shared\music\song.mp3") -ne 'untouched') {
        throw 'Wrong integrated install path or changed profile'
    }
    Assert-Fallback "$bin\script-host\plugins\$DATA_NAME"
    Set-Content "$bin\vise_core.dll" 'another host'
    if (Test-RadioLayout $layout) { throw 'Second host not detected' }
    if (Test-RadioLayout (Get-RadioLayout "$bin\script-host\plugins")) { throw 'Accepted a host subfolder as a runner' }
    if ((Invoke-Uninstall $bin) -ne 0 -or (Test-Path "$bin\script-host\plugins\$DATA_NAME.asi") -or
        (Get-Content "$shared\radio.ini") -ne 'volume=62' -or (Get-Content "$shared\music\song.mp3") -ne 'untouched') {
        throw 'Uninstall must remove just the external plugin and keep the shared profile'
    }
    $nerr=New-Item -ItemType Directory -Path "$root\Nerr\runtime\bin" -Force
    Set-Content "$nerr\xinput1_4.dll" 'existing loader'
    if ((Test-RadioLayout (Get-RadioLayout $nerr.FullName)) -or (Get-Content "$nerr\xinput1_4.dll") -ne 'existing loader') {
        throw 'Unattended install risked replacing the loader'
    }
    $line = ($code -split '\r?\n' | Where-Object { $_ -match '^\$LARP_EXES\s*=' } | Select-Object -First 1)
    $LARP_EXES = [regex]::Matches($line, "'([^']+\.exe)'") | ForEach-Object { $_.Groups[1].Value }
    $Interactive = $false
    foreach ($case in @('Nerr\clean\runtime\bin','Vodka\bin')) {
        $cleanDir = Join-Path $root $case
        $runnerExe = if ($case -like 'Nerr*') { 'larp.exe' } else { 'vodka.exe' }
        New-Item -ItemType Directory -Path $cleanDir -Force | Out-Null
        Set-Content -LiteralPath (Join-Path $cleanDir $runnerExe) 'runner fixture'
        $clean = Get-RadioLayout $cleanDir
        if ($clean.Integrated -or !(Test-RadioLayout $clean) -or !(Install-Mod $clean.Target $clean.Data)) {
            throw "Clean layout rejected: $case"
        }
        $folder = Join-Path $cleanDir "plugins\$DATA_NAME"
        Assert-Fallback $folder
        foreach ($item in 'radio.ini','fonts\Barlow-SemiBold.ttf','fonts\BarlowCondensed-Bold.ttf','..\gta6-custom-radio.asi') {
            if (!(Get-Item -LiteralPath (Join-Path $folder $item)).Length) { throw "Incomplete clean install: $case $item" }
        }
        $mnk = Join-Path $cleanDir 'plugins\vise-mnk.asi'
        Set-Content -LiteralPath $mnk 'duplicate input'
        $notice = & { $VerbosePreference = 'Continue'; Set-LarpMnk $cleanDir } 4>&1
        if ("$notice" -notlike '*vise-mnk.asi*' -or (Get-Content -LiteralPath $mnk) -ne 'duplicate input') {
            throw "Missing warning or unattended input change: $case"
        }
        Write-Output "PASS clean payload without a personal theme: $case"
    }
    Write-Output 'PASS theme: clean Barlow install, optional overrides, personal files preserved'
    Write-Output 'PASS runner layouts: integrated radio guard, shared data, second host, Nerr loader and Vodka input'
} finally {
    if ((Split-Path -Leaf $root) -match '^radio-payload-[0-9a-f]{32}$' -and
        (Split-Path -Parent $root) -eq [IO.Path]::GetTempPath().TrimEnd('\')) {
        Remove-Item -LiteralPath $root -Recurse -Force
    }
}
