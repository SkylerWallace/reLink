[CmdletBinding()]
param([Parameter(Mandatory)] [string] $Directory)
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
$root=Split-Path $PSScriptRoot -Parent
$work=(New-Item -ItemType Directory -Path $Directory).FullName
$kit="$work\Author Kit"
$zip="$work\AuthorKit.zip"
$null=& "$root\tools\Build-AuthorKit.ps1" -OutputFile $zip
[IO.Compression.ZipFile]::ExtractToDirectory($zip,$kit)
if (!(Test-Path -LiteralPath "$kit\docs\ReunionClients.md")) { throw "Missing legacy Blueprint guide" }
foreach ($doc in 'sdk\SettingsPage.h','sdk\DualMode.h','docs\NativeIcons.md','docs\NativeIcons.json','docs\IconBrowser.html','docs\Porting.md','examples\SettingControls\reFramework.json','examples\RFSettings\reFramework.json','examples\OptionalClient\OptionalClient.cpp') {
    if (!(Test-Path -LiteralPath "$kit\$doc" -PathType Leaf)) { throw "Missing porting resource $doc" }
}
$gallery=[IO.File]::ReadAllText("$kit\docs\IconBrowser.html")
if (!$gallery.Contains("const sheet=''") -or $gallery.Contains('iVBORw0KGgo') -or
    [regex]::Matches($gallery,'"key": "native:').Count -ne 1192) {
    throw 'Unexpected bundled artwork or missing icon keys'
}
$checker="$kit\reFrameworkCheck.exe"
$new="$kit\tools\New-Mod.ps1"
$env:LOCALAPPDATA="$work\Unused"
function Expect-Result([string[]] $Inputs,[int] $Code=0,[string] $Contains='') {
    # Windows PowerShell wraps redirected stderr in nonterminating errors.
    $ErrorActionPreference='Continue'
    # Keep diagnostic text intact even when a long fixture path fills the console width.
    $actual=(& $checker @Inputs 2>&1 | Out-String -Width 4096)
    if ($LASTEXITCODE -ne $Code -or !$actual.Contains($Contains)) {
        throw "Unexpected checker result $LASTEXITCODE for $Inputs, expected $Code $Contains. $actual"
    }
}
function Write-Fixture([string] $Path,[string] $Text) {
    [IO.File]::WriteAllText($Path,$Text)
}
$examples=Get-ChildItem "$root\examples" -Recurse -File | Where-Object Name -Match '(^|\.)reFramework\.json$|^settings\.json$'
Expect-Result $examples.FullName 0 'RF_ApplySettings'
$shipped=Get-ChildItem "$kit\examples" -Recurse -File | Where-Object Name -Match '(^|\.)reFramework\.json$|^settings\.json$'
Expect-Result $shipped.FullName 0 'RF_ApplySettings'
Expect-Result @('--help') 0 'Usage'
foreach ($kind in 'Settings','Ini','Json','Native','Blueprint','Archive','OptionalASI','OptionalDLL','ManagedNative') {
    $dir="$work\$kind"
    $null=& $new -Template $kind -Id "test.$kind" -Name "Test $kind" -Destination $dir
    Expect-Result @($dir) 0 "test.$($kind.ToLowerInvariant())"
    if ($kind -in 'Native','Blueprint','Archive') { Expect-Result @('--package',$dir) 1 }
}
foreach ($pair in @{'OptionalASI'='OptionalClient.cpp';'OptionalDLL'='OptionalSettings.h'}.GetEnumerator()) {
    $dir=Join-Path $work $pair.Key
    $code=Get-Content -LiteralPath (Join-Path $dir $pair.Value) -Raw
    $manifest=Get-Content -LiteralPath "$dir\reFramework.json" -Raw | ConvertFrom-Json
    if ($manifest.PSObject.Properties['management'] -or !$code.Contains('"'+$manifest.id+'"')) {
        throw 'Optional starters must leave startup to the existing loader and use the requested ID.'
    }
    Expect-Result @('--package',$dir)
}
Expect-Result @('--package',"$work\ManagedNative") 1 'reFrameworkPlugin.dll'
if (!(Select-String -LiteralPath "$work\ManagedNative\ManagedClient.cpp" -SimpleMatch 'RF_PLUGIN("test.managednative"' -Quiet)) {
    throw 'Managed native ID mismatch'
}
if (!(Select-String -LiteralPath "$work\Native\LiveClient.cpp" -SimpleMatch 'RF_PLUGIN("test.native"' -Quiet)) {
    throw 'Native starter ID mismatch'
}
$null=& $new -Pak 'Name_P.pak' -Name 'Display Name' -Destination "$work\Files"
$sidecar="$work\Files\Name_P.reFramework.json"
Expect-Result @('--package',$sidecar) 1 'Name_P.pak'
Expect-Result @("$work\Files") 1 'Name_P.reFramework.json'
Expect-Result @('--package',"$work\Blueprint") 1 'Blueprint.uplugin'
Write-Fixture "$work\Files\Name_P.pak" 'inert'
Expect-Result @('--package',$sidecar)
Write-Fixture "$work\Files\Name_P.utoc" 'inert'
Expect-Result @('--package',$sidecar) 1 '.ucas'
Write-Fixture "$work\Files\Name_P.ucas" 'inert'
Expect-Result @('--package',$sidecar)
Write-Fixture $sidecar '{"icon":"native:U_MoogleCapture_Icon_MoogleYellowSurprised"}'
Expect-Result @($sidecar)
Write-Fixture $sidecar '{"icon":"native:MissingSprite"}'
Expect-Result @($sidecar) 1 'unknown native icon'
Write-Fixture $sidecar '{"settings":[]}'
Expect-Result @($sidecar) 1 'metadata'

