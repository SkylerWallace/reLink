# Generate starter files only. Never copy a seed config over a player's file.
[CmdletBinding(DefaultParameterSetName='Manifest')]
param(
    [Parameter(Mandatory,ParameterSetName='Manifest')]
    [ValidateSet('Settings','Ini','Json','OptionalASI','OptionalDLL','ManagedNative','Native','Blueprint','Archive')]
    [string] $Template,

    [Parameter(Mandatory,ParameterSetName='Manifest')]
    [Parameter(Mandatory,ParameterSetName='Guided')]
    [ValidatePattern('^[A-Za-z0-9_-][A-Za-z0-9_.-]{0,63}$')]
    [string] $Id,

    [Parameter(Mandatory,ParameterSetName='Guided')]
    [string] $FromConfig,

    [Parameter(Mandatory,ParameterSetName='Sidecar')]
    [string] $Pak,

    [Parameter(Mandatory)] [ValidateLength(1,28)] [string] $Name,
    [Parameter(Mandatory)] [string] $Destination
)
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
$examples=Join-Path (Split-Path $PSScriptRoot -Parent) 'examples'
$dir=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Destination)
if ($Name -match '[\x00-\x1f<]|^\$' -or !$Name.Trim()) { throw 'Choose a plain display name.' }
for ($parent=[IO.DirectoryInfo]::new($dir); $null -ne $parent; $parent=$parent.Parent) {
    if ($parent.Exists -and ($parent.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Choose a destination without links. Found $parent"
    }
}
if ($PSCmdlet.ParameterSetName -eq 'Guided') {
    $root=Split-Path $PSScriptRoot -Parent
    $checker=Join-Path $root 'reFrameworkCheck.exe'
    if (!(Test-Path -LiteralPath $checker -PathType Leaf)) { $checker=Join-Path $root 'build\reFrameworkCheck.exe' }
    $config=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($FromConfig)
    & $checker --guide $config $dir $Id $Name
    if ($LASTEXITCODE) { throw "Manifest guide stopped (exit $LASTEXITCODE)." }
    return
}
$utf8=[Text.UTF8Encoding]::new($false)
$files=[ordered]@{}
if ($PSCmdlet.ParameterSetName -eq 'Sidecar') {
    if ($Pak -ne [IO.Path]::GetFileName($Pak) -or $Pak -notmatch '^.+\.pak$' -or
        $Pak.IndexOfAny([IO.Path]::GetInvalidFileNameChars()) -ge 0 -or
        $Pak -match '^(con|prn|aux|nul|com\d|lpt\d)(\.| )') { throw 'Supply the PAK filename only.' }
    $files[[IO.Path]::ChangeExtension($Pak,'reFramework.json')]=@{name=$Name} | ConvertTo-Json
} else {
    $Id=$Id.ToLowerInvariant()
    $source=@{Ini='QuickCamera';Json='QuickHUD';Native='LiveClient';Blueprint='RFSettings'}
    $source['OptionalASI']='OptionalClient'
    $source['OptionalDLL']='OptionalDLL'
    $source['ManagedNative']='ManagedNative'
    if ($source.ContainsKey($Template)) {
        $base=Join-Path $examples $source[$Template]
        $manifest=Get-Content -Raw -LiteralPath "$base\reFramework.json" -Encoding UTF8 | ConvertFrom-Json
        $code=@{Native='LiveClient.cpp';ManagedNative='ManagedClient.cpp'
                OptionalASI='OptionalClient.cpp';OptionalDLL='OptionalSettings.h'}
        if ($code.ContainsKey($Template)) {
            $file=$code[$Template]
            $files[$file]=[IO.File]::ReadAllText((Join-Path $base $file)).Replace($manifest.id,$Id)
        }
        if ($Template -eq 'OptionalASI') {
            # The external loader keeps the only entry point.
            $manifest.PSObject.Properties.Remove('management')
        }
        if ($Template -eq 'Json') {
            # Existing mods should opt in only when they support live reload.
            foreach ($setting in $manifest.settings) { $setting.PSObject.Properties.Remove('apply') }
        }
    } elseif ($Template -eq 'Archive') {
        $manifest=[pscustomobject]@{management=@{type='archive'}}
    } else {
        $manifest=[pscustomobject]@{settings=@(@{id='showHints';default=$true})}
    }
    $manifest | Add-Member -Force -NotePropertyMembers ([ordered]@{
        id=$Id; name=$Name; description="Settings for $Name."
    })
    $files['reFramework.json']=$manifest | ConvertTo-Json -Depth 12
}
foreach ($file in $files.Keys) {
    if (Test-Path -LiteralPath (Join-Path $dir $file)) { throw "Would overwrite $file" }
}
$null=[IO.Directory]::CreateDirectory($dir)
foreach ($file in $files.Keys) {
    $path=Join-Path $dir $file
    $stream=[IO.File]::Open($path,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write)
    try {
        $bytes=$utf8.GetBytes($files[$file])
        $stream.Write($bytes,0,$bytes.Length)
    } finally { $stream.Dispose() }
    Write-Output $path
}
# Keep stdout reserved for generated paths so build scripts can pipe them.
if ($PSCmdlet.ParameterSetName -eq 'Sidecar') {
    $target=Join-Path $dir ([IO.Path]::ChangeExtension($Pak,'reFramework.json'))
    Write-Host "Place the sidecar beside $Pak in End\Content\Paks\~mods."
} else {
    $target=Join-Path $dir 'reFramework.json'
    switch ($Template) {
        'OptionalASI' { Write-Host 'Keep your ASI loader. Adapt OptionalClient.cpp in your existing entry point. Stage only the settings manifest in End\Mods\<mod>.' }
        'OptionalDLL' { Write-Host 'Keep your DLL loader. Include OptionalSettings.h in your project. Stage only the settings manifest in End\Mods\<mod>.' }
        'ManagedNative' { Write-Host 'Build ManagedClient.cpp as reFrameworkPlugin.dll. Changes apply at restart.' }
        'Native' { Write-Host 'Build LiveClient.cpp as reFrameworkPlugin.dll. Stop must undo all live integration.' }
        'Blueprint' { Write-Host 'Replace BP_RFSettings with your Actor name. Check the pins, then cook and stage the plugin in End\Mods\<mod>.' }
        'Archive' { Write-Host 'Put your PAK and any matching companions in Packages under the mod folder.' }
        default { Write-Host 'Edit the sample settings. Stage the manifest in End\Mods\<mod> beside any bound configuration.' }
    }
}
Write-Host ('From the kit, run .\reFrameworkCheck.exe --explain ''{0}''' -f $target.Replace("'", "''"))