$null=New-Item -ItemType Directory "$work\Dual"
Write-Fixture "$work\Dual\D3DCompiler_43.dll" 'inert'
$dual='{"schema":2,"name":"Dual","id":"test.dual","management":{"type":"native","adapter":"dualMode","phase":"preMount","binary":"D3DCompiler_43.dll"}}'
Write-Fixture "$work\Dual\reFramework.json" $dual
Expect-Result @('--package',"$work\Dual")
Write-Fixture "$work\Dual\reFramework.json" ($dual.Replace('"binary":','"autoStart":true,"binary":'))
Expect-Result @('--package',"$work\Dual")
Write-Fixture "$work\Dual\reFramework.json" ($dual.Replace('"binary":','"autoStart":"yes","binary":'))
Expect-Result @('--package',"$work\Dual") 1
foreach ($bad in '../test.dll','sub/test.dll','C:test.dll','CON.dll','other.asi','bad..dll') {
    Write-Fixture "$work\Dual\reFramework.json" ($dual.Replace('D3DCompiler_43.dll',$bad))
    Expect-Result @('--package',"$work\Dual") 1
}
[void](New-Item -ItemType Directory -Path "$work\Attach")
$load = $dual.Replace('dualMode','loadLibrary').Replace('D3DCompiler_43.dll','Example.dll')
Write-Fixture "$work\Attach\reFramework.json" $load
Expect-Result @('--package',"$work\Attach") 1
Write-Fixture "$work\Attach\Example.dll" 'inert'
Expect-Result @('--package',"$work\Attach")
foreach ($invalid in @(
    $load.Replace('preMount','gameReady'),
    $load.Replace('"phase":"preMount",',''),
    $load.Replace('"binary":','"hot":true,"binary":'),
    $load.Replace('Example.dll','../Example.dll'),
    $load.Replace('Example.dll','CON.dll'),
    $load.Replace(',"binary":"Example.dll"',''),
    $load.Replace('loadLibrary','unknownAdapter')
)) {
    Write-Fixture "$work\Attach\reFramework.json" $invalid
    Expect-Result @('--package',"$work\Attach") 1
}
Write-Fixture "$work\Native\reFrameworkPlugin.dll" 'inert'
Expect-Result @('--package',"$work\Native")
Write-Fixture "$work\Native\reFramework.state.json" '{}'
Expect-Result @('--package',"$work\Native") 1 'player state'
$null=New-Item -ItemType Directory "$work\Archive\Packages","$work\Blueprint\Content\Paks\WindowsNoEditor"
Write-Fixture "$work\Archive\Packages\a.pak" 'inert'
Expect-Result @('--package',"$work\Archive")
Write-Fixture "$work\Blueprint\Blueprint.uplugin" '{}'
foreach ($ext in 'pak','utoc','ucas') { Write-Fixture "$work\Blueprint\Content\Paks\WindowsNoEditor\a.$ext" 'inert' }
Expect-Result @('--package',"$work\Blueprint") 0 'ShowHints  Boolean'
Expect-Result @("$work\Settings","$work\Settings") 1 'duplicate mod ID'
$ini="$work\Ini\Camera.ini"
Write-Fixture $ini "[Camera]$([Environment]::NewLine)zoom=20"
Expect-Result @("$work\Ini") 1 'Camera.ini'
Expect-Result @("$work\Ini") 1 'INI value 20'
Expect-Result @('--explain',"$work\Json") 0 'No file supplied'
Write-Fixture "$work\Json\HUD.json" '{"display":{"Hints":true},"accent":"Blue"}'
Expect-Result @("$work\Json") 0 'Missing key'
Expect-Result @('--explain',"$work\Json") 0 'sample=Blue'
Write-Fixture "$work\Json\HUD.json" '{}'
Expect-Result @("$work\Json") 0 'Missing section'
Write-Fixture $ini "[Camera]$([Environment]::NewLine)GuideEnabled=1"
Expect-Result @("$work\Ini") 0 'Missing key'
Expect-Result @('--explain',"$work\Ini") 0 '[Camera] Guide'
Expect-Result @('--explain',"$kit\examples\FirstSetting") 0 'sample=On | default=On | restart'
Expect-Result @('--explain',"$kit\examples\QuickHUD") 0 'sample=Off'
Expect-Result @('--explain',"$kit\examples\QuickCamera") 0 'sample=6'
Write-Fixture $ini "[Camera]$([Environment]::NewLine)zoom=6"
$before=[Convert]::ToBase64String([IO.File]::ReadAllBytes($ini))
Expect-Result @('--package',"$work\Ini")
$refused=$false
try { $null=& $new -Template Ini -Id 'other' -Name 'Other' -Destination "$work\Ini" } catch { $refused=$true }
if (!$refused -or [Convert]::ToBase64String([IO.File]::ReadAllBytes($ini)) -ne $before) { throw 'Unexpected template overwrite' }
Expect-Result @("$work\Ini") 0 'test.ini'
$manifest="$work\Settings\reFramework.json"
foreach ($bad in '{"id":"a","settings":[{"id":"k","default":0,"min":1,"max":2}]}',
                 '{"id":"a","settings":[{"id":"k","default":true,"aply":"live"}]}',
                 '{"id":"a","settings":[{"id":"k","default":true},{"id":"k","default":false}]}',
                 '{"id":"a","config":{"file":"../a.json"},"settings":[{"id":"k","default":true}]}') {
    Write-Fixture $manifest $bad
    Expect-Result @($manifest) 1 'settings['
}
Write-Fixture $manifest '{"id":"a","settings":[{"id":"FOV","default":90,"min":60,"max":120}]}'
Expect-Result @($manifest) 1 '60 intervals'
Expect-Result @($manifest) 1 '"control": "slider"'
Write-Fixture $manifest '{"id":"a","config":{"file":"settings.json"},"settings":[{"id":"t","default":true}]}'
Expect-Result @($manifest) 1 'settings.json is reserved'
Write-Fixture $manifest 'bad'
Expect-Result @($manifest) 1 'manifest'
# Use fresh distributions. Each fixture contains only the files under test.
function New-Stage([string]$Name,[string]$Relative) {
    $dir="$work\Stages\$Name"
    $null=New-Item -ItemType Directory -Path (Join-Path $dir $Relative)
    return $dir
}
$page='End\Mods\FirstSetting'
$local='End\Binaries\Win64\reFramework\Mods'
foreach ($layout in $page,"$local\FirstSetting","$local\FirstSetting\Release",'End\Binaries\Win64\plugins\Camera') {
    $stage=New-Stage ([Guid]::NewGuid().ToString('N')) $layout
    Copy-Item "$kit\examples\FirstSetting\*" "$stage\$layout"
    Expect-Result @('--package',"$stage\$layout")
    if ($layout -in $page,"$local\FirstSetting") {
        Expect-Result @('--staged',$stage) 0 'OK distribution'
    } else { Expect-Result @('--staged',$stage) 1 'will not be discovered' }
}
$stage=New-Stage 'Demo' $page
Copy-Item "$kit\examples\FirstSetting\*" "$stage\$page"
$demo="$work\Camera Demo.zip"
[IO.Compression.ZipFile]::CreateFromDirectory($stage,$demo)
$testZip="$kit\tools\Test-Distribution.ps1"
& $testZip $demo -Explain
if ($LASTEXITCODE) { throw 'ZIP of staged demo failed' }
$traversal="$work\Bad.zip"
$unsafe=[IO.Compression.ZipFile]::Open($traversal,[IO.Compression.ZipArchiveMode]::Create)
try { $null=$unsafe.CreateEntry('../escape.ini') } finally { $unsafe.Dispose() }
$blocked=$false
try { & $testZip $traversal } catch { $blocked=$_.Exception.Message.Contains('Unsafe ZIP name') }
if (!$blocked) { throw 'Invalid ZIP entry accepted' }
Write-Fixture "$stage\$page\helper.obj" 'inert'
Expect-Result @('--staged',$stage) 1 'development file'
$stage=New-Stage 'BadPak' $page
Copy-Item "$kit\examples\FirstSetting\*" "$stage\$page"
Write-Fixture "$stage\Unused.pak" 'inert'
Expect-Result @('--staged',$stage) 1 'Unrecognized PAK'
$stage=New-Stage 'Duplicate' $page
Copy-Item "$kit\examples\FirstSetting\*" "$stage\$page"
Copy-Item "$kit\examples\FirstSetting" "$stage\End\Mods\Copy" -Recurse
Expect-Result @('--staged',$stage) 1 'duplicate mod ID'
$stage=New-Stage 'Private' 'End\Binaries\Win64\reFramework\Data'
Expect-Result @('--staged',$stage) 1 'player state'
$stage=New-Stage 'Loose' 'End\Content\Paks\~mods'
$pak="$stage\End\Content\Paks\~mods\First"
Write-Fixture "$pak.pak" 'inert'
Expect-Result @('--staged',$stage) 0 '1 automatic PAK'
Write-Fixture "$pak.reFramework.json" '{"name":"First"}'
Expect-Result @('--staged',$stage) 0 'archive metadata'
Write-Fixture "$pak.utoc" 'inert'
Expect-Result @('--staged',$stage) 1 '.ucas'
$stage=New-Stage 'Owner' 'End\Mods\Client'
Copy-Item "$kit\examples\OptionalClient\reFramework.json" "$stage\End\Mods\Client"
Write-Fixture "$stage\End\Mods\Client\plugin.asi" 'inert'
Expect-Result @('--staged',$stage)
$null=New-Item -ItemType Directory "$stage\End\Binaries\Win64\plugins"
Write-Fixture "$stage\End\Binaries\Win64\plugins\Renamed.asi" 'inert'
Expect-Result @('--staged',$stage) 1 'Duplicate native ownership'
Write-Fixture "$stage\End\Binaries\Win64\plugins\Renamed.asi" 'other'
Expect-Result @('--staged',$stage)
$stage=New-Stage 'Blueprint' 'End\Mods'
Copy-Item "$work\Blueprint" "$stage\End\Mods" -Recurse
Expect-Result @('--staged',$stage) 0 'RF_ApplySettings'
$stage=New-Stage 'Managed' $local
Copy-Item "$work\Archive" "$stage\$local" -Recurse
Expect-Result @('--staged',$stage)
if (Test-Path "$env:LOCALAPPDATA\reFramework") { throw 'Player settings accessed' }
Write-Output 'Author kit, ten starters, binding diagnostics, staged layouts, and ZIP checks passed'
